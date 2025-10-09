#include "NanoTree.h"
#include "Helper.h"
#include "TLeaf.h"

#include <iostream>
#include <stdexcept>

NanoTree::NanoTree(GlobalFlag& globalFlags) : globalFlags_(globalFlags) {}

NanoTree::~NanoTree() {
    delete fChain;
    delete fChainRuns;
}

// Helper function: Validate and open a file
TFile* NanoTree::validateAndOpenFile(const std::string& fullPath) {
    TFile* file = TFile::Open(fullPath.c_str(), "READ");
    if (!file || file->IsZombie()) {
        std::cerr << "Error: Failed to open or corrupted file " << fullPath << '\n';
        if (file) file->Close();
        return nullptr;
    }
    // Check file size (using 3000 bytes as a threshold)
    if (file->GetSize() < 3000) {
        std::cerr << "Warning: file " << fullPath << " has less than 3000 bytes, skipping.\n";
        file->Close();
        return nullptr;
    }
    // Make sure there really *are* keys in the file at all
    if (file->GetNkeys() == 0) {
        std::cerr << "Error: file " << fullPath << " has zero keys, skipping.\n";
        return nullptr;
    }

    // Check that the file contains the "Events" tree
    if (!file->GetListOfKeys()->Contains("Events")) {
        std::cerr << "Error: 'Events' not found in " << fullPath << '\n';
        file->Close();
        return nullptr;
    }
    // Check that the file contains the "Runs" tree
    if (!file->GetListOfKeys()->Contains("Runs")) {
        std::cerr << "Error: 'Runs' not found in " << fullPath << '\n';
        file->Close();
        return nullptr;
    }
    // Check the entries in the "Events" tree
    TTree* tree = file->Get<TTree>("Events");
    if (tree->GetEntries() == 0) {
        std::cerr << "Warning: 'Events' TTree in file " << fullPath << " has 0 entries. Skipping file.\n";
        file->Close();
        return nullptr;
    }
    return file;
}

// Helper function: Add file to TChains
bool NanoTree::addFileToChains(const std::string& fullPath) {
    auto before = fChain->GetListOfFiles()->GetEntriesFast();
    Int_t added = fChain->Add(fullPath.c_str());
    if (added == 0 || fChain->GetListOfFiles()->GetEntriesFast() == before) {
        std::cerr << "Warning: TChain::Add did not append " << fullPath << "\n";
        return false;
    }
    fChainRuns->Add(fullPath.c_str());
    return true;
}

void NanoTree::loadTree(std::vector<std::string> nanoFileList) {
    std::cout << "==> loadTree()\n";
    fChain->SetCacheSize(Helper::tTreeCatchSize);
    fChainRuns->SetCacheSize(Helper::tTreeCatchSize);
    bool isCopy = false;  // Set to true if you want to copy files locally
    std::string baseDir = "root://cms-xrd-global.cern.ch/";  // Default remote directory

    int totalFiles = 0;
    int addedFiles = 0;
    int failedFiles = 0;

    // Optimization parameters for xrdcp (when copying files locally)
    const int streams = 15;              // Number of parallel data streams
    const int tcpBufSize = 1048576;        // TCP buffer size (1MB)

    for (const auto& fileName : nanoFileList) {
        totalFiles++;
        std::string fullPath;

        if (isCopy) {
            // Example of copying the file locally (using system calls)
            std::string localFile = fileName.substr(fileName.find_last_of('/') + 1);
            std::string cmd = "xrdcp --streams " + std::to_string(streams) + " ";
            std::string remoteFile = baseDir + fileName;
            cmd += remoteFile + " " + localFile;
            std::cout << "Executing command: " << cmd << '\n';
            int ret = system(cmd.c_str());
            if (ret != 0) {
                std::cerr << "Error: Failed to copy " << remoteFile << " to local file " << localFile << '\n';
                failedFiles++;
                continue;  // Skip adding this file
            }
            if (!std::filesystem::exists(localFile)) {
                std::cerr << "Error: Local file " << localFile << " does not exist after copying.\n";
                failedFiles++;
                continue;
            }
            fullPath = localFile;
        } else {
            // Remote file handling: try local EOS path first
            std::filesystem::path filePath = "/eos/cms/" + fileName;
            if (std::filesystem::exists(filePath)) {
                baseDir = "/eos/cms/";
            } else {
                baseDir = "root://cms-xrd-global.cern.ch/";
            }
            fullPath = baseDir + fileName;
        }
        // Validate and open the file
        TFile* file = validateAndOpenFile(fullPath);
        if (!file) {
            failedFiles++;
            continue;
        }
        // Add file to the TChains
        if (!addFileToChains(fullPath)) {
            failedFiles++;
            file->Close();
            continue;
        }
        std::cout << fullPath << ", EntriesRuns: " << fChainRuns->GetEntries()
                  << ", Entries: " << fChain->GetEntries() << '\n';
        addedFiles++;
        file->Close();
    }

    // Final summary
    std::cout << "==> Finished loading files.\n";
    std::cout << "Total files processed: " << totalFiles << '\n';
    std::cout << "Successfully added files: " << addedFiles << '\n';
    std::cout << "Failed to add files: " << failedFiles << '\n';

    if (fChain->GetNtrees() == 0) {
        std::cerr << "Error: No valid ROOT files were added to the TChain. Exiting.\n";
        return;
    }
    // Default: keep everything off; processing class will enable as needed
    fChain->SetBranchStatus("*", false);
    fChainRuns->SetBranchStatus("*", true);

    eventsNotifier_ = std::make_unique<ChainNotifier>(fChain, "Events");
    runsNotifier_   = std::make_unique<ChainNotifier>(fChainRuns, "Runs");
    fChain->SetNotify(eventsNotifier_.get());
    fChainRuns->SetNotify(runsNotifier_.get());
}

auto NanoTree::getEntries() const -> Long64_t {
    return fChain->GetEntries();
}

auto NanoTree::getEntriesRuns() const -> Long64_t {
    return fChainRuns->GetEntries();
}

void NanoTree::primeChain() {
    if (!fChain) throw std::runtime_error("primeChain: fChain is null");
    // Ensure a current tree exists (needed before SetBranchAddress on TChain)
    if (fChain->GetTreeNumber() < 0 || !fChain->GetTree()) {
        Long64_t rc = fChain->LoadTree(0);
        if (rc < 0) {
            throw std::runtime_error("primeChain: LoadTree(0) failed (rc=" + std::to_string(rc) + ")");
        }
    }
}

