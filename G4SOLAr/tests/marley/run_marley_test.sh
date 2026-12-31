#!/bin/bash
# Test of the MARLEY integration in SOLAr-sim
#
# usage: ./run_marley_test.sh <SOLAr-sim install folder> [n_events]
#
# Source geant4.sh first. It needs jcompose and root in PATH, and marley_test.C
# must be in the same folder as this script.

[ -n "$1" ] || { echo "usage: $0 <SOLAr-sim install folder> [n_events]"; exit 1; }
here=$(cd "$(dirname "$0")" && pwd)
install=$(cd "$1" && pwd) || exit 1
nev=${2:-3000}
sim="$install/bin/solar_sim"
geo_compose="$install/assets/geometry/solarfd/solar_fd_compose.json"
mat="$install/assets/materials/materials_db.json"
for f in "$sim" "$geo_compose" "$mat" "$here/marley_test.C"; do
  [ -e "$f" ] || { echo "cannot find $f"; exit 1; }
done

for c in jcompose root; do
  command -v $c > /dev/null || { echo "$c is not in PATH"; exit 1; }
done

out="$PWD/marley_test_output"
mkdir -p "$out" && cd "$out" || exit 1
rm -f *.root *.log
status=0
pass() { echo "[PASS] $1"; }
fail() { echo "[FAIL] $1"; status=1; }

# Merge the geometry in a single file
geo="$out/solarfd.json"
JCONF_PATH="$install/assets/geometry" jcompose -o "$geo" "$geo_compose" || exit 1

# Same reactions as in the example configurations
reactions='["ve40ArCC_HF-CRPA.react", "ve40ArCC_Bhattacharya2009-Discrete.react"]'
vertex='{"type" : "point", "config" : {"xyz" : {"val" : [0, 0, 0], "unit" : "cm"}, "volume" : "TPC10"}}'

# Monoenergetic neutrinos with fixed direction.
# Energy and direction must match those in marley_test.C
cat > mono.json <<EOF
{
  "generator" : {
    "type" : "marley",
    "label" : "marley_mono",
    "config" : {
      "neutrino" : "ve",
      "direction" : {"type" : "fixed", "config" : {"axis" : [0.36, 0.48, -0.80]}},
      "energy" : {"mode" : "mono", "value" : {"val" : 15, "unit" : "MeV"}},
      "target" : {"nuclides" : [1000180400], "atom_fractions" : [1.0]},
      "reactions" : $reactions,
      "vertex_gen" : $vertex
    }
  }
}
EOF

# Only the primary particles are tested: switch off drift and optical photons, and
# use a physics list without HP neutrons, to make the tracking faster
make_macro() { # name, generator configuration, events
cat > "$1.mac" <<EOF
/SLAr/scint/enablePhGeneration false
/SLAr/phys/DoDriftElectrons false
/SLAr/manager/enableAnodeOutput false
/SLAr/manager/enablePDSOutput false
/SLAr/gen/configure $2
/SLAr/manager/SetOutputName $1.root
/run/printProgress 1000
/run/beamOn $3
EOF
}

run() { # name, seed, generator configuration, events
  echo "running $1 (seed $2, $4 events)..."
  make_macro "$1" "$3" "$4"
  "$sim" -g "$geo" -p "$mat" -m "$1.mac" -d "$out/" -o "$1.root" -r "$2" -l FTFP_BERT > "$1.log" 2>&1
  local rc=$?
  if [ $rc = 0 ] && [ -s "$1.root" ]; then pass "$1 completed"
  else fail "$1 failed with exit code $rc, see $out/$1.log"; tail -n 15 "$1.log"; fi
}

run seed1       1001 "$out/mono.json" "$nev"
run seed2       2002 "$out/mono.json" 200
run seed1_again 1001 "$out/mono.json" 200
run example     1001 "$install/assets/macros/marley_config.json" 200

echo; echo "--- Physics"
root -l -b -q -e "gROOT->Macro(\"$install/bin/rootlogon.C\");" \
  -e ".x $here/marley_test.C" > analysis.log 2>&1
grep -E '^\[|^   ' analysis.log
grep -q '^ANALYSIS DONE' analysis.log || fail "analysis failed, see $out/analysis.log"
grep -q '^\[FAIL\]' analysis.log && status=1

echo
[ $status = 0 ] && echo "ALL TESTS PASSED" || echo "SOME TESTS FAILED (output in $out)"
exit $status
