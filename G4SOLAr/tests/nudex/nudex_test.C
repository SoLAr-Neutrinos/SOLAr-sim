/**
 * @file  nudex_test.C
 * @brief Check gamma cascades from 40Ar(n,g)41Ar in SOLAr-sim output
 *
 * Called by run_nudex_test.sh
 */

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

#include "TFile.h"
#include "TH1D.h"
#include "TString.h"
#include "TTree.h"

#include "event/SLArMCTruth.hh"

using cascade_t = std::vector<double>; // energies in keV

struct sample_t {
  std::vector<cascade_t> cascades;    // one per capture on 40Ar, in event order
  int n_neutrons = 0;                 // all primary neutrons
  std::map<TString, int> argon_ends;  // end process of the neutrons in argon
};

void check(bool ok, const TString& message)
{
  printf("[%s] %s\n", ok ? "PASS" : "FAIL", message.Data());
}

bool read_sample(const TString& path, sample_t& sample)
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
    for (const auto& primary : truth->GetPrimaries()) {
      const auto& trajectories = primary.GetConstTrajectories();
      TString end = "";
      sample.n_neutrons++;
      for (const auto* t : trajectories) {
        if (t->GetTrackID() == primary.GetTrackID()) end = t->GetEndProcess();
      }
      if (!end.Contains(" + Ar")) continue;
      sample.argon_ends[end]++;
      if (!end.Contains("nCapture") || !end.Contains(" + Ar40 ")) continue;

      cascade_t cascade; // gammas and conversion electrons
      for (const auto* t : trajectories) {
        if (t->GetParentID() != primary.GetTrackID()) continue;
        if (t->GetPDGID() != 22 && t->GetPDGID() != 11) continue;
        cascade.push_back(1e3 * t->GetInitKineticEne());
      }
      std::sort(cascade.begin(), cascade.end());
      sample.cascades.push_back(cascade);
    }
  }
  return true;
}

// Fraction of captures with the same cascade in the two samples
double same_fraction(const sample_t& a, const sample_t& b)
{
  const size_t n = std::min(a.cascades.size(), b.cascades.size());
  size_t same = 0;
  for (size_t i = 0; i < n; i++) {
    const auto& x = a.cascades[i];
    const auto& y = b.cascades[i];
    same += x.size() == y.size() && std::equal(x.begin(), x.end(), y.begin(),
        [](double u, double v) { return std::fabs(u - v) < 1.; });
  }
  return n > 0 ? double(same) / n : 0.;
}

void nudex_test(TString file1, TString file2, TString file1_again)
{
  sample_t s1, s2, s1_again;
  if (!read_sample(file1, s1) || !read_sample(file2, s2) ||
      !read_sample(file1_again, s1_again)) return;

  // 1. Neutron interactions in argon
  int n_argon = 0, n_capture = 0;
  printf("   End process of the neutrons in argon:\n");
  for (const auto& p : s1.argon_ends) {
    printf("   %6i  %s\n", p.second, p.first.Data());
    n_argon += p.second;
    if (p.first.Contains("nCapture")) n_capture += p.second;
  }
  printf("   %i of %i neutrons (%.1f%%) stopped in argon\n",
      n_argon, s1.n_neutrons, 100. * n_argon / s1.n_neutrons);
  const size_t n = s1.cascades.size();
  check(n >= 200, Form("%zu captures on 40Ar (at least 200 needed)", n));
  if (n == 0) return;
  check(n_capture > 0.99 * n_argon,
      Form("%.1f%% of the neutrons stopped in argon are captured (expected > 99%%)",
        100. * n_capture / n_argon));

  // 2. Energy conservation: Sn(41Ar) = 6098.9 keV
  TFile output("nudex_test_hist.root", "RECREATE");
  TH1D h_sum("h_sum", "Total cascade energy;Energy [keV];Captures", 800, 0, 8000);
  TH1D h_gamma("h_gamma", "^{40}Ar(n,#gamma) cascade;Energy [keV];Counts / capture / keV", 7000, 0, 7000);
  TH1D h_mult("h_mult", "Cascade multiplicity;Multiplicity;Captures", 20, -0.5, 19.5);
  const double sn = 6098.9;
  size_t n_good = 0;
  for (const auto& cascade : s1.cascades) {
    double sum = 0;
    for (const double e : cascade) { sum += e; h_gamma.Fill(e, 1. / n); }
    h_sum.Fill(sum);
    h_mult.Fill(cascade.size());
    // conversion electrons lack the binding energy (3.2 keV for the K shell)
    n_good += std::fabs(sum - sn) < 10.;
  }
  check(n_good > 0.98 * n,
      Form("%.1f%% of the cascades sum to Sn = 6098.9 keV within 10 keV (expected > 98%%)",
        100. * n_good / n));

  // 3. Main lines. Reference: ENSDF 40Ar(n,g) E=thermal, NDS 133, 1 (2016)
  const std::vector<std::pair<double, double>> lines = {
    {167.3, 74.0}, {516.0, 23.5}, {1186.8, 48.5}, {4745.0, 51.2}, {5582.0, 10.8}};
  printf("   Energy [keV]   per 100 captures   ENSDF\n");
  bool lines_ok = true;
  const double line_window = 1.5; // keV. Must exclude the 518.7 keV line (1035 -> 516 keV)
  for (const auto& line : lines) {
    int counts = 0;
    for (const auto& cascade : s1.cascades)
      for (const double e : cascade) counts += std::fabs(e - line.first) < line_window;
    const double intensity = 100. * counts / n;
    const double error = 100. * std::sqrt(double(counts)) / n;
    printf("   %8.1f       %5.1f +- %3.1f        %5.1f\n", line.first, intensity, error, line.second);
    lines_ok &= std::fabs(intensity - line.second) < 0.3 * line.second + 3. * error;
  }
  check(lines_ok, "main lines agree with ENSDF within 30% + 3 sigma");

  // 4. Seeds
  const double repeat = same_fraction(s1, s1_again);
  const double other = same_fraction(s1, s2);
  check(repeat > 0.999 && s1.cascades.size() == s1_again.cascades.size(),
      Form("same seed: %.1f%% identical cascades (expected 100%%)", 100. * repeat));
  check(other < 0.6,
      Form("different seeds: %.1f%% identical cascades (expected < 60%%, 100%% if the seed is ignored)",
        100. * other));

  output.Write();
  printf("ANALYSIS DONE\n");
}
