#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
CXX=${CXX:-g++}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
flags=(-std=c++2c -O3 -march=native -Iinclude)
"$CXX" "${flags[@]}" bench/pgo_decode.cpp -o "$work/plain"
"$CXX" "${flags[@]}" -fprofile-generate="$work/profile" bench/pgo_decode.cpp -o "$work/pgo"
"$work/pgo" train > results/pgo-training.csv
"$CXX" "${flags[@]}" -fprofile-use="$work/profile" -Werror=missing-profile -Werror=coverage-mismatch bench/pgo_decode.cpp -o "$work/pgo"
for i in 1 2; do
 if [[ $i == 1 ]]; then order=(plain pgo); else order=(pgo plain); fi
 for exe in "${order[@]}"; do "$work/$exe" > "results/pgo-$exe-$i.csv"; done
done
