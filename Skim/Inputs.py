# Skim/Inputs.py

# Directory where skimmed files will be stored
eosSkimDir = "/eos/cms/store/group/phys_jetmet/rverma/nano-split-run/Skim"
#eosSkimDir = "/eos/cms/store/group/phys_jetmet/rverma/cms-jerc-run2/Skim"
#eosSkimDir = "root://hip-cms-se.csc.fi/store/user/rverma/cms-jerc-run2/Skim" 

# Years and Channels to process
Years = [
    #'2016Pre',
    #'2016Post',
    #'2017',
    #'2018',
    "2025C"
    
]

Channels = [
    #'ZeeJet',
    #'ZmmJet',
    'GamJet',
    #'GamJetFake',
    #'MultiJet',
    #'Wqqe',
    #'Wqqm',
    #'DiJet',
]

# VOMS Proxy path (adjust as needed)
vomsProxy = "x509up_u93032"

# Events per job
eventsPerJobMC = 1e6  # Number of events per job for MC
eventsPerJobData = 5e6  # Number of events per job for Data

