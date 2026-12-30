/**
 * @author      : Daniele Guffanti (University and INFN Milano-Bicocca)
 * @file        : SLArNuDEXSetup.hh
 * @brief       : Helpers to configure NuDEX for the gamma cascade after n-capture
 */

#ifndef SLARNUDEXSETUP_HH

#define SLARNUDEXSETUP_HH

#include <filesystem>

#include "globals.hh"

/**
 * @brief Enable NuDEX and give its cascade generator a job-dependent seed
 *
 * * @details NuDEX does not use G4Random. It samples the gamma cascades with
 * private random engines, whose seeds are read from the table
 * `GeneralStatNuclParameters.dat` of the G4NUDEXLIB dataset. Since the table is
 * the same for all jobs, changing the seed of the simulation would not change
 * the sequence of cascades generated for each nucleus.
 *
 * NuDEX has no public interface to set its seeds, so this class creates a
 * temporary view of the dataset in which only the cascade seed is modified,
 * and points the environment variable `G4NUDEXLIBDATA` to it. The change
 * affects the current process only and the original dataset is never modified.
 *
 * The last three columns of the table are the seeds used by NuDEX:
 * | Column  | Used for                                    | Modified |
 * |---------|---------------------------------------------|----------|
 * | `seed1` | Generation of the statistical level scheme  | no       |
 * | `seed2` | Generation of the branching ratios          | no       |
 * | `seed3` | Sampling of the gamma cascades              | yes      |
 *
 * `seed1` and `seed2` define the properties of the nucleus and must be the
 * same in all jobs. `seed3` only selects the cascades drawn from it.
 *
 * Usage:
 * @code{.cpp}
 * auto nudex = std::make_unique<SLArNuDEXSetup>(seed);
 * runManager->SetUserInitialization(new SLArPhysicsList(physName, do_cerenkov));
 * runManager->Initialize();
 * if (!SLArNuDEXSetup::IsActive()) {
 *   // the selected physics list does not use NuDEX
 * }
 * @endcode
 *
 * @note NuDEX is used only by some of the physics lists with HP neutrons.
 * `FTFP_BERT_HP` supports it since Geant4 11.5.0.
 *
 * @warning The object must be created before the physics list and must be kept
 * alive until the end of the run, because NuDEX reads the dataset while the
 * simulation is running.
 */
class SLArNuDEXSetup {
  public:
    /**
     * @brief Create the temporary dataset and enable NuDEX
     *
     * @details The constructor
     * 1. locates the dataset via `G4NUDEXLIBDATA`;
     * 2. creates a unique folder `slar_nudex_XXXXXX` in the system temporary
     *    directory;
     * 3. fills it with symbolic links to the content of the dataset, except for
     *    `GeneralStatNuclParameters.dat`;
     * 4. writes a copy of the table with `seed3` replaced in all rows by
     *    `1 + seed % 899999999`, within the range accepted by
     *    CLHEP::HepJamesRandom;
     * 5. sets `G4NUDEXLIBDATA` to the temporary folder and calls
     *    G4HadronicParameters::SetEnableNUDEX().
     *
     * A fatal G4Exception is issued in case of failure:
     * - `NuDEX01`: dataset not found
     * - `NuDEX02`: cannot read `GeneralStatNuclParameters.dat`
     * - `NuDEX03`: cannot create the temporary folder
     * - `NuDEX04`: unexpected table format or write error
     *
     * @param seed Seed of the simulation (`-r` option of solar_sim)
     */
    explicit SLArNuDEXSetup(G4long seed);

    /**
     * @brief Delete the temporary dataset
     *
     * @details The folder is not removed if the program crashes or terminates
     * with `exit()`. In that case it can be safely deleted by hand.
     */
    ~SLArNuDEXSetup();
    SLArNuDEXSetup(const SLArNuDEXSetup&) = delete;
    SLArNuDEXSetup& operator=(const SLArNuDEXSetup&) = delete;

    /**
     * @brief Check that NuDEX is registered in the neutron capture process
     *
     * @details Inspect the models of the neutron capture process, including
     * the case in which the process is wrapped by G4BiasingProcessInterface
     * (`-b` option of solar_sim). Call it after G4RunManager::Initialize(),
     * when the physics processes have been built.
     *
     * @return true if the current physics list uses NuDEX for neutron capture
     */
    static G4bool IsActive();

  private:
    std::filesystem::path fTmpDir;
};

#endif /* end of include guard SLARNUDEXSETUP_HH */
