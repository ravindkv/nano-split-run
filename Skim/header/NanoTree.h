#pragma once

#include <iostream>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#include <filesystem>

#include <TFile.h>
#include <TTree.h>
#include <TChain.h>
#include <TMath.h>

#include "GlobalFlag.h"

const Int_t MAX_PARTICLES = 600;

class NanoTree { 
public:
    explicit NanoTree(GlobalFlag& globalFlags);
    ~NanoTree();

    Long64_t getEntries() const;
    Long64_t getEntriesRuns() const;
    Int_t getEntry(Long64_t entry);
    Long64_t loadEntry(Long64_t entry);
    Long64_t loadEntryRuns(Long64_t entry);

    void loadTree(std::vector<std::string> nanoFileList);

    // Data access layer: enable branches and set branch addresses.
    void enableBranches(const std::vector<std::string>& branchNames, const std::string & context);
    void enableAllBranches();

    // Fast-scan helpers
    void enableOnlyRunBranch();          // Enable only 'run' and set its address
    inline UInt_t currentRun() const { return run_; } // Access the last-read run value

    void setBranchAddressForMap(const std::vector<std::string>& branchNames,
                                std::map<std::string, Bool_t>& valMap,
                                std::map<std::string, TBranch*>& branchMap,
                                const std::string & context);

    TChain* fChain = new TChain("Events");   
    TChain* fChainRuns = new TChain("Runs");
    void primeChain();


private:
    // Small helper ROOT can call on file switches
    class ChainNotifier : public TObject {
    public:
      ChainNotifier(TChain* ch, const char* tag) : ch_(ch), tag_(tag) {}
      Bool_t Notify() override {
        const TFile* f = ch_ ? ch_->GetFile() : nullptr;
        printf("[Notify][%s] Switched to file: %s\n",
               tag_.c_str(), f ? f->GetName() : "<null>");
        return kTRUE;
      }
    private:
      TChain* ch_{nullptr};
      std::string tag_;
    };

    std::unique_ptr<ChainNotifier> eventsNotifier_;
    std::unique_ptr<ChainNotifier> runsNotifier_;

    // Member variables
    GlobalFlag& globalFlags_;
    Int_t fCurrent_{-1}; 
    Int_t fCurrentRuns_{-1}; 

    // Common event-level scalars (subset shown)
    UInt_t run_{};
    ULong64_t event_{};
    UInt_t lumis_{};

    // Internal branch pointers (only what we explicitly bind here)
    TBranch* b_run_{nullptr};

    TFile* validateAndOpenFile(const std::string& fullPath);
    bool addFileToChains(const std::string& fullPath);
};

