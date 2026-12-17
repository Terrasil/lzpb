#!/bin/bash
set -eu
root="$(cd "$(dirname "$0")/../.." && pwd)"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
for test in unpack7 pairs entropy compatibility; do
    g++ -std=c++2c -O0 -g1 -fno-omit-frame-pointer -fsanitize=address,undefined -no-pie -I"$root/include" "$root/tests/$test.cpp" -o "$out/$test"
    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$out/$test"
    echo "$test passed (AddressSanitizer, UndefinedBehaviorSanitizer)"
done
