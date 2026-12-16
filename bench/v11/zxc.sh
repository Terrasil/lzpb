#!/bin/bash
set -eu
src=$(realpath "$1")
mkdir -p "$2"
cd "$2"
flags=(-std=c17 -O3 -DNDEBUG -DZXC_STATIC_DEFINE -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -D_FILE_OFFSET_BITS=64 -D_LARGEFILE_SOURCE -I"$src/include" -I"$src/src/lib" -I"$src/src/lib/vendors" -fPIC -pthread)
for mod in compress decompress huffman; do
  for variant in default avx2 avx512; do
    opts=()
    case "$variant" in
      avx2) opts=(-mavx2 -mbmi -mbmi2 -mlzcnt) ;;
      avx512) opts=(-mavx512f -mavx512bw -mavx512vl -mavx512vbmi -mavx512vbmi2 -mbmi -mbmi2 -mlzcnt) ;;
    esac
    gcc "${flags[@]}" "${opts[@]}" "-DZXC_FUNCTION_SUFFIX=_$variant" -c "$src/src/lib/zxc_$mod.c" -o "zxc_${mod}_$variant.o" &
  done
  wait
done
gcc "${flags[@]}" -c "$src"/src/lib/zxc_{common,pivco_tables,dict,driver,dispatch,pstream,seekable}.c
test "$(find . -maxdepth 1 -name 'zxc_*.o' | wc -l)" = 16
ar rcs libzxc.a zxc_*.o
