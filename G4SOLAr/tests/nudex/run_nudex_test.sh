#!/bin/bash
# Test of the NuDEX integration in SOLAr-sim
#
# usage: ./run_nudex_test.sh <SOLAr-sim install folder> [n_events]
#
# Source geant4.sh and set G4NEUTRONHPDATA (and G4NUDEXLIBDATA, if needed) first.
# It needs jcompose and root in PATH, and nudex_test.C must be in the same folder as this script.

[ -n "$1" ] || { echo "usage: $0 <SOLAr-sim install folder> [n_events]"; exit 1; }
here=$(cd "$(dirname "$0")" && pwd)
install=$(cd "$1" && pwd) || exit 1
nev=${2:-3000}
sim="$install/bin/solar_sim"
geo_compose="$install/assets/geometry/solarfd/solar_fd_compose.json"
mat="$install/assets/materials/materials_db.json"
for f in "$sim" "$geo_compose" "$mat" "$here/nudex_test.C"; do
  [ -e "$f" ] || { echo "cannot find $f"; exit 1; }
done

for c in jcompose root; do
  command -v $c > /dev/null || { echo "$c is not in PATH"; exit 1; }
done

out="$PWD/nudex_test_output"
mkdir -p "$out" && cd "$out" || exit 1
rm -f *.root *.log
status=0
pass() { echo "[PASS] $1"; }
fail() { echo "[FAIL] $1"; status=1; }

# Merge the geometry in a single file
geo="$out/solarfd.json"
JCONF_PATH="$install/assets/geometry" jcompose -o "$geo" "$geo_compose" || exit 1

# Thermal neutrons from the center of the TPC
cat > gun.json <<EOF
{
  "generator" : [
    {
      "type" : "particlegun",
      "label" : "thermal_neutrons",
      "config" : {
        "particle" : "neutron",
        "energy" : {"mode" : "mono", "value" : {"val" : 2.53e-8, "unit" : "MeV"}},
        "direction" : {"type" : "isotropic"},
        "vertex_gen" : {
          "type" : "point",
          "config" : {"xyz" : {"val" : [0, 0, 0], "unit" : "cm"}, "volume" : "TPC10"}
        }
      }
    }
  ]
}
EOF

make_macro() { # name, events
cat > "$1.mac" <<EOF
/SLAr/scint/enablePhGeneration false
/SLAr/manager/enableAnodeOutput false
/SLAr/manager/enablePDSOutput false
/SLAr/gen/configure $out/gun.json
/SLAr/manager/SetOutputName $1.root
/run/printProgress 1000
/run/beamOn $2
EOF
}

run() { # name, seed, physics list, events
  echo "running $1 (seed $2, $3, $4 events)..."
  make_macro "$1" "$4"
  "$sim" -g "$geo" -p "$mat" -m "$1.mac" -d "$out/" -o "$1.root" -r "$2" -l "$3" > "$1.log" 2>&1
  local rc=$?
  if [ $rc = 0 ] && [ -s "$1.root" ]; then pass "$1 completed"
  else fail "$1 failed with exit code $rc, see $out/$1.log"; tail -n 15 "$1.log"; fi
}

run seed1       1001 FTFP_BERT_HP "$nev"
run seed2       2002 FTFP_BERT_HP "$nev"
run seed1_again 1001 FTFP_BERT_HP "$nev"
run no_hp       1001 FTFP_BERT    500

echo; echo "--- Configuration"
if grep -q "NuDEX enabled" seed1.log; then pass "$(grep -m1 'NuDEX enabled' seed1.log)"
else fail "NuDEX is not enabled in seed1.log"; fi
if [ -s seed1.log ] && ! grep -q "Z = 18.*is not found" seed1.log; then
  pass "neutron data available for all argon isotopes"
else
  fail "neutron data missing for some argon isotopes: check G4NEUTRONHPDATA"
fi
if grep -q "NuDEX is not used" no_hp.log; then pass "FTFP_BERT runs without NuDEX"
else fail "unexpected NuDEX status with FTFP_BERT"; fi

echo; echo "--- Physics"
root -l -b -q -e "gROOT->Macro(\"$install/bin/rootlogon.C\");" \
  -e ".x $here/nudex_test.C(\"seed1.root\",\"seed2.root\",\"seed1_again.root\")" > analysis.log 2>&1
grep -E '^\[|^   ' analysis.log
grep -q '^ANALYSIS DONE' analysis.log || fail "analysis failed, see $out/analysis.log"
grep -q '^\[FAIL\]' analysis.log && status=1

echo
[ $status = 0 ] && echo "ALL TESTS PASSED" || echo "SOME TESTS FAILED (output in $out)"
exit $status
