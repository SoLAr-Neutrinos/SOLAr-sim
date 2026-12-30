/**
 * @author      Daniele Guffanti (University and INFN Milano-Bicocca)
 * @file        SLArDetectorConstruction.cc
 * @created     Wed Nov 16, 2022 09:44:58 CET
 */

#include "rapidjson/document.h"
#include "rapidjson/filereadstream.h"

#include "action/SLArRunAction.hh"
#include "SLArDebugUtils.hh"
#include "SLArAnalysisManager.hh"
#include "physics/SLArCrossSectionBiasing.hh"

#include "detector/SLArDetectorConstruction.hh"
#include "geo/SLArGeoUtils.hh"

#include "detector/SLArBaseDetModule.hh"
#include "detector/TPC/SLArDetTPC.hh"
#include "SensitiveDetectors/SLArLArSD.hh"
#include "SensitiveDetectors/SLArExtScorerSD.hh"

#include "detector/Anode/SLArDetReadoutTile.hh"
#include "SensitiveDetectors/SLArReadoutTileSD.hh"

#include "SensitiveDetectors/SLArSuperCellSD.hh"

#include "config/SLArCfgAnode.hh"
#include "config/SLArCfgBaseSystem.hh"
#include "config/SLArCfgReadoutTile.hh"
#include "config/SLArCfgMegaTile.hh"

#include "G4SubtractionSolid.hh"
#include "G4LogicalBorderSurface.hh"
#include "G4LogicalSkinSurface.hh"
#include "G4Box.hh"
#include "G4Tubs.hh"
#include "G4LogicalVolume.hh"
#include "G4ThreeVector.hh"
#include "G4RotationMatrix.hh"
#include "G4PVPlacement.hh"
#include "G4VisAttributes.hh"
#include "G4PVParameterised.hh"

#include "G4SDManager.hh"
#include "G4PhysicalVolumeStore.hh"
#include "G4VSensitiveDetector.hh"
#include "G4MultiFunctionalDetector.hh"
#include "G4RunManager.hh"
#include "G4GeometryManager.hh"
#include "G4PSTermination.hh"
#include "G4PSNofSecondary.hh"
#include "G4SDParticleFilter.hh"
#include "G4SDParticleWithEnergyFilter.hh"
#include "G4UnitsTable.hh"

#include <G4Exception.hh>
#include <fstream>

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

/**
 * @details Standard constructor of the SLArDetectorConstruction class, 
 * setting the geometry configuration file and the material description table
 *
 * @param geometry_cfg_file Geometry configuration file 
 * @param material_db_file Material description table
 */
SLArDetectorConstruction::SLArDetectorConstruction(
    G4String geometry_cfg_file, G4String material_db_file)
  : G4VUserDetectorConstruction(),
  fGeometryCfgFile(geometry_cfg_file), 
  fMaterialDBFile(material_db_file)
{ 
  fDetectorMsgr = new SLArDetectorConstructionMsgr(this);

#ifdef SLAR_DEBUG
  printf("SLArDetectorConstruction Build with\ngeometry %s\nmaterials %s\n",
      fGeometryCfgFile.c_str(), fMaterialDBFile.c_str());
#endif
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

SLArDetectorConstruction::~SLArDetectorConstruction(){
  G4cerr << "Deleting SLArDetectorConstruction... " << G4endl;
  for (G4int i=0; i<G4int(fVisAttributes.size()); ++i) 
  {
    delete fVisAttributes[i];
  }

  G4cerr << "SLArDetectorConstruction DONE" << G4endl;
}

//....oooOO0OOooo........oooOO0OOooo........oooOO0OOooo........oooOO0OOooo......

/**
 * @details Detector initilization. 
 * Parse the geometry configuration of the world and of all the other 
 * detector components. Configuration of the cryostat and LAr target is 
 * passed to fTPC together with the materials table. 
 * The configuration of the readout system is treated by the InitPix 
 * and InitPDS functions. 
 */
void SLArDetectorConstruction::Init() {
#ifdef SLAR_DEBUG
  printf("SLArDetectorConstruction::Init\ngeometry: %s\nmaterials: %s\n", 
      fGeometryCfgFile.c_str(), fMaterialDBFile.c_str());
#endif
  SLArAnalysisManager* SLArAnaMgr = SLArAnalysisManager::Instance();
  SLArAnaMgr->fAnaMsgr->AssignDetectorConstruction(this);

  // open geometry configuration file
  FILE* geo_cfg_file = std::fopen(fGeometryCfgFile, "r");
  if (geo_cfg_file == nullptr) {
    fprintf(stderr, "Unable to open geometry configuration file %s\n", 
        fGeometryCfgFile.c_str()); 
    exit( EXIT_FAILURE ); 
  }
  char readBuffer[65536];
  rapidjson::FileReadStream is(geo_cfg_file, readBuffer, sizeof(readBuffer));

  rapidjson::Document d;
  d.ParseStream<rapidjson::kParseCommentsFlag>(is);
  assert(d.IsObject());
  //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - 
  // Parse world dimensions
  if (d.HasMember("World")) {
    const rapidjson::Value& wrld = d["World"]; 
    debug::require_json_member(wrld, "dimensions"); 
    debug::require_json_type(wrld["dimensions"], rapidjson::kArrayType);
    fWorldGeoPars.ReadFromJSON(wrld["dimensions"].GetArray());
    debug::require_json_member(wrld, {"materials", "base_material"});
    fWorldMatPars.ReadFromJSON( wrld ); 
  } else {
    G4ExceptionDescription ed;
    ed << "Missing required JSON member: World. Using default world dimensions and material.\n";
    ed << "Default world dimensions: size_x = 5 m, size_y = 8 m, size_z = 20 m\n";
    ed << "Default world material: Air\n";
    fWorldGeoPars.RegisterGeoPar("size_x", 5*CLHEP::m); 
    fWorldGeoPars.RegisterGeoPar("size_y", 8*CLHEP::m); 
    fWorldGeoPars.RegisterGeoPar("size_z",20*CLHEP::m); 

    fWorldMatPars.RegisterMaterial("base_material", "Air");

    G4Exception("SLArDetectorConstruction::Init", "WorldConfig001", JustWarning, ed);
  }

  //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - 
  // Parse carvern dimensions
  rapidjson::Value* jhall = nullptr;
  if (d.HasMember("ExperimentalHall")) {
    jhall = &d["ExperimentalHall"];
  } else if (d.HasMember("Cavern")) {
    jhall = &d["Cavern"];
  } else if (d.HasMember("ExpHall")) {
    jhall = &d["ExpHall"];
  } else {
    fprintf(stderr, "No cavern or experimental hall description found\n");
    exit( EXIT_FAILURE ); 
  }
  InitExpHall(*jhall);

  //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - 
  // Parse shielding description
  if (d.HasMember("Shielding")) {
    G4cout << "SLArDetectorConstruction::Init Shielding" << G4endl;
    InitShielding(d["Shielding"]); 
  }

  //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
  // Initialize TPC objects
  G4cout << "SLArDetectorConstruction::Init TPC" << G4endl;
  InitTPC(d["TPC"]); 
  InitCathode(d["Cathode"]);

  //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
  // Initialize and build the LAr Target
  InitTarget(d); 
  BuildTarget();

  //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
  // Initialize the cryostat
  fCryostat = new SLArDetCryostat(); 
  if (d.HasMember("Cryostat")) {
    if (fLArTargetShape == geo::kBox) {
      fCryostat->SetShape(geo::kBox);
      fCryostat->SetGeoPar( "target_size_x", fLArTarget->GetGeoPar("det_size_x") ); 
      fCryostat->SetGeoPar( "target_size_y", fLArTarget->GetGeoPar("det_size_y") ); 
      fCryostat->SetGeoPar( "target_size_z", fLArTarget->GetGeoPar("det_size_z") ); 
    }
    else if (fLArTargetShape == geo::kTub) {
      fCryostat->SetShape(geo::kTub);
      fCryostat->SetGeoPar( "target_radius", fLArTarget->GetGeoPar("det_radius") );
      fCryostat->SetGeoPar( "target_length", fLArTarget->GetGeoPar("det_length") );
    }
    fCryostat->InitCryostatStructure(d["Cryostat"]);

    G4cout << "SLArDetectorConstruction::Init Cryostat DONE" << G4endl;
  }

  //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - 
  // Initialize Photodetectors
  if (d.HasMember("OpDetModules")) {
    debug::require_json_type(d["OpDetModules"], rapidjson::kArrayType);

    size_t opdet_idx = 0; 
    for (const auto &jopdet : d["OpDetModules"].GetArray()) {
      debug::ScopedErrorContext opdet_context("OpDetModules[" + std::to_string(opdet_idx++) + "]");
      debug::require_json_type(jopdet, rapidjson::kObjectType);
      debug::require_json_member(jopdet, "module_type");
      debug::require_json_member(jopdet, "name");
      G4String mod_type = jopdet["module_type"].GetString();
      SLArOpticalDetector* opdet = nullptr;
      if (mod_type == "SuperCell") {
        G4cout << "SLArDetectorConstruction::Init SuperCells" << G4endl;
        opdet = InitSuperCell(jopdet);
        G4cout << "SuperCell model " << opdet->GetOpDetModelName() << " initialized" << G4endl;
      }
      else if (mod_type == "SiPM") {
        G4cout << "SLArDetectorConstruction::Init SiPMs" << G4endl;
        opdet = InitSiPM(jopdet);
        G4cout << "SiPM model " << opdet->GetOpDetModelName() << " initialized" << G4endl;
      }
      else {
        G4String err_msg = "Invalid optical detector module type specified in JSON configuration!";
        err_msg += " Valid options are: 'SuperCell' and 'SiPM'. Found: " + mod_type;
        G4Exception("SLArDetectorConstruction::Init()", 
            "InvalidOpDetModuleType", FatalException, 
            err_msg.data());
      }
      fOpDetCatalog.insert( std::make_pair(opdet->GetOpDetModelName(), std::move(opdet) ) );
      G4cout << "OpDet model " << opdet->GetOpDetModelName() << " initialized and added to catalog" << G4endl;
    }
  }
  else if (d.HasMember("SuperCell")) {
    G4cout << "SLArDetectorConstruction::Init SuperCells" << G4endl;
    fSuperCell = InitSuperCell( d["SuperCell"].GetObj() ); 
    G4cout << "SLArDetectorConstruction::Init SuperCells DONE" << G4endl;
  }

  if (d.HasMember("PhotoDetectionSystem")) {
    InitPDS(d["PhotoDetectionSystem"]); 
    G4cout << "SLArDetectorConstruction::Init PDS DONE" << G4endl;
  }

  //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - 
  // Initialize ReadoutTile
  if (d.HasMember("ReadoutTile") && d.HasMember("Anode")) {
    G4cout << "SLArDetectorConstruction::Init Pix..." << G4endl;
    InitReadoutTile(d["ReadoutTile"].GetObj()); 
    InitAnode(d["Anode"]); 
    G4cout << "SLArDetectorConstruction::Init Pix DONE" << G4endl;
  }

  std::fclose(geo_cfg_file);
}

void SLArDetectorConstruction::InitExpHall(const rapidjson::Value& jexp) {
  fExpHall = new SLArDetExpHall(); 
  fExpHall->Init(jexp); 
}

void SLArDetectorConstruction::InitShielding(const rapidjson::Value& jshield) {
  if (jshield.IsArray()) {
    for (const auto& shielding_wall : jshield.GetArray()) {
      fShielding.emplace_back( new SLArDetShielding() ); 
      auto& shield = fShielding.back();
      shield->Init(shielding_wall);
    }
  }
  else if (jshield.IsObject()) {
    fShielding.emplace_back( new SLArDetShielding() ); 
    auto& shield = fShielding.back();
    shield->Init(jshield);
  }
  else {
    G4Exception("SLArDetectorConstruction::InitShielding()",
        "InvalidGeometryConfig",
        FatalException,
        "Shielding configuration must be an object or an array of objects");
  }
  return;
}

void SLArDetectorConstruction::InitTPC(const rapidjson::Value& jtpc) {
  debug::require_json_type(jtpc, rapidjson::kArrayType);
  //loop over TPC modules
  for (auto &tpc : jtpc.GetArray()) {
    SLArDetTPC* detTPC = new SLArDetTPC(); 
    detTPC->Init(tpc); 
    fTPC.insert(std::make_pair(detTPC->GetID(), detTPC)); 
  }

}

void SLArDetectorConstruction::InitCathode(const rapidjson::Value& jcathode) {
  debug::require_json_type(jcathode, rapidjson::kArrayType); 

  for (const auto &jcath : jcathode.GetArray()) {
    SLArDetCathode* detCathode = new SLArDetCathode(); 
    detCathode->Init(jcath); 
    fCathode.insert(std::make_pair(detCathode->GetID(), detCathode)); 
  }
} 

SLArDetSuperCell* SLArDetectorConstruction::InitSuperCell(const rapidjson::Value& jsupercell) {
  auto supercell = new SLArDetSuperCell(); 
  debug::require_json_member(jsupercell, "dimensions");
  debug::require_json_type(jsupercell["dimensions"], rapidjson::kArrayType);
  debug::require_json_member(jsupercell, "materials");
  debug::require_json_type(jsupercell["materials"], rapidjson::kArrayType);
  supercell->Init(jsupercell);
  return supercell;
}

SLArDetSiPM* SLArDetectorConstruction::InitSiPM(const rapidjson::Value& jsipm) {
  auto sipm = new SLArDetSiPM(); 
  debug::require_json_member(jsipm, "dimensions");
  debug::require_json_type(jsipm["dimensions"], rapidjson::kArrayType);
  debug::require_json_member(jsipm, "materials");
  debug::require_json_type(jsipm["materials"], rapidjson::kArrayType);
  sipm->Init(jsipm);
  sipm->GetGeoInfo()->ReadFromJSON(jsipm["dimensions"].GetArray()); 
  return sipm;
}


/**
 * @details Construct the fSuperCell object and parse the supercell 
 * geometry from the pds object described in the geometry configuration
 * file. 
 * After this first step, the method creates a SuperCell system configuration 
 * object and registers all the SuperCell arrays defined in the pds["modules"]
 * section and finally the configuration is registered by the analysis manager
 *
 * @param pds supercell system description
 */
void SLArDetectorConstruction::InitPDS(const rapidjson::Value& jconf) {
  debug::require_json_type(jconf, rapidjson::kArrayType);

  for (const auto &jarray : jconf.GetArray()) {
    SLArDetOpDetArray* opdetArrray = new SLArDetOpDetArray(); 
    opdetArrray->Init(jarray); 
    fOpDetArray.insert( std::make_pair(opdetArrray->GetID(), opdetArrray) ); 
  }

  return;
}

/*
 *  printf("Building SuperCell configuration object...\n");
 *  SLArCfgSystemSuperCell* pdsCfg = new SLArCfgSystemSuperCell("PDSCfg"); 
 *  if (pds.HasMember("modules")) {
 *    printf("is modules an array?\n");
 *    assert(pds["modules"].IsArray());
 *    printf("yes\n"); 
 *    for (const auto &mdl : pds["modules"].GetArray()) {
 *      printf("[%i] Module %s\n", mdl["id"].GetInt(), mdl["name"].GetString());
 *
 *      SLArCfgSuperCellArray* sc_array = 
 *        new SLArCfgSuperCellArray(mdl["name"].GetString(), mdl["id"].GetInt());
 *      sc_array->SetIdx(mdl["id"].GetInt()); 
 *
 *      if (mdl.HasMember("positions")) {
 *        assert(mdl["positions"].IsArray());
 *        for (const auto &isc : mdl["positions"].GetArray()) {
 *          SLArCfgSuperCell* scCfg = new SLArCfgSuperCell(); 
 *          const char* cunit = isc["unit"].GetString(); 
 *          auto xyz = isc["xyz"].GetArray(); 
 *          auto rot = isc["rot"].GetArray(); 
 *
 *          scCfg->SetIdx(isc["copy"].GetInt()); 
 *
 *          scCfg->SetX(xyz[0].GetDouble()*G4UIcommand::ValueOf(cunit)); 
 *          scCfg->SetY(xyz[1].GetDouble()*G4UIcommand::ValueOf(cunit)); 
 *          scCfg->SetZ(xyz[2].GetDouble()*G4UIcommand::ValueOf(cunit)); 
 *
 *          scCfg->SetPhi  (rot[0].GetDouble()*TMath::DegToRad()); 
 *          scCfg->SetTheta(rot[1].GetDouble()*TMath::DegToRad()); 
 *          scCfg->SetPsi  (rot[2].GetDouble()*TMath::DegToRad()); 
 *
 *          scCfg->Set2DSize_X(fSuperCell->GetGeoPar("cell_z")); 
 *          scCfg->Set2DSize_Y(fSuperCell->GetGeoPar("cell_x")); 
 *
 *          if (isc.HasMember("norm")) {
 *            assert(isc["norm"].IsArray()); 
 *            scCfg->SetNormal(
 *                  isc["norm"].GetArray()[0].GetDouble(),
 *                  isc["norm"].GetArray()[1].GetDouble(),
 *                  isc["norm"].GetArray()[2].GetDouble()
 *                ); 
 *          }
 *
 *          sc_array->RegisterElement(scCfg); 
 *        }
 *      }
 *
 *      pdsCfg->RegisterElement(sc_array);
 *    }
 *  }
 *
 *
 *  SLArAnalysisManager::Instance()->LoadPDSCfg(pdsCfg);
 *
 *}
 *
 */

void SLArDetectorConstruction::SetupReadoutTile(const rapidjson::Value& jtilemodel)
{
  G4String model_name = (jtilemodel.HasMember("name")) ? 
    jtilemodel["name"].GetString() : "default";

  fReadoutTileCatalog.emplace(model_name, new SLArDetReadoutTile());
  auto& readout_tile = fReadoutTileCatalog.at(model_name); 
  printf("SLArDetectorConstruction::SetupReadoutTile: %s [%p]\n", 
      model_name.c_str(), static_cast<void*>(readout_tile));
  debug::ScopedErrorContext rt_context("SetupReadoutTile["+ model_name+"]");

  debug::require_json_member(jtilemodel,  "materials");
  debug::require_json_member(jtilemodel, "dimensions"); 
  debug::require_json_member(jtilemodel, "components"); 
  debug::require_json_member(jtilemodel,  "unit_cell"); 

  readout_tile->GetGeoInfo()->ReadFromJSON(jtilemodel["dimensions"].GetArray()); 
  readout_tile->GetMaterialsInfo().ReadFromJSON(jtilemodel);
  readout_tile->BuildComponentsDefinition(jtilemodel["components"]); 
  readout_tile->BuildUnitCellStructure(jtilemodel["unit_cell"]); 
  readout_tile->BuildMaterial(fMaterialDBFile);
  return;
}

/**
 * @details Parse the description of the pixelated anode readout system. 
 * Build the fReadoutTile object, setup the anode readout configuration
 * according to the description provided in pixsys["modules"] and finally 
 * source the configuration to the analysis manager. 
 *
 * @param pixsys Pixelated anode readout description
 */
void SLArDetectorConstruction::InitReadoutTile(const rapidjson::Value& pixsys) 
{
  if (pixsys.HasMember("tile_model") == false) {
    fprintf(stderr, "SLArDetectorConstruction::InitReadoutTiles: "
        "No model description found in the readout tile configuration\n");
    exit( EXIT_FAILURE ); 
  }
  const auto& jmodel = pixsys["tile_model"];
  if (jmodel.IsObject()) {
    SetupReadoutTile(jmodel);
  }
  else if (jmodel.IsArray()) {
    for (const auto &jmod : jmodel.GetArray()) {
      assert(jmod.IsObject());
      SetupReadoutTile(jmod);
    }
  }

  if (pixsys.HasMember("tile_assembly")) {
    debug::require_json_type(pixsys["tile_assembly"], rapidjson::kArrayType); 

    for (const auto &mtile : pixsys["tile_assembly"].GetArray()) {
      // Setup megatile
      if (mtile.HasMember("name")) {
        printf("SLArDetectorConstruction::InitReadoutTile: Setting up %s tile assembly\n", 
            mtile["name"].GetString()); 
      } 
      SLArDetReadoutTileAssembly* megatile = new SLArDetReadoutTileAssembly(); 

      debug::require_json_member(mtile, "name");
      debug::require_json_member(mtile, "dimensions");
      debug::require_json_type(mtile["dimensions"], rapidjson::kArrayType);
      megatile->GetGeoInfo()->ReadFromJSON(mtile["dimensions"].GetArray()); 
      debug::require_json_member(mtile, {"materials", "base_material"});
      megatile->GetMaterialsInfo().ReadFromJSON(mtile);
      megatile->BuildMaterial(fMaterialDBFile); 

      fReadoutMegaTile.insert(std::make_pair(mtile["name"].GetString(), megatile)); 

      if (mtile.HasMember("tile_model")) {
        assert(mtile["tile_model"].IsString()); 
        megatile->SetBaseTileModel(mtile["tile_model"].GetString());
      } else {
        megatile->SetBaseTileModel("default");
      }
      fReadoutMegaTile.insert(std::make_pair(mtile["name"].GetString(),megatile)); 
    } // end of Megatile models loop
  } // endif pixsys.HasMember("tile_assembly")
}

void SLArDetectorConstruction::InitAnode(const rapidjson::Value& jconf) {
  assert(jconf.IsArray()); 

  size_t anode_idx = 0;
  for (const auto &janode : jconf.GetArray()) {
    debug::ScopedErrorContext anode_context("Anode[" + std::to_string(anode_idx++) + "]");
    SLArDetAnodeAssembly* detAnode = new SLArDetAnodeAssembly(); 
    detAnode->Init(janode); 
    fAnodes.insert( std::make_pair(detAnode->GetID(), detAnode) ); 
  }

}

void SLArDetectorConstruction::InitTarget(const rapidjson::Value& d) {
  const G4double eps = 1*CLHEP::mm;
  fLArTarget = new SLArBaseDetModule();
  fLArTargetShape = geo::kBox; // default: preserves existing behaviour

  if (d.HasMember("LArTarget")) {
    debug::require_json_type(d["LArTarget"], rapidjson::kObjectType);
    const auto& jlar_target = d["LArTarget"].GetObject();

    // --- Shape selection ---
    if (jlar_target.HasMember("shape")) {
      fLArTargetShape = geo::get_geo_shape_code(jlar_target["shape"].GetString());
      if (fLArTargetShape != geo::kBox && fLArTargetShape != geo::kTub) {
        G4Exception("SLArDetectorConstruction::InitTarget()",
            "InvalidTargetShape", FatalException,
            "Invalid LAr target shape specified in JSON configuration! Valid options are: 'box' and 'cylinder' (or 'tub')");
      }
    }

    // --- Material ---
    debug::require_json_member(jlar_target, {"materials", "base_material"});
    fLArTarget->GetMaterialsInfo().ReadFromJSON(jlar_target);

    // --- Position ---
    G4ThreeVector pos(0., 0., 0.);
    if (jlar_target.HasMember("position")) {
      const auto& jpos = jlar_target["position"];
      debug::require_json_type(jpos, rapidjson::kObjectType);
      debug::require_json_member(jpos, "xyz");
      const G4double uval = unit::GetJSONunit(jpos);
      const auto& jxyz = jpos["xyz"].GetArray();
      assert(jxyz.Size() == 3);
      pos.set(jxyz[0].GetDouble()*uval,
              jxyz[1].GetDouble()*uval,
              jxyz[2].GetDouble()*uval);
    }
    fLArTarget->SetGeoPar("det_pos_x", pos.x());
    fLArTarget->SetGeoPar("det_pos_y", pos.y());
    fLArTarget->SetGeoPar("det_pos_z", pos.z());

    // --- Rotation ---
    if ( jlar_target.HasMember("rot") ) {
      const auto& jrot = jlar_target["rot"];
      debug::require_json_type(jrot, rapidjson::kObjectType);
      debug::require_json_member(jrot, "val");
      debug::require_json_type(jrot["val"], rapidjson::kArrayType);
      assert(jrot["val"].GetArray().Size() == 3);
      G4double vunit = unit::Unit2Val(jrot["unit"]); 
      double eulerAngles[3] = {0.}; 
      G4int idim = 0; 
      for (const auto &v : jrot["val"].GetArray()) {
        eulerAngles[idim] = v.GetDouble()*vunit; 
        idim++; 
      }
   
      fLArTarget->SetGeoPar("det_rot_phi",   eulerAngles[0]);
      fLArTarget->SetGeoPar("det_rot_theta", eulerAngles[1]);
      fLArTarget->SetGeoPar("det_rot_psi",   eulerAngles[2]);
    }
    else {
      fLArTarget->SetGeoPar("det_rot_phi", 0.);
      fLArTarget->SetGeoPar("det_rot_theta", 0.);
      fLArTarget->SetGeoPar("det_rot_psi", 0.);
    }

    // --- Dimensions ---
    if (jlar_target.HasMember("dimensions")) {
      const auto& jdims = jlar_target["dimensions"];
      assert(jdims.IsArray());

      if (fLArTargetShape == geo::kBox) {
        debug::require_json_object_in_array(jdims, "name", rapidjson::kStringType, "size_x");
        debug::require_json_object_in_array(jdims, "name", rapidjson::kStringType, "size_y");
        debug::require_json_object_in_array(jdims, "name", rapidjson::kStringType, "size_z");

        G4ThreeVector dim(0., 0., 0.);
        for (const auto& entry : jdims.GetArray()) {
          assert(entry.IsObject() && entry.HasMember("name"));
          const G4String name = entry["name"].GetString();
          if      (name == "size_x") dim.setX(unit::ParseJsonVal(entry));
          else if (name == "size_y") dim.setY(unit::ParseJsonVal(entry));
          else if (name == "size_z") dim.setZ(unit::ParseJsonVal(entry));
          else {
            fprintf(stderr, "InitTargetGeometry: unrecognised box dimension '%s'\n",
                    name.c_str());
            exit(EXIT_FAILURE);
          }
        }
        fLArTarget->SetGeoPar("det_size_x", dim.x());
        fLArTarget->SetGeoPar("det_size_y", dim.y());
        fLArTarget->SetGeoPar("det_size_z", dim.z());

        if (fLArTarget->GetGeoPar("det_rot_phi") != 0 ||
            fLArTarget->GetGeoPar("det_rot_theta") != 0 ||
            fLArTarget->GetGeoPar("det_rot_psi") != 0) {
          G4cerr << "Warning: rotation angles specified for box-shaped LAr target:";
          G4cerr << " they will be ignored since they do not affect the geometry of the target" << G4endl;
        }
        fLArTarget->SetGeoPar("det_rot_phi", 0.);
        fLArTarget->SetGeoPar("det_rot_theta", 0.);
        fLArTarget->SetGeoPar("det_rot_psi", 0.);
      }
      else if (fLArTargetShape == geo::kTub) { // kTub — only radius + axial length
        debug::require_json_object_in_array(jdims, "name", rapidjson::kStringType, "radius"); 
        debug::require_json_object_in_array(jdims, "name", rapidjson::kStringType, "length");

        for (const auto& entry : jdims.GetArray()) {
          assert(entry.IsObject() && entry.HasMember("name"));
          const G4String name = entry["name"].GetString();
          if (name == "radius") 
            fLArTarget->SetGeoPar("det_radius",  unit::ParseJsonVal(entry));
          else if (name == "length") 
            fLArTarget->SetGeoPar("det_length",  unit::ParseJsonVal(entry));
        }

        // compute dimension along y accouting for the rotation of the target (if any)
        const double rot_phi   = fLArTarget->GetGeoPar("det_rot_phi");
        const double rot_theta = fLArTarget->GetGeoPar("det_rot_theta");
        const double rot_psi   = fLArTarget->GetGeoPar("det_rot_psi");
        
        G4ThreeVector cyl_size(2*fLArTarget->GetGeoPar("det_radius"), 
            2*fLArTarget->GetGeoPar("det_radius"), 
            fLArTarget->GetGeoPar("det_length"));
        G4RotationMatrix rot(rot_phi, rot_theta, rot_psi);
        cyl_size = rot * cyl_size;
        fLArTarget->SetGeoPar("det_size_x", std::abs(cyl_size.x()) + 2*eps);
        fLArTarget->SetGeoPar("det_size_y", std::abs(cyl_size.y()) + 2*eps);
        fLArTarget->SetGeoPar("det_size_z", std::abs(cyl_size.z()) + 2*eps);
      }
      else {
        G4Exception("SLArDetectorConstruction::InitTarget()",
            "InvalidTargetShape", FatalException,
            "Invalid LAr target shape specified in JSON configuration! Valid options are: 'box' and 'cylinder' (or 'tub')");
      }
    }
    else { // no dimensions specified: fall back to auto-inference from TPCs
      ComputeTPCEnclosure(eps);
    }


  }
  else {
    // --- Auto-inference from previously defined TPCs ---
    // A single cylindrical TPC maps naturally to a cylindrical target.
    // Multiple TPCs, or any box TPC, fall back to a bounding box.
    const bool singleCylTPC = (fTPC.size() == 1 &&
        fTPC.begin()->second->GetShape() == geo::kTub);

    if (singleCylTPC) {
      fLArTargetShape = geo::kTub;
      const auto& tpc = fTPC.begin()->second;
      fLArTarget->SetGeoPar("det_pos_x",   tpc->GetGeoPar("tpc_pos_x"));
      fLArTarget->SetGeoPar("det_pos_y",   tpc->GetGeoPar("tpc_pos_y"));
      fLArTarget->SetGeoPar("det_pos_z",   tpc->GetGeoPar("tpc_pos_z"));
      fLArTarget->SetGeoPar("det_radius",  tpc->GetGeoPar("tpc_radius") + eps);
      fLArTarget->SetGeoPar("det_length",  tpc->GetGeoPar("tpc_length") + 2*eps);
      fLArTarget->SetGeoPar("det_rot_phi",   tpc->GetGeoPar("tpc_rot_phi"));
      fLArTarget->SetGeoPar("det_rot_theta", tpc->GetGeoPar("tpc_rot_theta"));
      fLArTarget->SetGeoPar("det_rot_psi",   tpc->GetGeoPar("tpc_rot_psi"));

      fLArTarget->GetMaterialsInfo().RegisterMaterial("base_material", 
          tpc->GetMaterialsInfo().GetMaterial("base_material"));
    }
    else {
      const auto& tpc = fTPC.begin()->second;
      fLArTarget->GetMaterialsInfo().RegisterMaterial("base_material", 
          tpc->GetMaterialsInfo().GetMaterial("base_material"));
      ComputeTPCEnclosure(eps);
    }
  }

  // --- Summary printout ---
  printf("LAr material ID: %s\n", 
      fLArTarget->GetMaterialsInfo().GetMaterial("base_material").data());
  if (fLArTargetShape == geo::kBox) {
    printf("LAr target [box]:      pos (%.1f, %.1f, %.1f) mm  "
        "size %.1f x %.1f x %.1f mm\n",
        fLArTarget->GetGeoPar("det_pos_x"),
        fLArTarget->GetGeoPar("det_pos_y"),
        fLArTarget->GetGeoPar("det_pos_z"),
        fLArTarget->GetGeoPar("det_size_x"),
        fLArTarget->GetGeoPar("det_size_y"),
        fLArTarget->GetGeoPar("det_size_z"));
  } 
  else if (fLArTargetShape == geo::kTub) {
    printf("LAr target [cylinder]: pos (%.1f, %.1f, %.1f) mm  "
        "R = %.1f mm  Z = %.1f mm\n",
        fLArTarget->GetGeoPar("det_pos_x"),
        fLArTarget->GetGeoPar("det_pos_y"),
        fLArTarget->GetGeoPar("det_pos_z"),
        fLArTarget->GetGeoPar("det_radius"),
        fLArTarget->GetGeoPar("det_length"));
  }
  return;
}

rapidjson::Document SLArDetectorConstruction::ExportLArTargetConfig() const {
  rapidjson::Document dt;
  dt.SetObject();
  auto& alloc = dt.GetAllocator();
  dt.AddMember("shape", 
      rapidjson::Value().SetString(geo::get_geo_shape_str(fLArTargetShape).data(), alloc), alloc);
  rapidjson::Value pos(rapidjson::kObjectType);
  rapidjson::Value pos_xyz(rapidjson::kArrayType);
  pos_xyz.PushBack(fLArTarget->GetGeoPar("det_pos_x"), alloc);
  pos_xyz.PushBack(fLArTarget->GetGeoPar("det_pos_y"), alloc);
  pos_xyz.PushBack(fLArTarget->GetGeoPar("det_pos_z"), alloc);
  pos.AddMember("xyz", pos_xyz, alloc);
  dt.AddMember("position", pos, alloc);

  rapidjson::Value rot(rapidjson::kObjectType);
  rapidjson::Value rot_val(rapidjson::kArrayType);
  rot_val.PushBack(fLArTarget->GetGeoPar("det_rot_phi"), alloc);
  rot_val.PushBack(fLArTarget->GetGeoPar("det_rot_theta"), alloc);
  rot_val.PushBack(fLArTarget->GetGeoPar("det_rot_psi"), alloc);
  rot.AddMember("val", rot_val, alloc);
  dt.AddMember("rot", rot, alloc);
  
  rapidjson::Value dims(rapidjson::kArrayType);
  if (fLArTargetShape == geo::kBox) {
    rapidjson::Value dim_x(rapidjson::kObjectType);
    dim_x.AddMember("name", "size_x", alloc);
    dim_x.AddMember("value", fLArTarget->GetGeoPar("det_size_x"), alloc);
    dims.PushBack(dim_x, alloc);
    rapidjson::Value dim_y(rapidjson::kObjectType);
    dim_y.AddMember("name", "size_y", alloc);
    dim_y.AddMember("value", fLArTarget->GetGeoPar("det_size_y"), alloc);
    dims.PushBack(dim_y, alloc);
    rapidjson::Value dim_z(rapidjson::kObjectType);
    dim_z.AddMember("name", "size_z", alloc);
    dim_z.AddMember("value", fLArTarget->GetGeoPar("det_size_z"), alloc);
    dims.PushBack(dim_z, alloc);
  }
  else if (fLArTargetShape == geo::kTub) {
    rapidjson::Value dim_r(rapidjson::kObjectType);
    dim_r.AddMember("name", "radius", alloc);
    dim_r.AddMember("value", fLArTarget->GetGeoPar("det_radius"), alloc);
    dims.PushBack(dim_r, alloc);
    rapidjson::Value dim_z(rapidjson::kObjectType);
    dim_z.AddMember("name", "length", alloc);
    dim_z.AddMember("value", fLArTarget->GetGeoPar("det_length"), alloc);
    dims.PushBack(dim_z, alloc);
  }
  dt.AddMember("dimensions", dims, alloc);

  return dt;
}

void SLArDetectorConstruction::ComputeTPCEnclosure(const G4double eps) {
  fLArTargetShape = geo::kBox;
  G4ThreeVector target_min(0., 0., 0.);
  G4ThreeVector target_max(0., 0., 0.);

  for (const auto& tpc_ : fTPC) {
    const auto& tpc = tpc_.second;
    const G4ThreeVector center(tpc->GetGeoPar("tpc_pos_x"),
        tpc->GetGeoPar("tpc_pos_y"),
        tpc->GetGeoPar("tpc_pos_z"));
    // For cylindrical TPCs use their bounding box (2R × 2R × Z)
    G4ThreeVector dim;
    if (tpc->GetShape() == geo::kTub) {
      const G4double R = tpc->GetGeoPar("tpc_radius");
      dim.set(2*R, 2*R, tpc->GetGeoPar("tpc_length"));
    } else {
      dim.set(tpc->GetGeoPar("tpc_x"),
          tpc->GetGeoPar("tpc_y"),
          tpc->GetGeoPar("tpc_z"));
    }

    const G4ThreeVector local_min = center - 0.5*dim;
    const G4ThreeVector local_max = center + 0.5*dim;
    for (int i = 0; i < 3; i++) {
      if (local_min[i] < target_min[i]) target_min[i] = local_min[i];
      if (local_max[i] > target_max[i]) target_max[i] = local_max[i];
    }
  }

  const G4ThreeVector center = 0.5*(target_min + target_max);
  fLArTarget->SetGeoPar("det_pos_x", center.x());
  fLArTarget->SetGeoPar("det_pos_y", center.y());
  fLArTarget->SetGeoPar("det_pos_z", center.z());
  fLArTarget->SetGeoPar("det_size_x", target_max.x() - target_min.x() + 2*eps);
  fLArTarget->SetGeoPar("det_size_y", target_max.y() - target_min.y() + 2*eps);
  fLArTarget->SetGeoPar("det_size_z", target_max.z() - target_min.z() + 2*eps);
  fLArTarget->SetGeoPar("det_rot_phi", 0.);
  fLArTarget->SetGeoPar("det_rot_theta", 0.);
  fLArTarget->SetGeoPar("det_rot_psi", 0.);

}

void SLArDetectorConstruction::BuildTarget() {
  SLArMaterial* matTarget = new SLArMaterial("LAr");
  matTarget->BuildMaterialFromDB(fMaterialDBFile);

  if (fLArTargetShape == geo::kBox) {
    fLArTarget->SetSolidVolume(new G4Box("target_lar_solid",
        0.5*fLArTarget->GetGeoPar("det_size_x"),
        0.5*fLArTarget->GetGeoPar("det_size_y"),
        0.5*fLArTarget->GetGeoPar("det_size_z")));
  }
  else { // kCylinder
    fLArTarget->SetSolidVolume(new G4Tubs("target_lar_solid",
        0.,
        fLArTarget->GetGeoPar("det_radius"),
        0.5*fLArTarget->GetGeoPar("det_length"),
        0., CLHEP::twopi));
  }

  fLArTarget->SetLogicVolume(new G4LogicalVolume(
      fLArTarget->GetModSV(),
      matTarget->GetMaterial(),
      "target_lar_lv"));
  fLArTarget->GetModLV()->SetVisAttributes(G4VisAttributes(false));

  return;
}

//void SLArDetectorConstruction::ConstructTarget(const rapidjson::Value& d) {
  //G4ThreeVector target_min   (0, 0, 0); 
  //G4ThreeVector target_max   (0, 0, 0); 

  //G4double eps = 1*CLHEP::mm;
  //G4ThreeVector lar_target_dim(0., 0., 0.);
  //G4ThreeVector lar_target_pos(0., 0., 0.); 

  //if (d.HasMember("LArTarget")) {
    //debug::require_json_type(d["LArTarget"], rapidjson::kObjectType);
    //const rapidjson::Value& jlar_target = d["LArTarget"].GetObject();

    //if (jlar_target.HasMember("position")) {
      //const auto& jlar_target_pos = jlar_target["position"];
      //debug::require_json_type(jlar_target_pos, rapidjson::kObjectType);
      //debug::require_json_member(jlar_target_pos, "xyz");
      //const auto& jlar_target_pos_xyz = jlar_target_pos["xyz"].GetArray();
      //G4double unit_val = unit::GetJSONunit(jlar_target_pos);
      //assert(jlar_target_pos_xyz.Size() == 3);
      //lar_target_pos.setX( jlar_target_pos_xyz[0].GetDouble() * unit_val );
      //lar_target_pos.setY( jlar_target_pos_xyz[1].GetDouble() * unit_val );
      //lar_target_pos.setZ( jlar_target_pos_xyz[2].GetDouble() * unit_val );
    //}

    //if ( jlar_target.HasMember("dimensions") ) {
      //const auto& jlar_target_dim = jlar_target["dimensions"];
      //assert(jlar_target_dim.IsArray());
      //assert(jlar_target_dim.Size() == 3);
      //for (const auto &dim : jlar_target_dim.GetArray()) {
        //assert(dim.IsObject());
        //assert(dim.HasMember("name")); 
        //TString dim_name = dim["name"].GetString();
        //int idx = -1;
        //if (dim_name == "size_x") {
          //idx = 0; 
        //} else if (dim_name == "size_y") {
          //idx = 1; 
        //} else if (dim_name == "size_z") {
          //idx = 2; 
        //} else {
          //fprintf(stderr, "LAr target dimension %s not recognized\n", dim_name.Data());
          //exit( EXIT_FAILURE ); 
        //}

        //lar_target_dim[idx] = unit::ParseJsonVal(dim);
      //}

      //target_min = lar_target_pos - 0.5*lar_target_dim;
      //target_max = lar_target_pos + 0.5*lar_target_dim;
    //}
  //}
  
  //if (lar_target_dim.mag2() == 0.0) {
    //for (const auto &tpc_ : fTPC) {
      //auto& tpc = tpc_.second; 
      //G4ThreeVector local_center; 
      //G4ThreeVector local_dim;  
      //local_center.setX(tpc->GetGeoPar("tpc_pos_x")); 
      //local_center.setY(tpc->GetGeoPar("tpc_pos_y")); 
      //local_center.setZ(tpc->GetGeoPar("tpc_pos_z"));
      //local_dim   .setX(tpc->GetGeoPar("tpc_x")); 
      //local_dim   .setY(tpc->GetGeoPar("tpc_y")); 
      //local_dim   .setZ(tpc->GetGeoPar("tpc_z"));

      //G4ThreeVector local_min = local_center - 0.5*local_dim; 
      //G4ThreeVector local_max = local_center + 0.5*local_dim; 

      //G4cout << local_center << G4endl; 
      //G4cout << local_min << G4endl; 
      //G4cout << local_max << G4endl; 

      //for (int idim = 0; idim <3; idim++) {
        //if (local_min[idim] < target_min[idim]) target_min[idim] = local_min[idim]; 
        //if (local_max[idim] > target_max[idim]) target_max[idim] = local_max[idim]; 
      //}
    //}
  //}

  //G4ThreeVector target_center = 0.5*(target_min + target_max) + lar_target_pos; 
  //G4double target_dim[3] = {0.}; 
  //for (int idim = 0; idim < 3; idim++) {
    //target_dim[idim] = target_max[idim] - target_min[idim] + 2*eps; 
  //}

  //fDetector = new SLArBaseDetModule(); 
  //fDetector->SetGeoPar("det_pos_x", target_center.x()); 
  //fDetector->SetGeoPar("det_pos_y", target_center.y()); 
  //fDetector->SetGeoPar("det_pos_z", target_center.z()); 

  //fDetector->SetGeoPar("det_size_x", target_dim[0]); 
  //fDetector->SetGeoPar("det_size_y", target_dim[1]); 
  //fDetector->SetGeoPar("det_size_z", target_dim[2]); 

  //printf("LAr target: pos (%g, %g, %g) mm - size %g x %g x %g\n", 
      //target_center.x(), target_center.y(), target_center.z(), 
      //target_dim[0], target_dim[1], target_dim[2]); 

  //fDetector->SetSolidVolume( new G4Box("target_lar_solid", 
        //0.5*target_dim[0], 0.5*target_dim[1], 0.5*target_dim[2]) ); 
  //SLArMaterial* matTarget = new SLArMaterial("LAr"); 
  //matTarget->BuildMaterialFromDB(fMaterialDBFile); 
  //fDetector->SetLogicVolume( new G4LogicalVolume(fDetector->GetModSV(), 
        //matTarget->GetMaterial(), "target_lar_lv") ); 
  //fDetector->GetModLV()->SetVisAttributes( G4VisAttributes(false) ); 

//}

void SLArDetectorConstruction::ConstructCryostat() {
  fCryostat->BuildMaterials(fMaterialDBFile); 
  fCryostat->BuildCryostat(); 

  if (fCryostat->HasAirFlow()) {
    G4double target_size_y = fLArTarget->GetGeoPar("det_size_y");
    G4double cryostat_tk = fCryostat->GetGeoPar("cryostat_tk");
    G4double waffle_tk = (fCryostat->HasSupportStructure()) ? 
      fCryostat->GetGeoPar("waffle_total_width") : 0.0;
    G4double airflow_tk = fCryostat->GetAirflowUnit()->GetGeoPar("thickness");

    G4ThreeVector airflow_pos = 
      fLArTarget->GetModPV()->GetTranslation() 
      - G4ThreeVector(0, 0.5*target_size_y + cryostat_tk + waffle_tk + 0.5*airflow_tk, 0);

    fCryostat->GetAirflowUnit()->BuildAndPlacePV("airflow_pv", 0, 
        airflow_pos, fWorldLog, 0) ;
  }

  fCryostat->BuildAndPlacePV("cryostat_pv", fLArTarget->GetModPV()->GetRotation(), 
      fLArTarget->GetModPV()->GetTranslation(), 
      fWorldLog, 0) ; 

  fCryostat->SetVisAttributes(); 
}

void SLArDetectorConstruction::ConstructCathode() {
  for (auto &cathode : fCathode) {
    cathode.second->BuildMaterial(fMaterialDBFile); 
    cathode.second->BuildCathode(); 
    auto geoinfo = cathode.second->GetGeoInfo(); 
    cathode.second->BuildAndPlacePV(
        "cathode_pv_"+std::to_string(cathode.first),
        cathode.second->GetRotation(),
        G4ThreeVector(
          geoinfo->GetGeoPar("pos_x"), 
          geoinfo->GetGeoPar("pos_y"), 
          geoinfo->GetGeoPar("pos_z")), 
        fLArTarget->GetModLV(), 0, cathode.first); 
  }
}

/**
 * @details Construct the world volume, build and place the 
 * SLArDetectorConstruction::fTPC object. 
 * After this first step, the method calls BuildAndPlaceSuperCells() and
 * BuildAndPlaceAnode() to place the SuperCell and the Readout Tile
 * detector system. 
 *
 * @return 
 */
G4VPhysicalVolume* SLArDetectorConstruction::Construct()
{
#ifdef SLAR_DEBUG
  printf("SLArDetectorConstruction::Construct\ngeometry: %s\nmaterials: %s\n", 
      fGeometryCfgFile.c_str(), fMaterialDBFile.c_str());
#endif
  Init();

  // ------------- Volumes --------------
  // 1. Build and place WORLD volume
  G4Box* expHall_box = new G4Box("World", 
      0.5*fWorldGeoPars.GetGeoPar("size_x"), 
      0.5*fWorldGeoPars.GetGeoPar("size_y"), 
      0.5*fWorldGeoPars.GetGeoPar("size_z"));  

  SLArMaterial* matWorld = new SLArMaterial("Air"); 
  matWorld->BuildMaterialFromDB(fMaterialDBFile); 

  fWorldLog   
    = new G4LogicalVolume(expHall_box, matWorld->GetMaterial(), "World",0,0,0);

  fWorldPhys
    = new G4PVPlacement(0,G4ThreeVector(),fWorldLog,"World",0,false,0);

  // 2. Build and place the Experimental Hall
  ConstructExperimentalHall();

  // 3. Build and place the detector's shielding (just in case)
  ConstructShielding();

  // Compute the position of the TPCs including cryostat dimensions
  const G4double target_size_y = fLArTarget->GetGeoPar("det_size_y"); 
  G4double cryostat_tk = fCryostat->GetGeoPar("cryostat_tk");
  G4double shielding_tk = 0.0; 
  for (const auto &shield : fShielding) {
    if (shield->GetFace() == geo::EBoxFace::kYminus) {
      shielding_tk = shield->GetGeoPar("shielding_thickness");
    }
  }
  G4double airflow_tk = (fCryostat->HasAirFlow()) ? 
    fCryostat->GetGeoPar("floor_airflow_thickness") : 0.0;

  if (fCryostat->HasSupportStructure()) cryostat_tk += fCryostat->GetGeoPar("waffle_total_width");

  // 4. Build and place the LAr target
  G4cout << "\nSLArDetectorConstruction: Building the Detector Volume" << G4endl;
  BuildTarget();
  G4ThreeVector target_center( 
      fLArTarget->GetGeoPar("det_pos_x"), 
      fLArTarget->GetGeoPar("det_pos_y"), 
      fLArTarget->GetGeoPar("det_pos_z") );

  G4ThreeVector hall_center = fExpHall->GetBoxCenter();
  G4ThreeVector hall_halfsize = fExpHall->GetBoxHalfSize();

  G4double detector_floor_spacing = 0*CLHEP::cm;
  G4ThreeVector target_y_shift = G4ThreeVector(0, airflow_tk + cryostat_tk + shielding_tk 
      + 0.5*target_size_y - hall_halfsize.y() + detector_floor_spacing, 0);
  G4ThreeVector target_pos = hall_center + target_center + target_y_shift; 
  G4cout << "target_center: " << target_center << G4endl;
  G4cout << "target_halfsize: " << 0.5*target_size_y << G4endl;
  G4cout << "hall_center: " << hall_center << G4endl;
  G4cout << "cryostat thickness: " << cryostat_tk << G4endl; 
  G4cout << "shielding thickness: " << shielding_tk << G4endl;
  G4cout << "airflow thickness: " << airflow_tk << G4endl;
  G4cout << "target_y: " << target_pos << G4endl;

#ifdef SLAR_DEBUG
  fLArTarget->GetGeoInfo()->DumpParMap();
#endif

  G4RotationMatrix* rot = new G4RotationMatrix(
      fLArTarget->GetGeoPar("det_rot_phi"), 
      fLArTarget->GetGeoPar("det_rot_theta"), 
      fLArTarget->GetGeoPar("det_rot_psi"));

  fLArTarget->SetModPV( new G4PVPlacement(
        rot, 
        target_pos,
        fLArTarget->GetModLV(), "target_lar_pv", fWorldLog, 0, 9) ); 

  // 5. Build and place the Cryostat
  G4cout << "\nSLArDetectorConstruction: Building the Cryostat" << G4endl;
  fCryostat->SetWorldMaterial(matWorld); 
  ConstructCryostat(); 

  G4cout << "\nSLArDetectorConstruction: Building the Cathode" << G4endl;
  ConstructCathode(); 

  G4cout << "\nSLArDetectorConstruction: Building the TPCs" << G4endl;
  for (auto &tpc : fTPC) {
    tpc.second->BuildMaterial(fMaterialDBFile); 
    tpc.second->BuildTPC();
    tpc.second->BuildAndPlacePV("TPC"+std::to_string(tpc.first), 0,
        tpc.second->GetTPCcenter(), 
        fLArTarget->GetModLV(), false, tpc.first);
    tpc.second->SetVisAttributes(); 
  }

  // 6. Build and place the "conventional" Photon Detection System 
  if (fOpDetArray.empty() == false) BuildAndPlaceOpDets();
  else if (fSuperCell) BuildAndPlaceOpDets();

  // 7. Build and place the "pixel-based" readout system 
  BuildAndPlaceAnode(); 

  //- - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - 
  //Visualization attributes
  if (fOpDetCatalog.empty() == false) {
    for (auto& [id, opdet] : fOpDetCatalog) {
      if (opdet->GetOpDetType() == SLArOpticalDetector::EOpDetType::kSiPM) {
        if (opdet->GetModLV()) opdet->SetVisAttributes(1);
      }
      else if (opdet->GetOpDetType() == SLArOpticalDetector::EOpDetType::kSuperCell) {
        if (opdet->GetModLV()) opdet->SetVisAttributes(2);
      }
    }
  }
  else if (fSuperCell) fSuperCell->SetVisAttributes(2);

  G4VisAttributes* visAttributes = new G4VisAttributes();
  visAttributes->SetColor(0.25,0.54,0.79, 0.0);
  fWorldLog->SetVisAttributes(visAttributes);

  SLArAnalysisManager::Instance()->CreateEventStructure();

  //always return the physical World
  return fWorldPhys;
}

bool SLArDetectorConstruction::CheckOverlaps(bool fatal) const {
  G4cout << "=== Checking for geometry overlaps ===" << G4endl;

  G4bool overlapFound = false;

  for (auto pv : *G4PhysicalVolumeStore::GetInstance()) {
    if (pv->CheckOverlaps(1000, 0.0, true)) {
      overlapFound = true;
      G4String msg = "Overlap detected in volume " + pv->GetName();
      G4Exception("MyDetectorConstruction::CheckOverlaps()",
          "GeomOverlap001",
          fatal ? FatalException : JustWarning,
          msg);
    }
  }

  if (!overlapFound)
    G4cout << "No overlaps detected" << G4endl;

  return overlapFound;
}

/**
 * @details Create Sensitive Detector objects for the readout systems 
 * (SLArDetectorConstruction::fReadoutTile, SLArDetectorConstruction::fSuperCell), 
 * for the LAr TPC active volume. The method then calls 
 * SLArDetectorConstruction::ConstructCryostatScorer() to set a fraction of the
 * cryostat wall as Sensitive Detectors to implement some simple scorer used for 
 * background shielding studies.
 */
void SLArDetectorConstruction::ConstructSDandField()
{
  // sensitive detectors 
  G4SDManager* SDman = G4SDManager::GetSDMpointer();
  G4String SDname;

#ifndef SLAR_EXTERNAL
  auto anaMngr = SLArAnalysisManager::Instance(); 
  if (anaMngr->GetPhysicsBiasingMap().size() > 0) {
    for (const auto &biasing : anaMngr->GetPhysicsBiasingMap() ) {
      auto xsecBias = new SLArCrossSectionBiasing(biasing.first, "biasing_"+biasing.first); 
      xsecBias->SetBiasingFactor( biasing.second ); 
      for (const auto &tpc : fTPC) {
        xsecBias->AttachTo( tpc.second->GetModLV() ); 
      }
    }
  }

  //Set ReadoutTile SD
  for (auto& rt : fReadoutTileCatalog) {
    if (rt.second) {
      G4VSensitiveDetector* sipmSD
        = new SLArReadoutTileSiPMSD(SDname="/tile/sipm");
      SDman->AddNewDetector(sipmSD);
      SetSensitiveDetector(
          rt.second->GetSiPM()->GetActiveVolume()->GetModLV(), sipmSD );
    }
  }

  //Set SuperCell SD
  if (fOpDetCatalog.empty() == false) {
    for (auto& opdet : fOpDetCatalog) {
      if (opdet.second->GetOpDetType() == SLArOpticalDetector::EOpDetType::kSuperCell) {
        if (opdet.second->GetModLV() == nullptr) continue;
        auto superCellSD
          = new SLArSuperCellSD(SDname="/pds/opdet_"+opdet.first, opdet.first+"_opdet_coll"); 
        SDman->AddNewDetector(superCellSD); 
        SLArDetSuperCell* superCell = dynamic_cast<SLArDetSuperCell*>(opdet.second);
        SetSensitiveDetector(
            superCell->GetCoating()->GetModLV(), superCellSD );
      }
      else if (opdet.second->GetOpDetType() == SLArOpticalDetector::EOpDetType::kSiPM) {
        G4VSensitiveDetector* sipm_pdsSD
          = new SLArSuperCellSD(SDname="/pds/sipm", "pds_sipm_coll");
        SDman->AddNewDetector(sipm_pdsSD);
      }
    }
  }

  // Set LAr-volume SD
  G4int iTPC = 0; 
  for (const auto tpc : fTPC) {
    auto tpcSD = 
      new SLArLArSD("/TPC/LArTPC"+std::to_string(tpc.first), tpc.first);
    SDman->AddNewDetector(tpcSD);
    SetSensitiveDetector(tpc.second->GetModLV(), tpcSD);
    iTPC++; 
  }

#endif

}

void SLArDetectorConstruction::AddExternalScorer(const G4String phys_volume_name, const G4String alias)
{
  // sensitive detectors 
  G4SDManager* SDman = G4SDManager::GetSDMpointer();
  G4String SDname;
#ifdef SLAR_EXTERNAL
  auto external_scorer_pv = G4PhysicalVolumeStore::GetInstance()->GetVolume(phys_volume_name); 
  if (external_scorer_pv) {
    G4String ext_scorer_name = "/Ext/scorer/" + alias;
    printf("SLArDetectorConstruction::AddExternalScorer(): "); 
    printf("Making %s a scorer volume (%s)\n", phys_volume_name.data(), ext_scorer_name.data()); 

    const G4double surface = 
      geo::get_bounding_volume_surface(external_scorer_pv->GetLogicalVolume()->GetSolid());
    printf("external scorer surface: %g cm^2\n", surface/(CLHEP::cm2));

    auto ext_scorer_sd = 
      new SLArExtScorerSD(ext_scorer_name); 
    SDman->AddNewDetector(ext_scorer_sd); 
    SetSensitiveDetector(external_scorer_pv->GetLogicalVolume(), ext_scorer_sd); 
    auto runAction = (SLArRunAction*)G4RunManager::GetRunManager()->GetUserRunAction();
    runAction->RegisterExtScorerLV( external_scorer_pv->GetLogicalVolume() ); 
    fExtScorerPV.push_back( external_scorer_pv ); 
  }
  else {
    printf("SLArDetectorConstruction::AddExternalScorer(): ERROR "); 
    printf("Unable to fond physical volume %s in physical volume store\n", phys_volume_name.data()); 
    throw std::invalid_argument("AddExternalScorer ERROR: cannot find %s in Physical Volume Store"); 
  }
#else
  G4cout << "SLArDetectorConstruction::AddExternalScorer WARNING: " << G4endl;
  G4cout << "This method is active only when solar_sim is compiled with SLAR_EXTERNAL option, and this is not the case." << G4endl;
  G4Exception("SLArDetectorConstruction::AddExternalScorer()",
      "ExternalScorerNotEnabled",
      FatalException,
      "This method is active only when solar_sim is compiled with SLAR_EXTERNAL option, and this is not the case.");
#endif

  return;
}


SLArDetTPC* SLArDetectorConstruction::GetDetTPC(int copyid) 
{
  int count = fTPC.count(copyid); 
  if (!count) {
    printf("SLArDetectorConstruction::GetDetTPC(%i) ERROR:", copyid); 
    printf("Unable to find TPC with copy id %i\n", copyid); 
    return nullptr;
  }

  return fTPC.find(copyid)->second;
}

//SLArDetPMT* SLArDetectorConstruction::GetDetPMT(const char* mod) 
//{
//SLArDetPMT* pmt = nullptr;
//pmt = fPMTs.find(mod)->second;
//return pmt;
//}

//std::map<G4String,SLArDetPMT*>& SLArDetectorConstruction::GetDetPMTs()
//{
//return fPMTs;
//}


G4LogicalVolume* SLArDetectorConstruction::GetLogicWorld()
{
  return fWorldLog;
}

G4String SLArDetectorConstruction::GetFirstChar(G4String line)
{
  int length = line.length();
  G4String ch = "";
  int i = 0;
  while (isspace(line[i])) i++;

  if (i==length) return "#";
  else           return &line[i];
}


/**
 * @details Build the SLArDetectorConstruction::fSuperCell object and 
 * the photon detector's logical skin surface. 
 * Then place the individual SuperCell according to the configuration 
 * stored in the analysis manager. 
 */
void SLArDetectorConstruction::BuildAndPlaceOpDets()
{
  for (auto& opdet : fOpDetCatalog) {
    printf("SLArDetectorConstruction::BuildAndPlaceOpDets: Building OpDet %s\n", opdet.first.data());
    debug::ScopedErrorContext opdet_context("Optical Detector " + opdet.first + " / build");
    opdet.second->BuildMaterials(fMaterialDBFile);
    if (opdet.second->GetOpDetType() == SLArOpticalDetector::EOpDetType::kSuperCell)
    {
      SLArDetSuperCell* supercell = dynamic_cast<SLArDetSuperCell*>(opdet.second);
      supercell->BuildOpticalDetector();
      supercell->BuildLogicalSkinSurface(); 
    }
    else if (opdet.second->GetOpDetType() == SLArOpticalDetector::EOpDetType::kSiPM)
    {
      SLArDetSiPM* sipm = dynamic_cast<SLArDetSiPM*>(opdet.second);
      sipm->BuildOpticalDetector();
      sipm->BuildLogicalSkinSurface();
    }
  }

  if (fSuperCell) {
    debug::ScopedErrorContext opdet_context("Optical Detector (SuperCell) / build"); 
    fSuperCell->BuildMaterials(fMaterialDBFile);
    fSuperCell->BuildOpticalDetector();
    fSuperCell->BuildLogicalSkinSurface();
  }

  if (fSiPM) {
    debug::ScopedErrorContext opdet_context("Optical Detector (SiPM) / build"); 
    fSiPM->BuildMaterials(fMaterialDBFile);
    fSiPM->BuildOpticalDetector();
    fSiPM->BuildLogicalSkinSurface();
  }

  // Get PMTSystem Configuration
  SLArAnalysisManager* SLArAnaMgr = SLArAnalysisManager::Instance();
  SLArCfgSystemSuperCell&  pdsCfg = SLArAnaMgr->GetPDSCfg();

  printf("-- Building OpDet arrays\n");
  for (auto &array_ : fOpDetArray) {
    debug::ScopedErrorContext opdet_array_context("OpDetArray[" + std::to_string(array_.first) +"]");
    auto opdetarray = array_.second; 
    auto opdetarray_id = array_.first; 
    opdetarray->BuildMaterial(fMaterialDBFile); 
    printf("---- Building OpDet array volume\n");

    opdetarray->BuildOpDetArray( fOpDetCatalog );

    auto pos = opdetarray->GetPosition(); 
    auto rot = opdetarray->GetRotation();
    G4LogicalVolume* mother_lv = nullptr;
    G4ThreeVector glb_pos(0, 0, 0);

    if (opdetarray->GetTPCID() > 0) {
      auto tpc = fTPC.find(opdetarray->GetTPCID())->second; 
      glb_pos = tpc->GetTPCcenter() + pos; 
      mother_lv = tpc->GetModLV();
    }
    else { // place opdetarray directly in the LAr target volume
      mother_lv = fLArTarget->GetModLV();
      glb_pos = pos;
    }
    opdetarray->SetGlobalPos( glb_pos );

    printf("---- Placing OpDet Array %i in TPC %i\n", opdetarray_id, opdetarray->GetTPCID());
    opdetarray->BuildAndPlacePV("pds_"+std::to_string(opdetarray_id), 
        rot, pos, mother_lv, 0, opdetarray_id); 
    opdetarray->GetModLV()->SetVisAttributes( G4Colour(0, 0, 1) );

    auto array_cfg = opdetarray->BuildOpDetArrayCfg( fOpDetCatalog ); 
    array_cfg.SetX( pos.x() ); array_cfg.SetPhysX( glb_pos.x() );
    array_cfg.SetY( pos.y() ); array_cfg.SetPhysY( glb_pos.y() );
    array_cfg.SetZ( pos.z() ); array_cfg.SetPhysZ( glb_pos.z() );

    TH2Poly* h2 = array_cfg.BuildPolyBinHist(
        SLArCfgSuperCellArray::ESubModuleReferenceFrame::kWorld, true);

    delete h2;

    pdsCfg.RegisterElement( array_cfg ); 
  }


  SLArAnaMgr->LoadPDSCfg(pdsCfg); 
  G4cout << "SLArDetectorConstruction::BuildAndPlaceSuperCell DONE" << G4endl;
  return;
}

/**
 * @details Build the SLArDetectorConstruction::fReadoutTile object and 
 * construct the logical skin surface of the active photon detector volume.
 *
 */
void SLArDetectorConstruction::BuildAndPlaceAnode() {

  printf("SLArDetectorConstruction::BuildAndPlaceAnode()...\n");
  for (auto &rt : fReadoutTileCatalog) {
    printf("---- Building readout tile %s\n", rt.first.c_str()); 
    debug::ScopedErrorContext rt_context("ReadoutTile " + rt.first + " / build");
    rt.second->BuildMaterial(fMaterialDBFile); 
    rt.second->BuildReadoutTile(); 
    rt.second->GetSiPM()->BuildLogicalSkinSurface(); 
  }

  for (auto &mt : fReadoutMegaTile) {
    printf("-- Building readout tile assembly %s\n", mt.first.data());
    debug::ScopedErrorContext rt_context("MegaTile " + mt.first + " / build");
    if (mt.second->GetBaseTileModel().empty()) {
      printf("SLArDetectorConstruction::BuildAndPlaceAnode: "
          "No base tile model defined for megatile %s\n", mt.first.c_str());
      exit( EXIT_FAILURE ); 
    }

    if (fReadoutTileCatalog.find(mt.second->GetBaseTileModel()) == fReadoutTileCatalog.end()) {
      printf("SLArDetectorConstruction::BuildAndPlaceAnode: "
          "ERROR building megatile %s: ", 
          mt.second->GetBaseTileModel().c_str());
      printf("Base tile model %s not found in readout tiles\n",
          mt.second->GetBaseTileModel().c_str());
      exit( EXIT_FAILURE ); 
    }
    mt.second->BuildReadoutPlane(fReadoutTileCatalog.at(mt.second->GetBaseTileModel())); 
  }

  printf("-- Building anode assemblies\n");
  auto ana_mgr = SLArAnalysisManager::Instance();

  for (auto &anode_ : fAnodes) {
    auto anode = anode_.second; 
    auto anode_id = anode_.first; 
    debug::ScopedErrorContext anode_context("Anode[" + std::to_string(anode_id) + "] / build");
    anode->BuildMaterial(fMaterialDBFile); 
    printf("---- Building anode volume with %s tile assembly\n", 
        anode->GetTileAssemblyModel().c_str() );
    anode->BuildAnodeAssembly( 
        fReadoutMegaTile.find(anode->GetTileAssemblyModel())->second );
    auto pos = anode->GetPosition(); 
    auto rot = anode->GetRotation();

    auto tpc = fTPC.find(anode->GetTPCID())->second; 
    auto glb_pos = fLArTarget->GetModPV()->GetTranslation() + tpc->GetTPCcenter() + pos; 

    printf("---- Placing Anode %i in TPC %i\n", anode_id, tpc->GetID());
    anode->BuildAndPlacePV("anode"+std::to_string(anode_id), 
        rot, pos, tpc->GetModLV(), 0, anode_id); 

    auto target_rot = new G4RotationMatrix(); 
    target_rot->set( 
        fLArTarget->GetGeoPar("det_rot_phi"), 
        fLArTarget->GetGeoPar("det_rot_theta"), 
        fLArTarget->GetGeoPar("det_rot_psi") );
    auto anode_cfg = anode->BuildAnodeConfig(); 
    anode_cfg.SetX( pos.x() ); anode_cfg.SetPhysX( glb_pos.x() ); 
    anode_cfg.SetY( pos.y() ); anode_cfg.SetPhysY( glb_pos.y() ); 
    anode_cfg.SetZ( pos.z() ); anode_cfg.SetPhysZ( glb_pos.z() ); 
    ana_mgr->LoadAnodeCfg(anode_cfg); 
  }

  ConstructAnodeMap(); 
}

void SLArDetectorConstruction::SetAnodeVisAttributes(const int depth) {
  for (auto& rt_itr : fReadoutTileCatalog) {
    rt_itr.second->SetVisAttributes(depth); 
  }
  for (auto& mt : fReadoutMegaTile) {
    mt.second->SetVisAttributes(depth);
  }

  return;
}

void SLArDetectorConstruction::ConstructAnodeMap() {
  printf("SLArDetectorConstruction::ConstructAnodeMap()\n");
  auto ana_mgr = SLArAnalysisManager::Instance(); 

  for (const auto& anode_itr : fAnodes) {
    printf("Anode key %i: id: %i [%p]\n", 
        anode_itr.first, anode_itr.second->GetID(), anode_itr.second);
  }

  for (auto &anodeCfg_ : ana_mgr->GetAnodeCfg()) {
    auto& anodeCfg = anodeCfg_.second;
    const auto& anodeDet = fAnodes.find(anodeCfg.GetIdx())->second;
    const auto& mtDet = fReadoutMegaTile.at(anodeDet->GetTileAssemblyModel());
    const G4String& tile_model = mtDet->GetBaseTileModel();

    // access the first megatile to extract the map of the tiles 
    // (which is replicated for all the megatiles in the anode). 
    int megatile_nr = anodeCfg.GetMap().size(); 
    printf("%s has %i elements registered\n", anodeCfg.GetName(), megatile_nr); 
#ifdef SLAR_DEBUG
    anodeCfg.DumpMap(); 
#endif

    const size_t n_megatiles = anodeCfg.GetMap().size(); 
    if (n_megatiles == 0) {
      printf("SLArDetectorConstruction::ConstructAnodeMap WARNING: Anode %i has no megatiles registered.\n", 
          anodeCfg.GetIdx()); 
      return;
    }

    printf("getting front megatile\n"); 
    SLArCfgMegaTile& mtileCfg = anodeCfg.GetMap().front(); 

    printf("creating TH2Poly for a megatile...\n"); 
    auto hMapMegaTile = anodeCfg.BuildPolyBinHist(SLArCfgAnode::kWorld, true);
    printf("mapMegaTile\n");
    auto hMapTile     = mtileCfg.BuildPolyBinHist(
        SLArCfgAssembly<SLArCfgReadoutTile>::ESubModuleReferenceFrame::kRelative, 
        true); 
    printf("mapTile\n");
    G4RotationMatrix* mtile_rot = new G4RotationMatrix(
        mtileCfg.GetPhi(), 
        mtileCfg.GetTheta(), 
        mtileCfg.GetPsi());
    G4RotationMatrix* mtile_rot_inv = new G4RotationMatrix(*mtile_rot); 
    mtile_rot_inv->invert(); // FIXME: Why do I need to use the inverse rotation????? 

    auto hMapPixel = fReadoutTileCatalog.at(tile_model)->BuildTileChgPixelMap(
        G4ThreeVector(anodeCfg.GetAxis0().x(), anodeCfg.GetAxis0().y(), anodeCfg.GetAxis0().z()), 
        G4ThreeVector(anodeCfg.GetAxis1().x(), anodeCfg.GetAxis1().y(), anodeCfg.GetAxis1().z()), 
        nullptr, mtile_rot_inv);
    printf("mapPixel\n");

    anodeCfg.RegisterMap(0, hMapMegaTile); 
    anodeCfg.RegisterMap(1, hMapTile); 
    anodeCfg.RegisterMap(2, hMapPixel); 

    delete mtile_rot;
    delete mtile_rot_inv; 
  }

  printf("SLArDetectorConstruction::ConstructAnodeMap() DONE \n");
  return; 
}

G4VIStore* SLArDetectorConstruction::CreateImportanceStore() {

  printf("World volume ------------------------------------\n");
  G4IStore *istore = G4IStore::GetInstance();
  istore->SetWorldVolume(); 

  G4double imp =1;
  istore->AddImportanceGeometryCell(1, *fWorldPhys);
  printf("\nCavern ----------------------------------------\n");
  auto cavern_pv = fExpHall->GetModPV();
  printf("fCavern PV ptr: %p\n", static_cast<void*>(cavern_pv));
  istore->AddImportanceGeometryCell(
      1, *cavern_pv, cavern_pv->GetCopyNo()); 
  size_t n_cavern_layers = cavern_pv->GetLogicalVolume()->GetNoDaughters(); 
  for (int i = 0; i<n_cavern_layers; i++) {
    auto vol = cavern_pv->GetLogicalVolume()->GetDaughter(i);
    auto cell = G4GeometryCell(*vol, vol->GetCopyNo()); 
    if (istore->IsKnown(cell) == false) {
      printf("Adding %s to istore with importance %g (rep nr. %i, %p)\n", 
          cell.GetPhysicalVolume().GetName().data(), 
          imp, cell.GetReplicaNumber(), static_cast<void*>(vol) );
      istore->AddImportanceGeometryCell(imp, cell); 
    }
  }

  printf("\nShielding --------------------------------------\n");
  for (const auto &shield : fShielding) {
    auto shield_pv = shield->GetModPV(); 
    printf("fShielding PV ptr: %p\n", static_cast<void*>(shield_pv)); 
    istore->AddImportanceGeometryCell(
        imp, *shield_pv, shield_pv->GetCopyNo()); 
    G4LogicalVolume* shield_lv = shield_pv->GetLogicalVolume();
    for (const auto &layer : shield->GetShieldingLayers()) {
      printf("[%i]: %s - imp: %i\n", layer.first, 
          layer.second.fName.data(), layer.second.fImportance);
    }

    for (int i=0; i<shield_lv->GetNoDaughters(); i++) {
      auto vol = shield_lv->GetDaughter(i);
      auto cell = G4GeometryCell(*vol, vol->GetCopyNo());
      imp = shield->GetShieldingLayers()[vol->GetCopyNo()].fImportance;
      printf("Adding %s (copyNo %i) to istore with importance %g (rep nr. %i, %p)\n", 
          cell.GetPhysicalVolume().GetName().data(), vol->GetCopyNo(),
          imp, cell.GetReplicaNumber(), static_cast<void*>(vol) );
      if (istore->IsKnown(cell) == false) {
        istore->AddImportanceGeometryCell(imp, cell); 
      }
    }
  }

  printf("\nCryostat ----------------------------------------\n");
  if (fCryostat->HasAirFlow()) {
    auto airflow_pv = fCryostat->GetAirflowUnit()->GetModPV(); 
    printf("Adding air flow (%s, %p) with importance: %g\n", 
        airflow_pv->GetName().data(), static_cast<void*>(airflow_pv), imp); 
    istore->AddImportanceGeometryCell(
        imp, *airflow_pv, airflow_pv->GetCopyNo());
  }

  printf("Adding Top Cryostat PV  (%s, %p) with importance %g\n", 
      fCryostat->GetModPV()->GetName().data(), 
      static_cast<void*>(fCryostat->GetModPV()), imp);
  istore->AddImportanceGeometryCell(
      imp, *(fCryostat->GetModPV()), fCryostat->GetModPV()->GetCopyNo());

  printf("Adding Top Support structure PV with importance %g\n", imp);
  const auto support_structure_pv = fCryostat->GetSupportStructure()->GetModPV();
  istore->AddImportanceGeometryCell(
      imp, *support_structure_pv, support_structure_pv->GetCopyNo());

  for (const auto &face_ : fCryostat->GetCryostatSupportStructureFaces() ) {
    auto face = face_.second;
    G4GeometryCell cell(*face->GetModPV(), face->GetModPV()->GetCopyNo()); 
    if (istore->IsKnown(cell) == false) {
      printf("SUPPORT FACE: Adding %s (rp nr %i) to istore with importance %g\n",
          cell.GetPhysicalVolume().GetName().data(),
          cell.GetReplicaNumber(), imp);              
      istore->AddImportanceGeometryCell(imp, cell); 
    }

    const auto pv = face->GetModLV()->GetDaughter(0); 
    const auto lv = pv->GetLogicalVolume();

    auto vol_row = (G4PVParameterised*)lv->GetDaughter(0);
    printf("vol_row: %s[%s]\n", 
        vol_row->GetName().data(), 
        vol_row->GetLogicalVolume()->GetName().data()); ;

    auto repl = get_plane_replication_data(static_cast<G4PVParameterised*>(vol_row)); 
    for (int i=0; i<repl.fNreplica; i++) {

      cell = G4GeometryCell(*vol_row, i); 

      if (istore->IsKnown(cell) == false) {
        printf("Adding %s to istore with importance %g (rep nr. %i, %p)\n", 
            vol_row->GetName().data(), imp, vol_row->GetCopyNo(), 
            static_cast<void*>(vol_row) );

        istore->AddImportanceGeometryCell(imp, cell); 
      }
    }


    auto vol_unit = vol_row->GetLogicalVolume()->GetDaughter(0); 
    auto row_repl = get_plane_replication_data(static_cast<G4PVParameterised*>(vol_unit)); 
    for (int iunit = 0; iunit<row_repl.fNreplica; iunit++) {
      cell = G4GeometryCell(*vol_unit, iunit); 
      if ( istore->IsKnown( cell ) == false) {
        printf("Adding %s [%s] to istore with importance %g (rep nr. %i, %p)\n", 
            vol_unit->GetName().data(), 
            vol_unit->GetLogicalVolume()->GetName().data(), 
            imp, iunit, static_cast<void*>(vol_unit));
        istore->AddImportanceGeometryCell(imp, cell); 
      }

    } // waffle row 

    for (int i=1; i<face->GetModLV()->GetNoDaughters(); i++) {
      auto pv_patch = face->GetModLV()->GetDaughter(i); 
      auto lv_patch = pv_patch->GetLogicalVolume(); 

      G4GeometryCell cell(*pv_patch, pv_patch->GetCopyNo()); 
      if (istore->IsKnown(cell) == false) {
        printf("PATCH MODULE: Adding %s (rp nr %i) to istore with importance %g\n",
            cell.GetPhysicalVolume().GetName().data(), 
            cell.GetReplicaNumber(), imp);              
        istore->AddImportanceGeometryCell(imp, cell);  

        const auto ppv_patch = (G4PVParameterised*)lv_patch->GetDaughter(0); 

        if (ppv_patch->IsParameterised()) {
          const auto unit_lv = ppv_patch->GetLogicalVolume(); 
          const auto rpl = get_plane_replication_data(ppv_patch); 

          for (int k=0; k<rpl.fNreplica; k++) {
            cell = G4GeometryCell(*ppv_patch, k); 
            if (istore->IsKnown(cell) == false) {
              printf("PATCH MODULE: Adding %s (rp nr %i) to istore with importance %g\n",
                  cell.GetPhysicalVolume().GetName().data(),
                  cell.GetReplicaNumber(), imp);              

              istore->AddImportanceGeometryCell(imp, cell);  

              for (int k=0; k<unit_lv->GetNoDaughters(); k++) {
                const auto component_pv = unit_lv->GetDaughter(k); 
                cell = G4GeometryCell(*component_pv, component_pv->GetCopyNo()); 
                if (istore->IsKnown(cell) == false) {
                  printf("PATCH UNIT: Adding %s (rp nr %i) to istore with importance %g\n",
                      cell.GetPhysicalVolume().GetName().data(),
                      cell.GetReplicaNumber(), imp);              

                  istore->AddImportanceGeometryCell(imp, cell);  
                }
              }
            }
          }
        }
      }
    } // end of patch
  } // end of waffle face 

  for (const auto edge : fCryostat->GetCryostatSupportStructureEdges()) {
    const auto edge_lv = edge->GetLogicalVolume(); 
    const auto edge_ppv = edge_lv->GetDaughter(0); 
    const auto edge_unit_lv = edge_ppv->GetLogicalVolume(); 

    auto cell = G4GeometryCell(*edge, edge->GetCopyNo()); 
    if (istore->IsKnown(cell) == false) {
      printf("EDGE MODULE: Adding %s (rp nr %i) to istore with importance %g\n",
          cell.GetPhysicalVolume().GetName().data(),
          cell.GetReplicaNumber(), imp);              
      istore->AddImportanceGeometryCell(imp, cell); 

      const auto repl = get_plane_replication_data(static_cast<G4PVParameterised*>(edge_ppv)); 
      for (int k=0; k<repl.fNreplica; k++) {
        cell = G4GeometryCell(*edge_ppv, k); 
        if (istore->IsKnown(cell) == false) {
          printf("EDGE UNIT: Adding %s (rp nr %i) to istore with importance %g\n",
              cell.GetPhysicalVolume().GetName().data(),
              cell.GetReplicaNumber(), imp);              
          istore->AddImportanceGeometryCell(imp, cell); 
        }
      }
    }


  }

  printf("\nWaffle unit\n");
  const auto waffle = fCryostat->GetWaffleUnit(); 
  const auto waffle_lv = waffle->GetModLV(); 

  for (G4int k=0; k<waffle_lv->GetNoDaughters(); k++) {
    auto vol = waffle_lv->GetDaughter(k); 
    auto cell = G4GeometryCell(*vol, vol->GetCopyNo()); 
    if (istore->IsKnown(cell)==false) {
      printf("Adding %s to istore with importance %g (rep nr. %i, %p)\n", 
          cell.GetPhysicalVolume().GetName().data(), 
          imp, cell.GetReplicaNumber(), static_cast<void*>(vol) );
      istore->AddImportanceGeometryCell(imp, cell); 
    }
  }

  printf("\nWaffle edge unit\n");
  const auto edgeunit = fCryostat->GetWaffleCornerUnit(); 
  const auto edgeunit_lv = edgeunit->GetModLV(); 
  for (G4int k=0; k<edgeunit_lv->GetNoDaughters(); k++) {
    auto vol = edgeunit_lv->GetDaughter(k); 
    auto cell = G4GeometryCell(*vol, vol->GetCopyNo()); 
    if (istore->IsKnown(cell)==false) {
      printf("Adding %s to istore with importance %g (rep nr. %i, %p)\n", 
          cell.GetPhysicalVolume().GetName().data(), 
          imp, cell.GetReplicaNumber(), static_cast<void*>(vol) );
      istore->AddImportanceGeometryCell(imp, cell); 
    }
  }



  printf("\nCryostat layers\n");
  for (const auto &layer : fCryostat->GetCryostatStructure())
  {
    imp = layer.second.fImportance;
    const auto vol = layer.second.fModule->GetModPV();
    G4cout << "Going to assign importance: " << imp << ", to volume: " 
      << vol->GetName() << " rep nr: " << vol->GetCopyNo() << G4endl;
    istore->AddImportanceGeometryCell(imp, *vol, vol->GetCopyNo());
  }

  // the remaining part pf the geometry (rest) gets the same
  // importance as the innermost cryostat layer
  //
  printf("\nActive volume -----------------------------------\n");
  istore->AddImportanceGeometryCell(
      imp,*fLArTarget->GetModPV(), fLArTarget->GetModPV()->GetCopyNo());
  for (int i=0; i<fLArTarget->GetModLV()->GetNoDaughters(); i++) {
    auto vol = fLArTarget->GetModLV()->GetDaughter(i); 
    auto cell = G4GeometryCell(*vol, vol->GetCopyNo()); 
    if (istore->IsKnown(cell) == false) {
      printf("Adding %s (replica nr %i) to istore with importance %g\n", 
          cell.GetPhysicalVolume().GetName().data(), cell.GetReplicaNumber(), imp);
      istore->AddImportanceGeometryCell(imp, cell); 
    }
  }

  printf("\nTPCs --------------------------------------------\n");
  for (const auto &tpc_ : fTPC) {
    auto tpc = tpc_.second;

    auto field_cage = tpc->GetFieldCage(); 
    if (field_cage) {
      auto field_cage_vol = field_cage->GetModLV()->GetDaughter(0); 

      auto cell = G4GeometryCell(*field_cage->GetModPV(), field_cage->GetModPV()->GetCopyNo()); 
      if (istore->IsKnown(cell) == false) {
        printf("Adding %s (replica nr %i) to istore with importance %g\n", 
            cell.GetPhysicalVolume().GetName().data(), cell.GetReplicaNumber(), imp);
        istore->AddImportanceGeometryCell(imp, cell); 
      }

      auto fc_repl = get_plane_replication_data((G4PVParameterised*)field_cage_vol); 
      for (int i=0; i<fc_repl.fNreplica; i++) {
        cell = G4GeometryCell(*field_cage_vol, i); 
        if (istore->IsKnown(cell) == false) {
          printf("Adding %s with Replica nr %i\n", 
              cell.GetPhysicalVolume().GetName().data(), i);

          istore->AddImportanceGeometryCell(imp, cell); 
        }
      }

      for (int i=0; i<field_cage_vol->GetLogicalVolume()->GetNoDaughters(); i++) {
        auto vol = field_cage_vol->GetLogicalVolume()->GetDaughter(i); 
        auto cell = G4GeometryCell(*vol, vol->GetCopyNo()); 
        if (istore->IsKnown(cell) == false) {
          printf("Adding %s (rp nr %i) to istore with importance %g\n", 
              vol->GetName().data(), vol->GetCopyNo(), imp);
          istore->AddImportanceGeometryCell(imp, cell); 
        }
      }
    }
    printf("TPC ID = %i\n", tpc->GetID());
    SLArDetAnodeAssembly* anode = nullptr; 
    for (const auto &a : fAnodes) {
      if (a.second->GetTPCID() == tpc->GetID()) {
        anode = a.second; 
        break;
      }
    }
    printf("\nAnode -----------------------------------------\n");
    auto anode_vol = anode->GetModLV()->GetDaughter(0); 
    auto mt_row = anode->GetTileAssemblyRow(); 
    auto mt_row_vol = mt_row->GetModLV()->GetDaughter(0); 
    for (int i=0; i<anode_vol->GetLogicalVolume()->GetNoDaughters(); i++) {
      const auto vol = (G4PVParameterised*)anode_vol->GetLogicalVolume()->GetDaughter(i);
      const auto plane_repl = get_plane_replication_data(vol); 
      for (int j=0; j<plane_repl.fNreplica; j++) {
        auto cell = G4GeometryCell(*vol, j); 
        if (istore->IsKnown(cell) == false) {
          printf("Adding %s (rp nr %i) to istore with importance %g\n",
              vol->GetName().data(), j, imp);
          istore->AddImportanceGeometryCell(imp, cell);
        }

        auto vol_mt = vol->GetLogicalVolume()->GetDaughter(0); 
        const auto mt_repl = get_plane_replication_data((G4PVParameterised*)vol); 
        for (int k=0; k<mt_repl.fNreplica; k++) {
          cell = G4GeometryCell(*vol_mt, k); 
          if (istore->IsKnown(cell) == false) {
            printf("MT MODULE: Adding %s (rp nr %i) to istore with importance %g\n",
                cell.GetPhysicalVolume().GetName().data(), 
                cell.GetReplicaNumber(), imp);              
            istore->AddImportanceGeometryCell(imp, cell); 
          }
        }
      }
    }


  }

  printf("\nReadout Tile System -------------------------\n");
  const auto megatile_vol = (G4PVParameterised*)fReadoutMegaTile.begin()->second->GetModPV(); 
  const auto tile_row_vol = (G4PVParameterised*)megatile_vol->GetLogicalVolume()->GetDaughter(0); 
  const auto pcb_vol     = (G4PVParameterised*)tile_row_vol->GetLogicalVolume()->GetDaughter(0); 
  const auto base_vol  = (G4PVParameterised*)tile_row_vol->GetLogicalVolume()->GetDaughter(1); 
  const auto sensor_vol  = (G4PVParameterised*)tile_row_vol->GetLogicalVolume()->GetDaughter(2); 

  const auto tile_row_repl = get_plane_replication_data(megatile_vol); 
  const auto tile_repl     = get_plane_replication_data(tile_row_vol); 

  for (int i=0; i<tile_row_repl.fNreplica; i++) {
    auto cell = G4GeometryCell(*tile_row_vol, i); 
    if (istore->IsKnown(cell) == false) {
      printf("TILE ROW: Adding %s (rp nr %i) to istore with importance %g\n",
          cell.GetPhysicalVolume().GetName().data(), 
          cell.GetReplicaNumber(), imp);              
      istore->AddImportanceGeometryCell(imp, cell); 
    }
  }

  for (int i=0; i<tile_repl.fNreplica; i++) {
    auto cell = G4GeometryCell(*pcb_vol, pcb_vol->GetCopyNo()); 
    if (istore->IsKnown(cell) == false) {
      printf("TILE MODULE: Adding %s (rp nr %i) to istore with importance %g\n",
          cell.GetPhysicalVolume().GetName().data(), 
          cell.GetReplicaNumber(), imp);              
      istore->AddImportanceGeometryCell(imp, cell); 
    }
    cell = G4GeometryCell(*base_vol, base_vol->GetCopyNo()); 
    if (istore->IsKnown(cell) == false) {
      printf("TILE MODULE: Adding %s (rp nr %i) to istore with importance %g\n",
          cell.GetPhysicalVolume().GetName().data(), 
          cell.GetReplicaNumber(), imp);              
      istore->AddImportanceGeometryCell(imp, cell); 
    }
    cell = G4GeometryCell(*sensor_vol, sensor_vol->GetCopyNo()); 
    if (istore->IsKnown(cell) == false) {
      printf("TILE MODULE: Adding %s (rp nr %i) to istore with importance %g\n",
          cell.GetPhysicalVolume().GetName().data(), 
          cell.GetReplicaNumber(), imp);              
      istore->AddImportanceGeometryCell(imp, cell); 
    }
  }

  const auto sensor_plane_vol = sensor_vol->GetLogicalVolume()->GetDaughter(0); 
  const auto cell_row_vol = sensor_plane_vol->GetLogicalVolume()->GetDaughter(0); 
  const auto cell_row_repl = get_plane_replication_data( (G4PVParameterised*)sensor_plane_vol); 
  for (int i=0; i<cell_row_repl.fNreplica; i++) {
    auto cell = G4GeometryCell(*cell_row_vol, i); 
    if (istore->IsKnown(cell) == false) {
      printf("CELL ROW: Adding %s (rp nr %i) to istore with importance %g\n",
          cell.GetPhysicalVolume().GetName().data(), 
          cell.GetReplicaNumber(), imp);              
      istore->AddImportanceGeometryCell(imp, cell); 
    }
  }


  const auto cell_repl = get_plane_replication_data((G4PVParameterised*)cell_row_vol); 
  for (int i=0; i<cell_row_repl.fNreplica; i++) {
    for (int j=0; j<cell_row_vol->GetLogicalVolume()->GetNoDaughters(); j++) {
      const auto vol = cell_row_vol->GetLogicalVolume()->GetDaughter(j); 
      auto cell = G4GeometryCell(*vol, i); 
      if (istore->IsKnown(cell) == false) {
        printf("CELL MODULE: Adding %s (rp nr %i) to istore with importance %g\n",
            cell.GetPhysicalVolume().GetName().data(), 
            cell.GetReplicaNumber(), imp);              
        istore->AddImportanceGeometryCell(imp, cell); 
      }

      if (vol->GetLogicalVolume()->GetNoDaughters() > 0) {
        for (int n=0; n<vol->GetLogicalVolume()->GetNoDaughters(); n++) {
          const auto sub_vol = vol->GetLogicalVolume()->GetDaughter(n); 
          cell = G4GeometryCell(*sub_vol, sub_vol->GetCopyNo());
          if (istore->IsKnown(cell) == false) {
            printf("CELL SUBVOLUME: Adding %s (rp nr %i) to istore with importance %g\n",
                cell.GetPhysicalVolume().GetName().data(), 
                cell.GetReplicaNumber(), imp);              
            istore->AddImportanceGeometryCell(imp, cell); 
          }
        }

      }
    }

  }

  printf("\nPhoton Detection System -------------------------\n");
  for (const auto &pdsplane_ : fOpDetArray) {
    const auto pdsplane = pdsplane_.second; 
    printf("pdsplane name: %s - parameterised %i\n",
        pdsplane->GetModPV()->GetName().data(), 
        pdsplane->GetModPV()->IsParameterised());
    auto cell = G4GeometryCell(*pdsplane->GetModPV(), pdsplane->GetModPV()->GetCopyNo()); 
    if (istore->IsKnown(cell) == false) {
      printf("Adding %s (rp nr %i) to istore with importance %g\n",
          cell.GetPhysicalVolume().GetName().data(), cell.GetReplicaNumber(), imp);
      istore->AddImportanceGeometryCell(imp, cell); 
    }

    auto row_vol = (G4PVParameterised*)pdsplane->GetModLV()->GetDaughter(0); 
    printf("SC ROW: %s - replicated: %i\n", row_vol->GetName().data(), row_vol->IsParameterised());
    auto row_repl = get_plane_replication_data(row_vol); 
    for (int i=0; i<row_repl.fNreplica; i++) {
      cell = G4GeometryCell(*row_vol, i); 
      if (istore->IsKnown(cell) == false) {
        printf("SC ROW: Adding %s (rp nr %i) to istore with importance %g\n",
            cell.GetPhysicalVolume().GetName().data(), cell.GetReplicaNumber(), imp);
        istore->AddImportanceGeometryCell(imp, cell); 
      }

      auto sc_vol = row_vol->GetLogicalVolume()->GetDaughter(0); 
      printf("SC MODULE: %s - replicated: %i\n", 
          sc_vol->GetName().data(), sc_vol->IsReplicated());
      const auto sc_repl = get_plane_replication_data((G4PVParameterised*)sc_vol); 

      for (int j=0; j<sc_repl.fNreplica; j++) {
        cell = G4GeometryCell(*sc_vol, j); 
        if (istore->IsKnown(cell) == false) {
          printf("SC MODULE: Adding %s (rp nr %i) to istore with importance %g\n",
              cell.GetPhysicalVolume().GetName().data(), 
              cell.GetReplicaNumber(), imp); 
          istore->AddImportanceGeometryCell(imp, cell); 
        }
      }
    }

    for (auto& opdet : fOpDetCatalog) {
      for (int k=0; k<opdet.second->GetModLV()->GetNoDaughters(); k++) {
        auto vol = opdet.second->GetModLV()->GetDaughter(k); 
        cell = G4GeometryCell(*vol, vol->GetCopyNo()); 
        if (istore->IsKnown(cell) == false) {
          printf("SC OBJECT: Adding %s (rp nr %i) to istore with importance %g\n",
              cell.GetPhysicalVolume().GetName().data(), 
              cell.GetReplicaNumber(), imp); 
          istore->AddImportanceGeometryCell(imp, cell); 
        }
      }
    }

    if (fSuperCell)
    {
      for (int k=0; k<fSuperCell->GetModLV()->GetNoDaughters(); k++) {
        auto vol = fSuperCell->GetModLV()->GetDaughter(k); 
        cell = G4GeometryCell(*vol, vol->GetCopyNo()); 
        if (istore->IsKnown(cell) == false) {
          printf("SC OBJECT: Adding %s (rp nr %i) to istore with importance %g\n",
              cell.GetPhysicalVolume().GetName().data(), 
              cell.GetReplicaNumber(), imp); 
          istore->AddImportanceGeometryCell(imp, cell); 
        }
      }
    }


    if (fSiPM) {
      for (int k=0; k<fSiPM->GetModLV()->GetNoDaughters(); k++) {
        auto vol = fSiPM->GetModLV()->GetDaughter(k); 
        cell = G4GeometryCell(*vol, vol->GetCopyNo()); 
        if (istore->IsKnown(cell) == false) {
          printf("SiPM OBJECT: Adding %s (rp nr %i) to istore with importance %g\n",
              cell.GetPhysicalVolume().GetName().data(), 
              cell.GetReplicaNumber(), imp); 
          istore->AddImportanceGeometryCell(imp, cell); 
        }
      }
    }

  }

  return istore;
}

/**
 * @details Construct some scorers to evaluate the cryostat shielding performance. 
 * The method assigns a G4PSTermination scorer
 * to the borated polyethilene layers to count the nr of neutrons stopped in 
 * those volumes. Similarly, a G4PSFlatSurfaceCurrent is assigned to the cryostat
 * outer and inner walls to check the number of neutrons entering the cryostat and
 * the TPC active volume. 
 *
 * TODO: replace the hardcoded CopyIDs of the interested cryostat layers with 
 * a more flaxible solution. 
 */
void SLArDetectorConstruction::ConstructCryostatScorer() {
  // create particle filters
  G4SDParticleFilter* neutronFilter = new G4SDParticleFilter("neutronFilter"); 
  G4SDParticleFilter* gammaFilter = new G4SDParticleFilter("gammaFilter"); 
  G4SDParticleWithEnergyFilter* gammaEnergyFilter = 
    new G4SDParticleWithEnergyFilter("gamma", 0.5); 

  neutronFilter->add("neutron"); 
  gammaFilter->add("gamma"); 


  G4SDManager* SDman = G4SDManager::GetSDMpointer();
  std::vector<G4MultiFunctionalDetector*> MFDetectors; 

  int ilayer = 0;
  for (const auto &layer_ : fCryostat->GetCryostatStructure()) {
    auto layer = layer_.second;
    auto mfd = new G4MultiFunctionalDetector("Cryostat/"+layer.fName); 

    // create scorers 
    G4PSTermination* captureCntsNeutrons = 
      new G4PSTermination("terminationNeutrons"+layer.fName); 
    captureCntsNeutrons->SetFilter(neutronFilter); 
    G4PSNofSecondary* secondaries = 
      new G4PSNofSecondary("secondaryGammas"+layer.fName); 
    secondaries->SetFilter(gammaEnergyFilter);
    G4PSTermination* captureCntsGamma = 
      new G4PSTermination("terminationGamma"+std::to_string(ilayer)); 

    captureCntsNeutrons->SetFilter(gammaFilter);  
    mfd->RegisterPrimitive(captureCntsGamma); 

    SDman->AddNewDetector( mfd );  

    SetSensitiveDetector(layer.fModule->GetModLV(), mfd); 
    ilayer++; 
  }

}

void SLArDetectorConstruction::ConstructExperimentalHall() {
  fExpHall->BuildMaterials(fMaterialDBFile); 
  fExpHall->BuildLayers( fWorldPhys ); 
  fExpHall->BuildAndPlacePV("exp_hall_pv", nullptr, G4ThreeVector(0, 0, 0), fWorldLog, false, 88800);

  return;
}

void SLArDetectorConstruction::ConstructShielding() {

  if (fShielding.empty())  return;

  G4cout << "\nSLArDetectorConstruction: Building the Shielding" << G4endl;
  const G4ThreeVector hall_center = fExpHall->GetBoxCenter();
  const G4ThreeVector hall_halfsize = fExpHall->GetBoxHalfSize();
  const G4double target_dim_x = fLArTarget->GetGeoPar("det_size_x");
  const G4double target_dim_y = fLArTarget->GetGeoPar("det_size_y");
  const G4double target_dim_z = fLArTarget->GetGeoPar("det_size_z");
  const G4double target_pos_x = fLArTarget->GetGeoPar("det_pos_x");
  const G4double target_pos_y = fLArTarget->GetGeoPar("det_pos_y");
  const G4double target_pos_z = fLArTarget->GetGeoPar("det_pos_z");
  G4double cryostat_tk  = fCryostat->GetGeoPar("cryostat_tk");
  if (fCryostat->HasSupportStructure()) {
    cryostat_tk += fCryostat->GetGeoPar("waffle_total_width");
  }
  
  const G4ThreeVector target_pos(target_pos_x, target_pos_y, target_pos_z);
  const G4ThreeVector target_halfsize(0.5*target_dim_x, 0.5*target_dim_y, 0.5*target_dim_z);
  const G4ThreeVector cryostat_halfsize = target_halfsize + 
    G4ThreeVector( cryostat_tk, cryostat_tk, cryostat_tk );

  const G4ThreeVector gap_cavern_cryostat = hall_halfsize - (cryostat_halfsize + target_pos);

  // get thickness of the floor shielding (in case there is one)
  G4double floor_shield_thickness = 0.0;
  for (const auto& shield : fShielding) {
    if (shield->GetFace() == geo::EBoxFace::kYminus) {
      floor_shield_thickness += shield->GetGeoPar("shielding_thickness");
    }
  }

  for (auto& shield : fShielding) {
    const geo::EBoxFace face = shield->GetFace();
    const G4String face_name = geo::get_face_name( face ); 
    G4RotationMatrix* shield_rot = nullptr;

    G4ThreeVector shield_pos(0.0, 0.0, 0.0);
    G4double shield_thickness = shield->GetGeoPar("shielding_thickness");
    G4ThreeVector gap_shield_cryostat = gap_cavern_cryostat - 
      G4ThreeVector( shield_thickness, shield_thickness, shield_thickness );
    G4ThreeVector shield_halfsize(shield->GetGeoPar("dim_x")*0.5,
        shield_thickness*0.5, // this value is unused 
        shield->GetGeoPar("dim_z")*0.5);

    G4double gap = 0.0;

    switch (face) {
      case geo::EBoxFace::kYminus:
        shield_pos.set(0.0, 
            hall_center.y() - hall_halfsize.y() + shield_thickness*0.5,
            hall_center.z());
        break;
      case geo::EBoxFace::kYplus:
        {
          shield_rot = new G4RotationMatrix();
          shield_rot->rotateZ(CLHEP::pi);
          shield_pos.set(0.0, 
              hall_center.y() - hall_halfsize.y() + floor_shield_thickness + shield_thickness*0.5 + 
              target_dim_y + 2*cryostat_tk,
              hall_center.z());
          break;
        }
      case geo::EBoxFace::kXminus:
        shield_rot = new G4RotationMatrix();
        shield_rot->rotateZ(CLHEP::halfpi);
        gap = fabs( gap_shield_cryostat.x() );
        shield_pos.set(
            hall_center.x() - hall_halfsize.x() + (shield_thickness+gap)*0.5,
            hall_center.y() - hall_halfsize.y() + floor_shield_thickness + shield_halfsize.x(),
            hall_center.z());
        break;
      case geo::EBoxFace::kXplus:
        shield_rot = new G4RotationMatrix();
        shield_rot->rotateZ(-CLHEP::halfpi);
        gap = fabs( gap_shield_cryostat.x() );
        shield_pos.set(
            hall_center.x() + hall_halfsize.x() - (shield_thickness+gap)*0.5,
            hall_center.y() - hall_halfsize.y() + floor_shield_thickness + shield_halfsize.x(),
            hall_center.z());
        break;
      case geo::EBoxFace::kZminus:
        shield_rot = new G4RotationMatrix();
        shield_rot->rotateX(-CLHEP::halfpi);
        gap = fabs( gap_shield_cryostat.z() );
        shield_pos.set(
            hall_center.x(),
             hall_center.y() - hall_halfsize.y() + floor_shield_thickness + shield_halfsize.z(),
            hall_center.z() - hall_halfsize.z() + (shield_thickness+gap)*0.5);
        break;
      case geo::EBoxFace::kZplus:
        shield_rot = new G4RotationMatrix();
        shield_rot->rotateX(CLHEP::halfpi);
        gap = fabs( gap_shield_cryostat.z() );
        shield_pos.set(
            hall_center.x(),
            hall_center.y() - hall_halfsize.y() + floor_shield_thickness + shield_halfsize.z(),
            hall_center.z() + hall_halfsize.z() - (shield_thickness+gap)*0.5);
        break;
      default:
        G4Exception("SLArDetectorConstruction::Construct()",
            "InvalidGeometryConfig", FatalException, 
            "Invalid shielding face orientation");
        break;
    }

    if (gap > 0.0) {
      // get importance of the last layer in the map
      G4double imp_last = shield->GetShieldingLayers().rbegin()->second.fImportance;
      shield->AddLayer("airgap", gap, "Air", imp_last);
    }
    shield->SetMaterial( fWorldLog->GetMaterial() );
    shield->BuildMaterials(fMaterialDBFile);
    shield->BuildShielding();
    shield->SetVisAttributes();

    shield->BuildAndPlacePV(face_name+"_shielding_pv", shield_rot, shield_pos, 
        fWorldLog, false, static_cast<int>(face) );

    printf("Shielding face %s constructed with effective thickness %g cm (airgap included) \n", 
        face_name.data(), shield->GetGeoInfo()->GetGeoPar("shielding_thickness")/CLHEP::cm);
  }
}


