import re
import os
import sys
import json
import itertools
import multiprocessing
from tqdm import tqdm
from concurrent.futures import ThreadPoolExecutor, TimeoutError as FutureTimeout, ProcessPoolExecutor, TimeoutError

# from ROOT import TFile  # Uncomment in actual environment with ROOT

sys.dont_write_bytecode = True
sys.path.insert(0, os.getcwd().replace("condor",""))

from Inputs import *
from createJobFiles import createJobs  # Adjust import path if needed

#-------------------------------------------------
# Configuration for timeout
#-------------------------------------------------
# how long (in seconds) to wait for any TFile.Open before giving up
OPEN_TIMEOUT = 10

#-------------------------------------------------
# Helper: open ROOT file with a hard timeout using threads
#-------------------------------------------------
def open_with_timeout(path, mode="READ"):
    """
    Try to open the ROOT file in a background thread.
    If it takes longer than OPEN_TIMEOUT seconds, return None.
    """
    from ROOT import TFile
    with ThreadPoolExecutor(max_workers=1) as executor:
        future = executor.submit(TFile.Open, path, mode)
        try:
            return future.result(timeout=OPEN_TIMEOUT)
        except FutureTimeout:
            print(f"[Timeout on open] {path}")
            return None

#-------------------------------------------------
# Function to check a single ROOT file
#-------------------------------------------------
def check_file(args):
    """
    Checks a single ROOT file (skim) for corruption, with hard timeouts.
    Returns tuple: (sKey, skim, is_corrupted)
    """
    from ROOT import TFile
    sKey, skim = args
    f = None
    try:
        # Step 1: Quick connectivity check
        f_test = open_with_timeout(skim, "READ")
        if f_test is None:
            print(f"[Timeout on raw-open] {skim}")
            return (sKey, skim, True)
        if not f_test or f_test.IsZombie():
            print(f"[Raw connectivity failure] {skim}")
            return (sKey, skim, True)
        '''
        if f_test.GetSize() < 3000:
            print(f"[Raw file too small] {skim}")
            f_test.Close()
            return (sKey, skim, True)
        '''
        f_test.Close()

        # Step 2: Full open & content checks
        f = open_with_timeout(skim, "READ")
        if f is None:
            print(f"[Timeout on full-open] {skim}")
            return (sKey, skim, True)
        if not f or f.IsZombie() or f.GetSize() < 3000:
            print(f"[Corrupt/Empty] {skim}")
            return (sKey, skim, True)
        '''
        # Check for the histogram
        h = f.Get("h1EventInCutflow")
        if not h:
            print(f"[Missing Cutflow] {skim}")
            return (sKey, skim, True)
        '''

        # Check Events TTree
        tree = f.Get("Events")
        if not tree:
            print(f"[Missing Events TTree] {skim}")
            return (sKey, skim, True)

        '''
        # Check Runs TTree
        tree = f.Get("Runs")
        if not tree:
            print(f"[Missing Runs TTree] {skim}")
            return (sKey, skim, True)

        '''
        # All checks passed
        return (sKey, skim, False)

    except Exception as e:
        print(f"[Exception] while opening {skim}: {e}")
        return (sKey, skim, True)

    finally:
        if f:
            f.Close()

#-------------------------------------------------
# Check each file in the new-style JSON
#-------------------------------------------------
def checkJobs(jsonFile):
    """
    Where the input `jsonFile` is of the form:
    {
        "SampleName": [
            {  "xssOrLumi": ..., "nSkimJobs": ..., ... },  # metadata
            [ "file1.root", "file2.root", ... ]            # all files
        ],
        ...
    }
    """
    print("Checking for corrupted files using ProcessPoolExecutor with per-file timeouts...")
    unfinished = {}

    # Build list of (key, file) pairs
    file_list = []
    for sKey, val in jsonFile.items():
        if isinstance(val, list) and len(val) == 2 and \
           isinstance(val[0], dict) and isinstance(val[1], list):
            metadata, files = val
            for skim in files:
                file_list.append((sKey, skim))
        else:
            print(f"WARNING: '{sKey}' does not conform to new JSON structure. Skipping.")

    # Parallel check with per-file timeout
    pool_size = min(20, len(file_list))
    results = []
    max_task_time = OPEN_TIMEOUT * 2  # allow time for raw + full open

    # Parallel check with per-file timeout
    pool_size = min(20, len(file_list))
    results = []
    max_task_time = OPEN_TIMEOUT * 2  # allow time for raw + full open

    # Use ProcessPoolExecutor, but don't block shutdown on hung tasks
    executor = ProcessPoolExecutor(max_workers=pool_size)
    futures = [executor.submit(check_file, arg) for arg in file_list]

    for future, (sKey, skim) in tqdm(zip(futures, file_list), total=len(futures), desc="Checking files"):  # noqa
        try:
            res = future.result(timeout=max_task_time)
        except TimeoutError:
            print(f"[Overall timeout] {skim}")
            res = (sKey, skim, True)
        results.append(res)

    # Shutdown executor without waiting for hung tasks to finish
    # Forcefully terminate any still-running worker processes
    for p in getattr(executor, '_processes', {}).values():
        try:
            p.terminate()
        except Exception:
            pass
    executor.shutdown(wait=False)

    # Build corrupted_map
    corrupted_map = {}
    for sKey, skim, is_corrupted in results:
        if is_corrupted:
            corrupted_map.setdefault(sKey, []).append(skim)

    # Build unfinished dict
    for sKey, val in jsonFile.items():
        if sKey in corrupted_map:
            unfinished[sKey] = [val[0], corrupted_map[sKey]]

    return unfinished
if __name__ == "__main__":
    logDir = "resubLog"
    dResubs = {}
    fResub = "tmpSub/resubFilesSkim.json"

    os.makedirs("tmpSub", exist_ok=True)

    with open('tmpSub/resubJobs.jdl', 'w') as jdlFile_:
        if os.path.exists(fResub):
            with open(fResub, "r") as f:
                jsonFile = json.load(f)
            dResub = checkJobs(jsonFile)
            for k, v in dResub.items():
                dResubs[k] = v
            with open(fResub, "w") as f:
                json.dump(dResubs, f, indent=4)
            with open(fResub, "r") as f:
                createJobs(f, jdlFile_, logDir)
        else:
            for year, ch in itertools.product(Years, Channels):
                print(f"\nProcessing Year: {year}, Channel: {ch}")
                json_file_path = f"../input/json/FilesSkim_{ch}_{year}.json"
                with open(json_file_path, "r") as fSkim:
                    jsonFile = json.load(fSkim)
                dResub = checkJobs(jsonFile)
                for k, v in dResub.items():
                    dResubs[k] = v
            with open(fResub, "w") as f:
                json.dump(dResubs, f, indent=4)
            with open(fResub, "r") as f:
                createJobs(f, jdlFile_, logDir)

    totResub = sum(len(v[1]) for v in dResubs.values())
    print(f"\n=========> Total files to be resubmitted: {totResub} <==========\n")
    print(f"{fResub}\n")

