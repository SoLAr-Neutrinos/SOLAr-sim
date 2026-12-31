# G4SOLAr external dependencies

`G4SOLAr` integrates a few external projects that are not part of this 
repository. `RapidJSON` is **required** to build and run `SOLAr-sim`, while 
the external generators are enabled by default but can be switched off.

[MARLEY](https://www.marleygen.org/)
and [BxDecay0](https://github.com/BxCppDev/bxdecay0) 
are two external generators 
for producing low-energy neutrino interactions and radioactive decays
respectively, while [RapidJSON](https://rapidjson.org/) is a fast `json`
parser for C++.

Detailed installation instructions can be found in the respective 
repositories/websites. For installing the dependencies in this 
project we provide a `cmake` script that will download, build and install 
the three packages. 

| Package | Required version | `cmake` option to disable it |
|---|---|---|
| RapidJSON | - | required |
| MARLEY | 2.1.0 or later, built with ROOT support | `-DSLAR_MARLEY_INTERFACE=OFF` |
| BxDecay0 | - | `-DSLAR_BXDECAY0_INTERFACE=OFF` |

The same options must be passed both to this script and to the `SOLAr-sim` build.

In order to install the external dependencies follow these steps:

1. Download the `G4SOLAr/SOLAr-sim` package (if you haven't done it yet)
2. Move into the `G4SOLAr/extern/` folder, create a `build/` and an `install/` directory, 
    and then run the `cmake` script
```bash
$ cd G4SOLAr/G4SOLAr/extern
$ mkdir build install && cd build/
$ cmake -DCMAKE_INSTALL_PREFIX=../install -DGeant4_DIR=/path/to/geant4/installation ..
& make 
```

After these commands, the directory indicated by `CMAKE_INSTALL_PREFIX ` 
(in this case `G4SOLAr/extern/install`) should contain the 
installation folders of the above-mentioned packages. 

**Upgrading from MARLEY v1**: remove the old `install/marley` folder before 
running the script. MARLEY v2 does not use the `MARLEY` environment variable: 
data files are located from the position of the library. Custom configurations must be updated because 
`ve40ArCC_Bhattacharya2009.react` is no longer available under that name: use
`"reactions" : ["ve40ArCC_HF-CRPA.react", "ve40ArCC_Bhattacharya2009-Discrete.react"]` 
for the recommended v2 model.
