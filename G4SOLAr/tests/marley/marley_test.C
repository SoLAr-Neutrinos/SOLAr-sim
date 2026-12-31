/**
 * @file  marley_test.C
 * @brief Check the MARLEY nue CC events on 40Ar in SOLAr-sim output
 *
 * Only the primary particles are used. Called by run_marley_test.sh, which
 * produces the input files in the current folder.
 */

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "TFile.h"
#include "TH1D.h"
#include "TString.h"
#include "TTree.h"
#include "TVector3.h"

#include "event/SLArMCTruth.hh"

struct particle_t {
  int pdg;
  double ekin; // MeV
  double time; // ns
  TVector3 momentum; // MeV
};
using event_t = std::vector<particle_t>;

// Neutrino energy and direction in the mono.json configuration
const double kEnu = 15.0;
const TVector3 kDirection(0.36, 0.48, -0.80);

// 40Ar -> 40K mass difference (AME2020), in MeV
const double kQ = 1.5044;

// 40K levels, from ENSDF (J. Chen, NDS 140, 1 (2017))
const double kHalfLife1644 = 336.;  // 1643.64 keV level, in ns
const double kHalfLife30   = 4.25;  // 29.83 keV level, in ns
const double kGamma1614 = 1.61381, kGamma843 = 0.84350; // from the 1643.64 keV level
const double kGamma770  = 0.77030, kGamma30  = 0.02983; // next step in the cascade
const double kBranching1614 = 0.804;

void check(bool ok, const TString& message)
{
  printf("[%s] %s\n", ok ? "PASS" : "FAIL", message.Data());
}

bool read_events(const TString& path, std::vector<event_t>& events)
{
  TFile file(path);
  auto tree = file.Get<TTree>("EventTree");
  if (!tree) {
    check(false, "cannot read EventTree from " + path);
    return false;
  }
  SLArMCTruth* truth = nullptr;
  tree->SetBranchAddress("MCTruth", &truth);
  for (Long64_t i = 0; i < tree->GetEntries(); i++) {
    tree->GetEntry(i);
    event_t event;
    for (const auto& p : truth->GetPrimaries()) {
      const auto mom = p.GetMomentum();
      event.push_back({p.GetPDG(), p.GetEnergy(), p.GetTime(), TVector3(mom[0], mom[1], mom[2])});
    }
    events.push_back(event);
  }
  return true;
}

// The recoil of the 40K shifts the gamma energy by up to 0.075% (Doppler)
const particle_t* find_gamma(const event_t& event, const double energy)
{
  for (const auto& p : event)
    if (p.pdg == 22 && std::fabs(p.ekin - energy) < 8e-4 * energy + 1e-5) return &p;
  return nullptr;
}

int count(const event_t& event, const int pdg)
{
  return std::count_if(event.begin(), event.end(),
      [pdg](const particle_t& p) { return p.pdg == pdg; });
}

// Fraction of identical events in the first entries of the two samples
double same_fraction(const std::vector<event_t>& a, const std::vector<event_t>& b)
{
  const size_t n = std::min(a.size(), b.size());
  size_t same = 0;
  for (size_t i = 0; i < n; i++) {
    same += a[i].size() == b[i].size() && std::equal(a[i].begin(), a[i].end(), b[i].begin(),
        [](const particle_t& u, const particle_t& v) {
          return u.pdg == v.pdg && std::fabs(u.ekin - v.ekin) < 1e-6 &&
            std::fabs(u.time - v.time) < 1e-6 * (1. + std::fabs(u.time)); });
  }
  return n > 0 ? double(same) / n : 0.;
}

// The mean of n exponential delays must agree with the expected one in 4 sigma
void check_delay(const TString& name, const std::vector<double>& delays, const double half_life)
{
  const size_t n = delays.size();
  if (n < 50) {
    check(false, Form("%s: only %zu decays (at least 50 needed)", name.Data(), n));
    return;
  }
  double mean = 0;
  for (const double t : delays) mean += t / n;
  const double expected = half_life / std::log(2.);
  const double error = expected / std::sqrt(double(n));
  check(std::fabs(mean - expected) < 4. * error,
      Form("%s: mean delay %.2f ns, expected %.2f +- %.2f ns (%zu decays)",
        name.Data(), mean, expected, error, n));
}

void marley_test()
{
  std::vector<event_t> s1, s2, s1_again, example;
  if (!read_events("seed1.root", s1) || !read_events("seed2.root", s2) ||
      !read_events("seed1_again.root", s1_again) || !read_events("example.root", example) 
      ) return;

  // 1. Final state
  size_t n_electron = 0, n_gamma = 0, n_nucleon = 0;
  std::vector<const event_t*> bound; // events with no nuclear fragment, only 40K + gammas
  for (const auto& event : s1) {
    n_electron += count(event, 11) == 1;
    n_gamma += count(event, 22);
    if (count(event, 1000190400) == 1) bound.push_back(&event);
    else n_nucleon++;
  }
  const size_t n = s1.size();
  check(n > 0 && n_electron == n, Form("%zu of %zu events have one electron", n_electron, n));
  if (n == 0 || bound.empty()) { check(false, "no event with 40K in the final state"); return; }
  printf("   %.2f gammas per event, %.1f%% of the events with nuclear fragments\n",
      double(n_gamma) / n, 100. * n_nucleon / n);

  // 2. Energy and momentum conservation: units, rotation, missing particles
  TFile output("marley_test_hist.root", "RECREATE");
  TH1D h_sum("h_sum", "Total kinetic energy;Energy [MeV];Events", 200, 13, 14);
  TH1D h_gamma("h_gamma", "De-excitation #gamma;Energy [MeV];Counts", 1200, 0, 12);
  TH1D h_time("h_time", "#gamma emission time;Time [ns];Counts", 400, 0, 4000);
  size_t good_energy = 0, good_momentum = 0;
  for (const auto* event : bound) {
    double sum = 0;
    for (const auto& p : *event) sum += p.ekin;
    h_sum.Fill(sum);
    good_energy += std::fabs(sum - (kEnu - kQ)) < 0.002;
  }
  for (const auto& event : s1) {
    TVector3 sum;
    for (const auto& p : event) {
      sum += p.momentum;
      if (p.pdg == 22) { h_gamma.Fill(p.ekin); h_time.Fill(p.time); }
    }
    good_momentum += (sum - kEnu * kDirection).Mag() < 0.01;
  }
  check(good_energy == bound.size(),
      Form("%.1f%% of the events with 40K have total kinetic energy %.3f MeV within 2 keV (expected 100%%)",
        100. * good_energy / bound.size(), kEnu - kQ));
  check(good_momentum == n,
      Form("%.1f%% of the events conserve the neutrino momentum within 10 keV (expected 100%%)",
        100. * good_momentum / n));

  // 3. Emission times
  size_t bad_time = 0, bad_order = 0, no_partner = 0, late_prompt = 0, n1614 = 0, n843 = 0;
  std::vector<double> delay_1644, delay_30;
  for (const auto& event : s1)
    for (const auto& p : event)
      bad_time += !(p.time >= 0.) || (p.pdg == 11 && p.time != 0.);
  for (const auto* event : bound) {
    const auto* g1614 = find_gamma(*event, kGamma1614);
    const auto* g843  = find_gamma(*event, kGamma843);
    const auto* first = g1614 ? g1614 : g843;
    if (!first) {
      // no other 40K level lives longer than a few ns
      late_prompt += std::any_of(event->begin(), event->end(),
          [](const particle_t& p) { return p.time > 150.; });
      continue;
    }
    // the gammas that follow in the cascade cannot precede the one from the 1644 keV level
    const auto* next = find_gamma(*event, g1614 ? kGamma30 : kGamma770);
    if (!next) { no_partner++; continue; }
    n1614 += g1614 != nullptr;
    n843  += g1614 == nullptr;
    delay_1644.push_back(first->time);
    bad_order += next->time < first->time;
    if (g1614) delay_30.push_back(next->time - first->time);
  }
  check(bad_time == 0, Form("%zu particles with negative time or delayed electrons (expected 0)", bad_time));
  check_delay("1643.6 keV level", delay_1644, kHalfLife1644);
  check_delay("  29.8 keV level", delay_30, kHalfLife30);
  // a few can be incomplete: 0.15% of the 800.1 keV level decays go straight to the ground
  // state, and a rare 844.2 keV gamma from a higher level can be taken for the 843.5 keV one
  check(bad_order == 0, Form("%zu gammas emitted before their parent level (expected 0)", bad_order));
  check(no_partner <= 0.02 * delay_1644.size(),
      Form("%zu incomplete cascades below the 1643.6 keV level (expected < 2%%)", no_partner));
  check(late_prompt == 0,
      Form("%zu cascades with late gammas and no 1643.6 keV level (expected 0)", late_prompt));

  // 4. Branching ratio of the 1643.6 keV level
  const double n1644 = n1614 + n843;
  const double branching = n1644 > 0 ? n1614 / n1644 : 0.;
  const double error = n1644 > 0 ? std::sqrt(kBranching1614 * (1. - kBranching1614) / n1644) : 1.;
  check(n1644 > 0 && std::fabs(branching - kBranching1614) < 4. * error,
      Form("1613.8 keV branching ratio %.3f, expected %.3f +- %.3f", branching, kBranching1614, error));
  printf("   %.1f%% of the events with 40K go through the 1643.6 keV level\n",
      100. * n1644 / bound.size());

  // 5. Seeds
  const double repeat = same_fraction(s1, s1_again);
  const double other = same_fraction(s1, s2);
  check(repeat == 1., Form("same seed: %.1f%% identical events (expected 100%%)", 100. * repeat));
  check(other < 0.01, Form("different seeds: %.1f%% identical events (expected 0%%)", 100. * other));

  // 6. Other energy modes: the electrons must have the energies of the spectrum
  auto check_spectrum = [](const TString& name, const std::vector<event_t>& events, const double emax) {
    size_t good = 0;
    double emin_found = 1e9, emax_found = 0;
    for (const auto& event : events) {
      double sum = 0;
      for (const auto& p : event) sum += p.ekin;
      if (count(event, 11) == 1 && sum > 0. && sum < emax) good++;
      emin_found = std::min(emin_found, sum);
      emax_found = std::max(emax_found, sum);
    }
    check(!events.empty() && good == events.size() && emax_found - emin_found > 2.,
        Form("%s: %zu of %zu good events, total kinetic energy from %.1f to %.1f MeV",
          name.Data(), good, events.size(), emin_found, emax_found));
  };
  check_spectrum("example configuration", example, 20. - kQ);

  output.Write();
  printf("ANALYSIS DONE\n");
}
