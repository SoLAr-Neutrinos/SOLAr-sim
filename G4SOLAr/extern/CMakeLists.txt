######################################################################
# @author      : Daniele Guffanti (daniele.guffanti@mib.infn.it)
# @file        : CMakeLists
# @created     : mercoledì lug 06, 2022 15:51:36 CEST
######################################################################

cmake_minimum_required(VERSION 3.10)
project(G4SOLAr_external) 

list(APPEND CMAKE_PREFIX_PATH $ENV{ROOTSYS} 
  CMAKE_LIBRARY_OUTPUT_DIRECTORY)

set(CMAKE_EXPORT_COMPILE_COMMANDS 1)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Choose which external generators should be installed. The names match the 
# options used to configure SOLAr-sim
option(SLAR_MARLEY_INTERFACE "Install MARLEY" ON)
option(SLAR_BXDECAY0_INTERFACE "Install BxDecay0" ON)

find_package(Geant4 REQUIRED)
find_package(ROOT REQUIRED COMPONENTS RIO Core)

if (NOT CMAKE_INSTALL_PREFIX) 
  set(CMAKE_INSTALL_PREFIX ${PROJECT_SOURCE_DIR})
endif()

message(STATUS "CMAKE_INSTALL_PREFIX=${CMAKE_INSTALL_PREFIX}")

include(ExternalProject)
ExternalProject_Add("rapidjson"
  SOURCE_DIR      ${PROJECT_SOURCE_DIR}/src/rapidjson
  BINARY_DIR      ${CMAKE_CURRENT_BINARY_DIR}/rapidjson-build
  INSTALL_DIR     ${CMAKE_INSTALL_PREFIX}/rapidjson
  UPDATE_DISCONNECTED 0
  GIT_REPOSITORY  "https://github.com/Tencent/rapidjson.git"
  CMAKE_ARGS -DCMAKE_INSTALL_PREFIX=${CMAKE_INSTALL_PREFIX}/rapidjson -DRAPIDJSON_BUILD_DOC=OFF -DRAPIDJSON_BUILD_EXAMPLES=OFF -DRAPIDJSON_BUILD_TESTS=OFF
  BUILD_COMMAND cmake --build . -j 4
  INSTALL_COMMAND cmake --install .
  )

if (SLAR_BXDECAY0_INTERFACE)
ExternalProject_Add("bxdecay0"
  SOURCE_DIR ${PROJECT_SOURCE_DIR}/src/bxdecay0
  BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR}/bxdecay0-build
  INSTALL_DIR     ${CMAKE_INSTALL_PREFIX}/bxdecay0
  GIT_REPOSITORY "https://github.com/BxCppDev/bxdecay0.git"
  GIT_TAG "develop"
  UPDATE_DISCONNECTED 0
  CMAKE_ARGS -DCMAKE_INSTALL_PREFIX=${CMAKE_INSTALL_PREFIX}/bxdecay0 -DBXDECAY0_WITH_GEANT4_EXTENSION="ON" -DGeant4_DIR="${Geant4_DIR}"
  BUILD_COMMAND cmake --build . -j 4
  INSTALL_COMMAND cmake --install .
  )
endif()

if (SLAR_MARLEY_INTERFACE)
ExternalProject_Add("marley"
  SOURCE_DIR ${PROJECT_SOURCE_DIR}/src/marley
  BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR}/marley-build
  INSTALL_DIR     ${CMAKE_INSTALL_PREFIX}/marley
  GIT_REPOSITORY "https://github.com/MARLEY-MC/marley.git"
  GIT_TAG "v2.1.0"
  UPDATE_DISCONNECTED 0
  CMAKE_ARGS -DCMAKE_INSTALL_PREFIX=${CMAKE_INSTALL_PREFIX}/marley -DCMAKE_BUILD_TYPE=Release -DROOT_FIND_MODE=cmake -DROOT_DIR=${ROOT_DIR}
  BUILD_COMMAND cmake --build . -j 4
  INSTALL_COMMAND cmake --install .
  )
endif()
