#!/bin/bash
set -eu
root="$(cd "$(dirname "$0")/../.." && pwd)"
mkdir -p work
if [ "$#" -eq 0 ]; then set -- prepare measure; fi
for name in "$@"; do
  g++ -std=c++2c -O3 -march=native -DNDEBUG -pthread -DZXC_STATIC_DEFINE -I"$root/include" -Izxc-main/include "$root/bench/v11/$name.cpp" work/zxc/libzxc.a -l:liblz4.so.1 -lzstd -o "work/${name}11"
done
