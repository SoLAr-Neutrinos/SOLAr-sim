/**
 * @author      : Daniele Guffanti (University and INFN Milano-Bicocca)
 * @file        : SLArNuDEXSetup.cc
 */

#include "physics/SLArNuDEXSetup.hh"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <unistd.h>

#include "G4BiasingProcessInterface.hh"
#include "G4EnvironmentUtils.hh"
#include "G4Exception.hh"
#include "G4HadronicInteraction.hh"
#include "G4HadronicParameters.hh"
#include "G4HadronicProcess.hh"
#include "G4HadronicProcessType.hh"
#include "G4Neutron.hh"
#include "G4ProcessManager.hh"

namespace fs = std::filesystem;

SLArNuDEXSetup::SLArNuDEXSetup(G4long seed)
{
  const char* data_dir = G4FindDataDir("G4NUDEXLIBDATA");
  if (data_dir == nullptr) {
    G4Exception("SLArNuDEXSetup::SLArNuDEXSetup", "NuDEX01", FatalException,
        "G4NUDEXLIB dataset not found. Build Geant4 with "
        "GEANT4_INSTALL_DATASETS_NUDEXLIB=ON or set G4NUDEXLIBDATA.");
    return;
  }

  const fs::path source = fs::absolute(data_dir);
  const std::string table = "GeneralStatNuclParameters.dat";
  std::ifstream input(source / table);
  if (!input) {
    G4Exception("SLArNuDEXSetup::SLArNuDEXSetup", "NuDEX02", FatalException,
        ("Cannot read " + (source / table).string()).c_str());
    return;
  }

  std::string dir_template = (fs::temp_directory_path() / "slar_nudex_XXXXXX").string();
  if (mkdtemp(dir_template.data()) == nullptr) {
    G4Exception("SLArNuDEXSetup::SLArNuDEXSetup", "NuDEX03", FatalException,
        "Cannot create temporary directory for the NuDEX dataset");
    return;
  }
  fTmpDir = dir_template;

  for (const auto& entry : fs::directory_iterator(source)) {
    if (entry.path().filename() != table) {
      fs::create_symlink(entry.path(), fTmpDir / entry.path().filename());
    }
  }

  // Range accepted by CLHEP::HepJamesRandom: [0, 900000000]
  const auto cascade_seed = 1 + static_cast<unsigned long>(seed) % 899999999UL;

  // Two header lines, then: Z A LD PSF MaxSpin MinLev BandWidth MaxExcEnergy
  //                         BrOption SampleGW seed1 seed2 seed3
  const std::size_t n_columns = 13;
  std::ofstream output(fTmpDir / table);
  std::string line;
  G4int n_line = 0;
  G4int n_rows = 0;
  while (std::getline(input, line)) {
    if (n_line++ >= 2) {
      std::istringstream stream(line);
      std::vector<std::string> columns;
      for (std::string word; stream >> word;) columns.push_back(word);
      if (columns.size() == n_columns) {
        columns.back() = std::to_string(cascade_seed);
        line.clear();
        for (const auto& column : columns) line += column + " ";
        n_rows++;
      }
    }
    output << line << "\n";
  }
  output.close();

  if (n_rows == 0 || !output) {
    G4Exception("SLArNuDEXSetup::SLArNuDEXSetup", "NuDEX04", FatalException,
        ("Unexpected format of " + table + ": cascade seed not set").c_str());
    return;
  }

  setenv("G4NUDEXLIBDATA", fTmpDir.c_str(), 1);
  G4HadronicParameters::Instance()->SetEnableNUDEX(true);
  G4cout << "NuDEX enabled (data: " << source.string()
    << ", cascade seed: " << cascade_seed << ")" << G4endl;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

SLArNuDEXSetup::~SLArNuDEXSetup()
{
  std::error_code ec;
  if (!fTmpDir.empty()) fs::remove_all(fTmpDir, ec);
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

G4bool SLArNuDEXSetup::IsActive()
{
  const auto* manager = G4Neutron::Definition()->GetProcessManager();
  if (manager == nullptr) return false;

  const auto* processes = manager->GetProcessList();
  for (std::size_t i = 0; i < processes->size(); i++) {
    G4VProcess* process = (*processes)[i];
    // With -b the hadronic process is wrapped by the biasing interface
    if (auto* biased = dynamic_cast<G4BiasingProcessInterface*>(process)) {
      process = biased->GetWrappedProcess();
    }
    auto* hadronic = dynamic_cast<G4HadronicProcess*>(process);
    if (hadronic == nullptr || hadronic->GetProcessSubType() != fCapture) continue;
    for (const auto* model : hadronic->GetHadronicInteractionList()) {
      if (model->GetModelName() == "nuDEX_neutronCapture" && model->GetMaxEnergy() > 0.) {
        return true;
      }
    }
  }
  return false;
}
