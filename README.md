# LZPB 0.11.1

LZPB (Lempel-Ziv Pareto Batch) is a header-only C++ library for general-purpose lossless compression. It supports independent blocks, sequential streams and indexed archives. The defaults are **Balanced**, **32 commands per batch** and **256 KiB per chunk**. All file types use the same encoder and decoder.

[Build](#build) · [Block API](#block-api) · [Sequential streaming](#sequential-streaming) · [Random access](#random-access-and-memory-mapping) · [Measurements](#measurements) · [Reproduction](bench/v11/README.md)

## Changes in 0.11.1

* The decoder groups up to 32 commands under shared bounds checks. Batch size is a compile-time setting. It does not set the number of threads, SIMD lanes or chunks.
* The 7-bit literal decoder now processes contiguous bytes in each pass. The first pass initializes the last row. Later passes add one bit per byte. The compiler can vectorize the inner loop. LZPB uses standard C++ without handwritten SIMD, assembly or CPU-specific branches.
* The encoder and the block, stream and archive formats are unchanged from 0.11.0. All [989 Balanced blocks](results/v11.1/compatibility.csv) in the release test matched the old encoder byte for byte and decoded correctly using the original 0.11.0 headers.

## Build

Copy the entire `include/` tree and include `<lzpb.hpp>`, or link the CMake interface target.

```cmake
set(TE_BUILD_TESTS OFF CACHE BOOL "Build LZPB tests")
add_subdirectory(external/LZPB-0.11.1)
target_link_libraries(my_target PRIVATE lzpb::lzpb)
```

For a standalone build with tests, run these commands from the extracted project directory.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DTE_CXX_STANDARD=26
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The CMake default is C++26. A compiler and CMake version supporting that language mode are required. The core also supports `-DTE_CXX_STANDARD=23`. With GCC or Clang, add `-DTE_NATIVE=ON` to target the build host. The default is OFF. The core has no third-party dependencies. External codecs are only used by optional benchmarks.

Set `-DLZPB_BATCH_SIZE=32` when reusing an existing CMake cache that still contains 8. Fresh builds and direct header inclusion already default to 32. The accepted range is 0 through 128, with 0 disabling grouping. Use the same macro value in all translation units. To override just one call, use `lzpb::decompress<8>(packed, output)`, `lzpb::stream_reader<8>` or `lzpb::archive_cursor<8>`.

## Measurements

One pinned logical CPU on an AMD EPYC 9V74 Linux x86-64 VM, GCC 14.2.0, `-std=c++2c -O3 -march=native -DNDEBUG`. The same run covered all 12 cases, using LZ4 1.10.0, ZXC 1.1.0 and Zstandard 1.5.7. Each file ran in 11 shuffled rounds with at least 15 ms per sample. Every decoded output was compared byte for byte with the input.

The 21 files total 256,556,010 bytes in 989 independent 256 KiB chunks, including a shorter last chunk where needed. Silesia contributes 211,938,580 bytes across 12 files. The other nine inputs consist of six mixed files and three BC7 textures. The 512 KiB TAR experiment is excluded.

| Codec | All 21, MB/s | All 21, packed B | Silesia, MB/s | Silesia, packed B |
|---|---:|---:|---:|---:|
| **LZPB Balanced, Batch32** | 4,250 | 97,392,752 | 4,145 | 76,931,122 |
| LZPB Balanced, Batch8 | 4,188 | 97,392,752 | 4,087 | 76,931,122 |
| LZ4-fast1 | 3,740 | 127,026,488 | 3,637 | 101,587,975 |
| LZ4-HC12 | 3,658 | 100,005,315 | 3,573 | 79,219,005 |
| ZXC-1 | 7,900 | 159,813,043 | 7,432 | 130,380,364 |
| ZXC-3 | 5,276 | 125,799,040 | 4,963 | 99,485,776 |
| ZXC-5 | 4,361 | 107,641,896 | 4,249 | 85,580,316 |
| ZXC-6 | 3,783 | 98,878,471 | 3,671 | 77,472,678 |
| ZXC-7 | 2,884 | 90,380,339 | 2,877 | 70,697,362 |
| Zstd-1 | 1,175 | 94,064,146 | 1,174 | 73,332,573 |
| Zstd-3 | 1,011 | 88,705,858 | 998 | 69,675,730 |
| Zstd-19 | 901 | 77,666,343 | 902 | 60,351,589 |

Throughput in decimal MB/s equals the total uncompressed bytes divided by the sum of median per-file decoding times. The timer includes checked block decoding into preallocated memory. It excludes file I/O, encoding, allocation and output comparison. Packed sizes include codec headers and exclude application-level indices, stream envelopes and cache length prefixes. The two LZPB configurations decode the same blocks. Results depend on the CPU, compiler and data.

On the combined workload Batch32 decoded 1.49% faster than Batch8. It led on 12 of 21 files and 5 of 11 pooled rounds. The difference is small and varies by input. Batch8 remains configurable. Against LZ4 HC12 the default produced 2.61% fewer bytes and decoded 16.17% faster. Against ZXC level 7 it used 7.76% more bytes and decoded 47.39% faster. See the [per-file and per-round counts](results/v11.1/comparison.csv).

### Additional inputs

The six mixed inputs are a Perl executable, SQLite, a TrueType font, a PROJ database, documentation and MIME XML. The three 3840 × 2160 BC7 Mode 6 textures contain two upscaled images and a procedural terrain sample. The lossless test begins with BC7 bytes, excluding DDS headers and mipmaps.

| Codec | Six mixed, MB/s | Six mixed, packed B | BC7, MB/s | BC7, packed B |
|---|---:|---:|---:|---:|
| **LZPB Balanced, Batch32** | 3,871 | 5,717,922 | 6,018 | 14,743,708 |
| LZPB Balanced, Batch8 | 3,944 | 5,717,922 | 5,658 | 14,743,708 |
| LZ4-fast1 | 3,768 | 7,388,373 | 4,892 | 18,050,140 |
| LZ4-HC12 | 3,954 | 6,002,080 | 4,271 | 14,784,230 |
| ZXC-1 | 8,743 | 9,602,421 | 14,607 | 19,830,258 |
| ZXC-3 | 5,413 | 7,627,344 | 10,951 | 18,685,920 |
| ZXC-5 | 5,140 | 6,454,830 | 4,877 | 15,606,750 |
| ZXC-6 | 4,082 | 6,095,294 | 4,744 | 15,310,499 |
| ZXC-7 | 3,089 | 5,530,452 | 2,788 | 14,152,525 |
| Zstd-1 | 1,232 | 5,441,828 | 1,139 | 15,289,745 |
| Zstd-3 | 1,163 | 5,022,790 | 1,016 | 14,007,338 |
| Zstd-19 | 996 | 4,241,316 | 825 | 13,073,438 |

[Summary](results/v11.1/summary.csv) · [Individual files](results/v11.1/by-file.csv) · [Direct comparisons](results/v11.1/comparison.csv) · [All samples](results/v11.1/timing.csv) · [Inputs and hashes](results/v11.1/manifest.csv)

## Block API

```cpp
#include <lzpb.hpp>

bool round_trip(lzpb::view source) {
    auto packed = lzpb::compress<lzpb::level::balanced>(source);
    lzpb::bytes output(source.size());
    return !packed.empty() && lzpb::decompress(packed, output)
        && std::ranges::equal(source, output);
}
```

The default chunk size is 256 KiB and the maximum is 2 MiB. A block stores its mode and payload. The caller supplies the exact decoded size. Input and output must use disjoint storage. Discard output on a failed decode. The bound is `compress_bound(n) == n + 1` for supported sizes, otherwise zero. Empty input produces a one-byte RAW block. External integrity protection is needed to detect arbitrary byte changes.

| Encoder level | Selection policy |
|---|---|
| `ultra_fast` | One hash probe with adaptive skipping |
| `fast` | Shallow match search and specialized data modes |
| `balanced` | Prior candidates, pair tables and cost-aware parsing |
| `dense` | Includes Balanced and considers shorter distances and denser parses |
| `selective` | Uses entropy coding only for sections with high expected savings |
| `ultra_dense` | Includes Dense, additional long matches and a Huffman candidate |

For the default decode goal the encoder ensures Dense is no larger than Balanced, and UltraDense is no larger than Dense. Selective is bounded by Balanced independently. Speed goals compare to the selected level, with a default ceiling of 15% overhead for `fast` and 50% for `ultra_fast`. The latter may choose RAW and can mostly measure copying on some files. These are preferences for the encoder and do not guarantee a particular decode speed.

```cpp
auto fast = lzpb::compress<lzpb::level::balanced, lzpb::decode_goal::fast>(source);
auto small = lzpb::compress<lzpb::level::ultra_dense>(source);
auto limited = lzpb::compress<lzpb::level::balanced, lzpb::decode_goal::ultra_fast, 5>(source);
auto legacy = lzpb::compress_legacy<lzpb::level::balanced>(source);
```

## Compatibility and memory

The block decoder reads previous modes. Block tags 240 through 244 require LZPB 0.11.0 or later. The current archive writer emits TEC version 3 and the stream writer emits LZPS version 2. Readers accept TEC versions 1 to 3 and LZPS versions 1 and 2. The supplied 0.10.2 decoder and containers are used in compatibility tests. To write raw blocks for that older decoder, use `compress_legacy`. The current container writers always use their new version headers.

Decoding does not allocate on the heap. The 7-bit paired path can use a 64 KiB local buffer, and entropy decoding can use a 256 KiB local buffer plus lookup tables and other stack frames. Check stack budgets for worker threads. The [0.11.0 stack measurements](results/v11/stack-usage.txt) are historical. The [0.11.1 vectorization report](results/v11.1/vectorization.txt) covers the default decoder. Compression allocates and explores multiple parses. These tests target decode speed and stored size.

## Sequential streaming

For files, network streams or custom I/O, `stream_writer<Level, ChunkSize>` and `stream_reader<BatchSize>` accept compile-time typed read/write callbacks. There are no virtual interfaces, no retained decoded history, and no global index. The writer emits a header, independent chunks and a terminator. The reader needs one reusable compressed-input span and one output span. RAW chunks can be read directly into the output without the compressed-input buffer.

```cpp
#include <lzpb.hpp>
#include <fstream>
#include <iostream>

bool decode_file(std::istream& input, std::ostream& output) {
    constexpr auto chunk = lzpb::default_chunk_size;
    lzpb::bytes scratch(lzpb::compress_bound(chunk));
    lzpb::bytes decoded(chunk);
    auto read = [&](lzpb::output dst) {
        return bool(input.read(reinterpret_cast<char*>(dst.data()),
                               static_cast<std::streamsize>(dst.size())));
    };
    lzpb::stream_reader<> reader;
    if (reader.begin(read) != lzpb::stream_status::ok) return false;
    for (;;) {
        auto r = reader.next(read, scratch, decoded);
        if (r.status == lzpb::stream_status::end) return true;
        if (!r) return false;
        if (!output.write(reinterpret_cast<const char*>(decoded.data()),
                          static_cast<std::streamsize>(r.size))) return false;
    }
}
```

This example assumes the producer uses chunks at most 256 KiB. For arbitrary valid streams allocate up to `max_chunk_size`, or resize upon `need_input_buffer`/`need_output_buffer` and retry. A callback transfers exactly the supplied span or returns false. Partial or failed transfers are terminal. The linear format uses an 8-byte magic, followed by 8-byte little-endian `{compressed_size, raw_size}` headers and compressed payloads. A zero/zero header ends the stream. It does not require seeking. Each payload is an independent block.

The writer accepts complete chunks.

```cpp
lzpb::stream_writer<lzpb::level::balanced, 256 * 1024> writer;
// write: bool(lzpb::view), transfers the entire span
if (!writer.begin(write)) return false;
for (auto chunk : chunks)
    if (!writer.push(chunk, write)) return false;
return writer.finish(write);
```

## Random access and memory mapping

```cpp
#include <lzpb.hpp>

bool first_chunk(lzpb::view source, lzpb::bytes& destination) {
    auto archive = lzpb::pack(source);
    auto mapped = lzpb::archive_view::open(archive);
    if (!mapped) return false;
    auto info = mapped->info(0);
    if (!info) return false;
    destination.resize(info->raw_size);
    return mapped->decode(0, destination);
}
```

`lzpb::archive_cursor<> cursor(*mapped)` reads consecutive chunks with `cursor.next(destination)`. Keep both the archive and the view alive during iteration.

`archive_index::open(header_and_table, file_size)` allows random access using a `read_at(offset, span)` callback without mapping the whole file. Keep the table alive and immutable. `archive_view` validates the complete table once, then exposes independent payload spans via `compressed_chunk(i)`. A caller-owned thread pool can decode different chunks in parallel into disjoint destinations. The library does not create worker threads. The linear stream requires no index, but random access requires one. Independent chunks are the minimum unit of decoding. Arbitrary byte ranges within a chunk require decoding from its beginning.

## Verification

The Release test suite passed all 12 tests in [Batch32 with native optimization](results/v11.1/ctest-native32.txt) and in [Batch8 without native targeting](results/v11.1/ctest-portable8.txt). The separate [ASan and UBSan run](results/v11.1/sanitizers.txt) covered unpacking, paired blocks, entropy coding, malformed input and compatibility. The unpacking regression test covers 161 lengths, every tail size, prefilled output memory and truncated blocks.

The release was tested on Linux with GCC 14.2.0. Windows, MinGW GCC 16.2 and ARM have not been verified in this run.

For older format notes, additional profiles and earlier measurements, see [0.11.0](README-v0.11.0.md), [0.10.2](README-v0.10.2.md) and [research notes](RESEARCH.md).
