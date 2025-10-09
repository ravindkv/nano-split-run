#include "TFile.h"
#include "TTree.h"
#include "TString.h"
#include "TEntryList.h"
#include "TDirectory.h"
#include <map>
#include <set>
#include <vector>
#include <utility>
#include <iostream>
#include <algorithm>
#include <memory>

// Split by luminosityBlock ranges with bins anchored at each run's minLb.
// Bins are [lo, hi) (upper exclusive). Filenames show hi-1 for readability.
void split_by_lumi(const char* inPath,
                               Long64_t maxPerFile = 100000,
                               const char* treeName = "Events",
                               const char* outPrefix = "byLumiRange",
                               UInt_t lbBinWidth = 10)
{
    if (lbBinWidth == 0) { std::cerr << "lbBinWidth must be > 0\n"; return; }

    // Open input
    std::unique_ptr<TFile> fin{ TFile::Open(inPath, "READ") };
    if (!fin || fin->IsZombie()) { std::cerr << "Failed to open: " << inPath << "\n"; return; }

    TTree* ev = dynamic_cast<TTree*>(fin->Get(treeName));
    if (!ev) { std::cerr << "Tree '" << treeName << "' not found.\n"; return; }

    // Fast scan: compute min/max luminosityBlock per run (no baseLb needed)
    std::map<UInt_t, std::pair<UInt_t, UInt_t>> runLbMinMax; // run -> (minLb, maxLb)
    UInt_t r = 0, lb = 0;

    ev->SetBranchStatus("*", 0);
    ev->SetBranchStatus("run", 1);
    ev->SetBranchStatus("luminosityBlock", 1);
    ev->SetBranchAddress("run", &r);
    ev->SetBranchAddress("luminosityBlock", &lb);

    const Long64_t nE = ev->GetEntries();
    for (Long64_t i = 0; i < nE; ++i) {
        ev->GetEntry(i);
        auto& mm = runLbMinMax[r];
        if (mm.first == 0 && mm.second == 0) { // initialize
            mm = {lb, lb};
        } else {
            mm.first  = std::min(mm.first,  lb);
            mm.second = std::max(mm.second, lb);
        }
    }
    ev->SetBranchStatus("*", 1);

    std::cout << "[split_by_lumiRanges] Runs: " << runLbMinMax.size() << "\n";

    // Keep a stable directory for creating files
    TDirectory* saveDir = gDirectory;

    // Process per run with bins anchored at minLb
    for (const auto& kv : runLbMinMax) {
        const UInt_t runVal = kv.first;
        const UInt_t minLb  = kv.second.first;
        const UInt_t maxLb  = kv.second.second;

        if (minLb > maxLb) continue;

        std::cout << "Run " << runVal << ": lumi range [" << minLb << ", " << maxLb << "]\n";

        // Anchor bins at minLb for this run
        for (UInt_t lo = minLb; lo <= maxLb; lo += lbBinWidth) {
            UInt_t hi = lo + lbBinWidth;          // [lo, hi)
            if (hi > maxLb + 1) hi = maxLb + 1;   // include tail

            // Selection for this run & lumi range
            const TString sel = TString::Format("run==%u && luminosityBlock>=%u && luminosityBlock<%u",
                                                runVal, lo, hi);

            const Long64_t nSel = ev->GetEntries(sel);
            if (nSel <= 0) continue;

            std::cout << "  (run=" << runVal << ", lb " << lo << " to " << (hi - 1) << ") -> "
                      << nSel << " events\n";

            // Build a uniquely named entry list; detach from ROOT ownership
            const TString elName = TString::Format("elist_run%u_lb%uto%u", runVal, lo, hi - 1);
            ev->Draw(TString(">>") + elName, sel, "entrylist");
            TEntryList* rawEl = static_cast<TEntryList*>(gDirectory->Get(elName));
            if (!rawEl) {
                std::cerr << "    Failed to build entry list: " << elName << "\n";
                continue;
            }
            rawEl->SetDirectory(nullptr);
            std::unique_ptr<TEntryList> elist(rawEl);

            ev->SetEntryList(elist.get());

            // Chunk into files of <= maxPerFile
            Long64_t start = 0;
            Long64_t idx   = 0;
            while (start < nSel) {
                const Long64_t thisN = std::min(maxPerFile, nSel - start);

                const TString outName = (nSel <= maxPerFile)
                    ? TString::Format("%s_run%u_lb%uto%u.root", outPrefix, runVal, lo, hi - 1)
                    : TString::Format("%s_run%u_lb%uto%u_part%03lld.root", outPrefix, runVal, lo, hi - 1, idx);

                saveDir->cd();
                std::unique_ptr<TFile> fout{ TFile::Open(outName, "RECREATE") };
                if (!fout || fout->IsZombie()) {
                    std::cerr << "    Cannot create " << outName << "\n";
                    break;
                }
                fout->SetCompressionLevel(6);

                // Copy from active entry list
                TTree* evOut = ev->CopyTree("", "", thisN, start);
                if (!evOut) {
                    std::cerr << "    CopyTree failed for " << outName << "\n";
                    break;
                }
                evOut->Write(treeName);
                fout->Write();
                std::cout << "    -> " << outName << "  (" << thisN << " events)\n";

                start += thisN;
                ++idx;
            }

            ev->SetEntryList(nullptr); // clear for next bin
        }
    }

    std::cout << "[split_by_lumiRanges] Done.\n";
}

