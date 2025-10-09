#include "RunChannel.h"
#include "ReadConfig.h"

#include <fstream>
#include <stdexcept>
#include <iostream>
#include <unordered_set>
#include <sstream>   // add this include

RunChannel::RunChannel(GlobalFlag& globalFlags)
    : globalFlags_(globalFlags) {
}

void RunChannel::runEventLoop(NanoTree* nanoT, TFile* fout) {
    const Long64_t nentries = nanoT->getEntries();
    std::cout << "\nSample has " << nentries << " entries\n";

    nanoT->primeChain();                 // ensure current tree
    fout->cd();                          // write results into fout

    // Build selection: "run==R1 || run==R2 || ..."
    std::ostringstream sel;
    for (size_t i = 0; i < runsToSplitList_.size(); ++i) {
        if (i) sel << " || ";
        sel << "run==" << runsToSplitList_[i];
    }
    const std::string cut = sel.str();
    std::cout << (cut.empty()
        ? "[RunChannel] runsToSplit empty → copying ALL events.\n"
        : "[RunChannel] Selection: " + cut + "\n");

    // IMPORTANT: enable branches so TTreeFormula and CopyTree can use them
    nanoT->fChain->SetBranchStatus("*", true);  // make all branches active

    // Copy selected entries (works with TChain)
    TTree* newTree = nanoT->fChain->CopyTree(cut.empty() ? "" : cut.c_str());
    if (!newTree) throw std::runtime_error("CopyTree failed: returned null TTree.");

    newTree->SetAutoSave(0);
    newTree->Write("", TObject::kOverwrite);
    std::cout << "nEvents_Skim = " << newTree->GetEntries() << "\n";
}
/*
void RunChannel::runEventLoop(NanoTree* nanoT, TFile* fout) {
    nanoT->primeChain();
    fout->cd();

    // Build selection string
    std::ostringstream sel;
    for (size_t i = 0; i < runsToSplitList_.size(); ++i) {
        if (i) sel << " || ";
        sel << "run==" << runsToSplitList_[i];
    }
    const std::string cut = sel.str();
    std::cout << (cut.empty()
        ? "[RunChannel] runsToSplit empty → copying ALL events.\n"
        : "[RunChannel] Selection: " + cut + "\n");

    // 1) Enable only what's needed for the cut and build an entry list
    nanoT->fChain->SetBranchStatus("*", false);
    nanoT->fChain->SetBranchStatus("run", true);               // formula input
    nanoT->fChain->Draw(">>_elist_tmp", cut.c_str(), "entrylist");
    auto* elist = dynamic_cast<TEntryList*>(gDirectory->Get("_elist_tmp"));
    if (!elist) throw std::runtime_error("Failed to build TEntryList");
    nanoT->fChain->SetEntryList(elist);                        // restrict entries

    // 2) Enable all branches so they are copied, then copy entries in the list
    nanoT->fChain->SetBranchStatus("*", true);
    TTree* newTree = nanoT->fChain->CopyTree("");              // uses EntryList
    if (!newTree) throw std::runtime_error("CopyTree with EntryList returned null");

    newTree->SetAutoSave(0);
    newTree->Write("", TObject::kOverwrite);
    std::cout << "nEvents_Skim = " << newTree->GetEntries() << "\n";

    // Cleanup (optional)
    nanoT->fChain->SetEntryList(nullptr);
    delete elist;
}
*/

int RunChannel::Run(std::shared_ptr<NanoTree>& nanoT, ReadConfig &readConfig, TFile* fout) {
    fout->cd();

    // Pull the run list from config
    runsToSplitList_ = readConfig.getRunsToSplit();

    runEventLoop(nanoT.get(), fout);
    return EXIT_SUCCESS;
}

