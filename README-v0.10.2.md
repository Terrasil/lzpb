# LZPB

**Lempel-Ziv Pareto Batch** — header-only, cross-platform lossless compression for independent chunks, sequential streaming and random access. Version 0.10.2.

## v0.10.2: decoder parameter audit

The production decoder and balanced encoding retain the v0.10.1 behavior. The compact escape value, literal limit, copy width, match limit and minimum distance are now shared compile-time constants. The speed-oriented encoder work estimate now recognizes the 14-byte batch literal limit (previously 8); this is a heuristic correction, not a measured improvement for `fast` or `ultra_fast`. The single-token fallback and default Batch8 remain unchanged. No wire-format change, intrinsics, extra scratch space, or external padding.

Two parameter sweeps compared Batch sizes 2–32, actual match lengths 12–18, match copies 16–32 bytes, distance thresholds 8–24, and an expanded fallback. The first BC7 run favored Batch12 (2991 MB/s) over Batch8 (2552 MB/s). A repeated, CPU-pinned sweep favored Batch8 (3378 versus 3138 MB/s), so the evidence does not justify changing the default. The best real-file candidate with an expanded fallback and 18-byte matches measured 2653 MB/s versus 2567 for baseline but was slower on BC7 (3187 versus 3378). The experimental layout sweep re-encoded the same phrases with 2+6, 3+5, 4+4, 5+3, and 6+2 token bit splits. None improved over the current layout on the sampled corpus. These alternative layouts are benchmark-only, not valid production wire formats.

### Repeated comparison (v0.10.1 decoder, retained in v0.10.2)

GCC 14.2, `-std=c++2c -O3 -march=native`, CPU 2, one thread, independent 256 KiB chunks, seven rotated measurements of at least 25 ms per case. Three full Mode-6 BC7 UHD images, plus the complete local `/usr/bin/bash`, `/usr/bin/git` and GPL-3 license file. Each case verifies exact output before and after timing. Throughput is total bytes divided by summed median decode times; size includes codec block payloads only. The new speed-goal heuristic is not used by the balanced encoder in this benchmark.

| Codec | BC7 MB/s | BC7 size | Real MB/s | Real size |
|---|---:|---:|---:|---:|
| LZPB Balanced | 3378 | 59.553% | 2567 | 55.751% |
| LZ4 | 3175 | 72.539% | 2465 | 68.719% |
| LZ4HC12 | 3055 | 59.415% | 2447 | 55.543% |
| ZXC3 | 5958 | 75.095% | 4187 | 72.109% |
| ZXC7 | 2082 | 56.876% | 2106 | 52.506% |
| Zstd1 | 686 | 61.446% | 644 | 54.555% |
| Zstd19 | 603 | 52.539% | 481 | 44.317% |

LZPB leads LZ4, LZ4 HC12 and ZXC7 in aggregate throughput in this repeated run, but not on every file. HC12 and ZXC7 compress slightly more. ZXC3 is faster but has a larger compressed size and stores many BC7 blocks raw. These are warm-memory virtualized-host measurements, not disk or GPU streaming. The first sweep suffered substantial variance and an interrupted CSV snapshot; only complete BC7 rows from that sweep are retained. The second sweep includes all six datasets and 78 cases. The layout study uses up to the first 1 MiB per file, the same phrases and 36 cases. Experimental variants passed byte equality on their measured inputs, but have not all undergone sanitizer or fuzz testing. The layout study does not optimize the parse for each layout. Match search cap, early-stop threshold, chunk sizes and full alternate-ISA measurements remain future experiments.

Reproduce: compile `bench/tuning/finalists.cpp` or `study.cpp` with `-std=c++2c -O3 -march=native -Iinclude -I/path/to/zxc/include` and link `libzxc`, LZ4 and Zstd; pass the three BC7 files and three local input files. Compile `split.cpp` with the same C++ flags and `-Iinclude` only. Results: `results/tuning-finalists.csv`, `tuning-summary.csv`, `tuning-first.csv`, `tuning-layout.csv`. The speed comparison uses the pre-refactor v0.10.1 header with identical balanced behavior; no claim is made that the refactor itself increases throughput.

## v0.10.1: BC7 literal fast path and decoder study

The active decoder retains Batch8 and the wire format but accepts inline literal lengths up to 14 bytes and uses bounded 16-byte literal copies inside the batch. No architecture-specific source, new allocations or external padding is required. The former 8-byte literal limit excluded many common BC7 tokens. The single-token fallback and compressor remain unchanged. All eight CTest suites pass (`results/ctest-v101.txt`).

### BC7 literal sweep (v0.10.1)

Three 3840 × 2160 images encoded by a Mode 6-only BC7 encoder, 8,294,400 bytes each; independent 256 KiB chunks, balanced encoder, Batch8, one thread pinned to CPU 2, virtualized Intel Xeon Platinum 8573C, GCC 14.2, `-std=c++2c -O3 -march=native`. Seven rotated timed repetitions per image/decoder; aggregation is total output bytes divided by summed median decode times. All 19 LZPB variants decode identical compressed blocks. All 23 codec/variant cases pass byte-for-byte equality checks before and after timing on each image. No disk I/O, GPU uploads, or archive overhead measured. LZ4 and ZXC use their safe decoders. Wider literal limits remain experiments, not part of the production decoder.

| Decoder | Brick MB/s | Photo MB/s | Terrain MB/s | Aggregate MB/s | Size |
|---|---:|---:|---:|---:|---:|
| current14 | 2673 | 3779 | 5169 | 3605 | 59.553% |
| L4W8 | 1938 | 1115 | 1337 | 1389 | 59.553% |
| L8W8 | 2368 | 1480 | 1535 | 1715 | 59.553% |
| L8W16 | 2166 | 1490 | 1704 | 1744 | 59.553% |
| L12W16 | 2500 | 2780 | 3749 | 2922 | 59.553% |
| L14W16 | 2601 | 3838 | 5286 | 3596 | 59.553% |
| L14W32 | 2490 | 3629 | 4857 | 3398 | 59.553% |
| L14W64 | 2574 | 3359 | 4337 | 3272 | 59.553% |
| L15W16 | 2563 | 3449 | 4243 | 3276 | 59.553% |
| L16W16 | 2384 | 3308 | 4589 | 3193 | 59.553% |
| L20W32 | 2410 | 3290 | 4583 | 3202 | 59.553% |
| L24W32 | 2500 | 3182 | 4186 | 3147 | 59.553% |
| L32W32 | 2482 | 3511 | 4771 | 3343 | 59.553% |
| L48W64 | 2344 | 3471 | 4755 | 3243 | 59.553% |
| L64W64 | 2531 | 3382 | 4287 | 3246 | 59.553% |
| L24W32hybrid | 2412 | 3287 | 4309 | 3155 | 59.553% |
| L32W32hybrid | 2342 | 3454 | 4912 | 3261 | 59.553% |
| L48W64hybrid | 2496 | 3612 | 5128 | 3439 | 59.553% |
| L64W64hybrid | 2566 | 3662 | 4971 | 3473 | 59.553% |
| LZ4 | 2693 | 4250 | 3381 | 3324 | 72.539% |
| LZ4HC12 | 2679 | 2876 | 3636 | 3012 | 59.415% |
| ZXC7 | 2264 | 1799 | 2171 | 2058 | 56.876% |
| ZXC3 | 2972 | 10515 | 10652 | 5709 | 75.095% |

`L14W32` means a 14-byte literal limit with 32-byte fixed copies. Hybrid variants use 16-byte copies for literals up to 14 bytes and the wider copy for longer ones. Limits above 14 require handling the length extension in compact LZ. No stable improvement from wider literals was established; keep the existing 14/16 configuration (`current14`). The new sweep tests the current14 baseline and an experimental generalized implementation (`L14W16`), whose guard arithmetic differs slightly. LZPB is faster in aggregate than LZ4, LZ4 HC12 and ZXC7 in this BC7 run, but not on every image. LZ4 HC12 and ZXC7 produce smaller files. ZXC3 stores many blocks raw. These results do not establish superiority on other corpora. Experimental variants were checked by roundtrip on these data, not separately fuzzed or sanitizer-certified. The benchmark uses a virtual machine; throughput variation is significant.

Reproduction: generate the BC7 samples with `bench/literal_study/generate_bc7.py` (Python with NumPy, Pillow and scikit-image). Then compile `bench/literal_study/study.cpp` with `-std=c++2c -O3 -march=native -Iinclude -I/path/to/zxc/include` and link to ZXC 1.1 and LZ4. Run with the three generated `.bc7` filenames. Experimental header `literal_variants.hpp` is included solely for benchmark reproduction. Raw results and token histograms are in `results/literal-study-*.csv` and `results/literal-study-stats.txt`. The earlier general-purpose benchmarks below are historical v0.10 and earlier, not measurements of the new decoder.

## Historical v0.10 benchmark and decoder changes

The active version retains the v0.9 encoder, profiles, wire format, and configurable Batch8. Two decoder changes survived the experiments: a shared immutable 2 KiB `consteval` lookup table for sparse group masks and a separate loop for complete frame-of-reference groups. No per-chunk scratch allocation, extra output padding, ISA-specific code, or alignment assumption has been added. `std::ranges::copy`, explicit fold-expression unrolling, and the smaller palette table were rejected after the combined experiment. PGO measurements of the first candidate did not justify enabling it by default.

Final benchmark: virtualized Intel Xeon Platinum 8573C, GCC 14.2, GNU C++26 mode, Release `-O3 -march=native`, CPU affinity 2, one thread, independent 256 KiB chunks, seven rotated measurements per dataset, eight datasets (three real Linux files and five synthetic datasets), 200 codec/dataset combinations, verified bitwise. MB/s uses decimal bytes; aggregation is total output bytes divided by summed median decode times. LZ4 1.10.0, ZXC 1.1 source supplied by the user, Zstd 1.5.7. ZXC uses its safe block API. Tables compare block payloads, not archive overhead or I/O. Other codecs use their normal optimized implementations.

| Codec | All decode MB/s | All size | Real decode MB/s | Real size |
|---|---:|---:|---:|---:|
| LZPB Ultra Fast | 1,953 | 65.836% | 1,832 | 64.022% |
| LZPB Fast | 2,855 | 57.507% | 1,848 | 69.288% |
| LZPB Balanced v0.10 | 4,098 | 49.978% | 3,105 | 53.189% |
| LZPB Dense | 1,798 | 49.630% | 1,017 | 52.446% |
| LZPB Ultra Dense | 1,843 | 49.619% | 1,046 | 52.422% |
| LZPB Balanced v0.9 | 3,971 | 49.978% | 3,244 | 53.189% |
| LZ4-fast1 | 3,529 | 65.247% | 3,216 | 64.388% |
| LZ4-fast4 | 3,822 | 68.542% | 3,326 | 71.080% |
| LZ4-fast16 | 5,373 | 74.119% | 6,405 | 80.704% |
| LZ4-HC3 | 2,874 | 56.693% | 2,697 | 54.662% |
| LZ4-HC9 | 3,105 | 55.120% | 2,714 | 53.049% |
| LZ4-HC12 | 3,019 | 54.929% | 2,742 | 52.876% |
| ZXC-1 | 9,996 | 76.876% | 9,850 | 85.128% |
| ZXC-2 | 7,628 | 71.625% | 6,025 | 74.298% |
| ZXC-3 | 7,018 | 66.512% | 6,027 | 68.852% |
| ZXC-4 | 5,881 | 61.047% | 4,240 | 57.794% |
| ZXC-5 | 6,317 | 59.532% | 4,584 | 56.648% |
| ZXC-6 | 5,828 | 53.051% | 4,404 | 54.589% |
| ZXC-7 | 3,760 | 50.071% | 2,617 | 50.207% |
| ZXC-7-F25 | 4,051 | 50.846% | 2,819 | 50.617% |
| Zstd-1 | 885 | 49.740% | 670 | 49.920% |
| Zstd-19 | 739 | 44.446% | 538 | 40.907% |

The separate paired decoder-only test (`results/paired-v09-v10-O3.csv`, nine alternating measurements per dataset, same precompressed blocks) measured 4,097 → 4,137 MB/s overall (+0.97%) and 3,218 → 3,165 MB/s on real files (−1.63%). Sparse data improved from 3,480 to 4,080 MB/s (+17.25%). The final competitor run gave +3.19% overall over v0.9, but −4.28% on real files. VM variance prevents declaring a general speedup. The size of balanced blocks is unchanged at 49.978%. LZPB is not faster than ZXC 1, and is slightly slower than LZ4 on the real subset of the final competitor run.

Reproduce the focused experiments with `g++ -std=c++2c -O3 -march=native bench/decoder_variants.cpp -o decoder_variants` (also `decoder_variants_extra.cpp`); `bench/compare_previous.cpp` requires `-Iinclude`. The PGO script is optional, GCC-specific and Linux-oriented; its saved measurements are for the first candidate, not the final release. See `results/decoder-variants.csv`, `results/decoder-variants-extra.csv`, `results/paired-v09-v10-ranges-candidate.csv`, `results/benchmark-v10-native-256.csv`, `results/summary-v10.csv`, and `results/gcc-vectorization-v10.txt`. Earlier results are historical, not current measurements.

All 8 final CTest suites pass. ASan+UBSan pass 1,548 portable decoder edge cases, including all 256 group-mask layouts with four different per-group mask patterns, checked on unaligned output and truncated payloads. Windows/GCC 16.2, other CPU architectures, actual game assets and cache-cold streaming remain untested. No production security audit.

## Design

- Standard C++26 build mode, portable templates, concepts, `constexpr`, `if constexpr`, spans and standard bit operations.
- No hand-written SIMD, intrinsics, inline assembly, compiler vector types or ISA-specific implementations. SIMD and other machine instructions are selected by the compiler and standard library.
- Pareto-style bounded match selection and configurable grouped decoding. The parser is heuristic, not an exact Pareto solver.
- Allocation-free decoding directly into caller-provided memory, no external dictionary or history across chunks. Compression allocates; the palette decoder uses a fixed 1 KiB local lookup table.
- Default chunk 256 KiB; maximum 2 MiB. No external runtime dependencies for the codec.
- Independent blocks, linear streams without an index, and indexed archives for O(1) chunk lookup after validation.

## Block API

```cpp
#include <lzpb.hpp>

auto compressed = lzpb::compress<lzpb::level::balanced>(source);
bool ok = lzpb::decompress<8>(compressed, destination);
```

`source` is a `lzpb::view` (`std::span<const uint8_t>`); `destination` is a `lzpb::output` (`std::span<uint8_t>`) of exactly the original length. Input and output must not overlap. On failure discard the current output. `compress_bound(n)` is `n+1` for supported sizes, otherwise zero. Empty input has a one-byte RAW representation. Compressed blocks have no checksum or authentication; applications must handle integrity separately.

## Compile-time configuration

`compress<Level>` selects the encoder level at compile time. `decompress<BatchSize>` selects the decoder group size at compile time, with no runtime selection of ISA or batch size. A runtime level overload is also available. Set `-DLZPB_BATCH_SIZE=8` in CMake or define `LZPB_BATCH_SIZE` consistently in all translation units before including the headers. Supported values: 0–128, default 8; zero disables grouped decoding. Batch does not change the stored representation or compression ratio.

Batch8 handles up to eight short fixed/compact LZ tokens after one shared bounds check. Each token still validates eligible lengths and distances where needed. It uses standard `std::memcpy` with fixed lengths; GCC chooses the instructions. No external padding is required. Tokens are reconstructed in order; the command and literal streams are consumed separately in forward order. The decoder may speculatively write within the output span beyond the current token, so consume output only on successful decode.

## Levels

| Level | Purpose |
|---|---|
| `ultra_fast` | Single hash probe and adaptive skipping |
| `fast` | Shallow search and adaptive modes |
| `balanced` | Pareto-style candidate search, recommended default |
| `dense` | More compact encoding choices |
| `ultra_dense` | Deeper search and extra match lengths |

All levels share the decoder and block format. Dense cannot be larger than balanced and ultra_dense cannot be larger than dense for the same input; fast levels have no per-block monotonicity guarantee.

## Independent compression and decode goals (v0.9)

The `level` parameter controls the existing encoder level. The new `decode_goal` parameter controls how the encoder ranks candidate representations for decoder throughput. It is not a decoder switch. The default `decode_goal::balanced` preserves the old encoding exactly. All goals use the same validated decoder, block format, independent chunks and configurable compile-time batch size.

```cpp
// Existing encoder, unchanged:
auto base = lzpb::compress<lzpb::level::balanced>(source);
// Favor cheap decoding with at most 15% extra compressed bytes:
auto fast = lzpb::compress<lzpb::level::balanced, lzpb::decode_goal::fast>(source);
// Spend more encoder effort while accepting at most 50% extra bytes:
auto ultra = lzpb::compress<lzpb::level::ultra_dense, lzpb::decode_goal::ultra_fast>(source);
// Custom growth budget, relative to the original encoder at that level:
auto strict = lzpb::compress<lzpb::level::balanced, lzpb::decode_goal::fast, 0>(source);
// Unchanged safe decoder:
bool ok = lzpb::decompress<8>(fast, destination);
```

The third argument is a percentage (0–1000), not percentage points of original size. The per-block output is also capped at `compress_bound(n)`. RAW can be selected when it fits the budget. The heuristic compares work estimates, not measured CPU cycles; profiles are experimental goals, not throughput guarantees. Speed goals may increase encoder work and may even slow decoding. They compare alternative greedy/Pareto parses (depending on encoder level) and penalize costly token shapes, extensions and overlapping copies. They use no architecture-specific instructions, runtime timing or decoder-side state. Lower encoder levels search fewer alternatives. Dense/ultra_dense remain compression levels rather than additional decode goals.

```cpp
lzpb::stream_writer<lzpb::level::balanced, 256 * 1024,
                    lzpb::decode_goal::fast, 5> writer;
auto archive = lzpb::pack<lzpb::level::balanced,
                          lzpb::decode_goal::fast, 5>(source);
```

### Historical v0.9 benchmark

Same virtualized Intel Xeon Platinum 8573C, GCC 14.2, C++26 mode, Release (`-O3 -march=native`), independent 256 KiB chunks, seven interleaved timing rounds and byte-weighted aggregation. Eight datasets, 34 codecs/variants per dataset, all checked bitwise. The first six datasets and the final two were measured in separate invocations after the original run timed out; the final two datasets were regenerated with the same seeded generator. Throughput is MB/s, size is percent of original. The default balanced goal remains recommended; the experimental fast goals do not consistently improve the trade-off.

| Encoder level | Decode goal | All MB/s | All size | Real MB/s | Real size |
|---|---|---:|---:|---:|---:|
| ultra_fast | balanced | 1,880 | 65.836% | 1,782 | 64.022% |
| ultra_fast | fast | 1,849 | 65.893% | 1,631 | 64.022% |
| ultra_fast | ultra_fast | 2,854 | 70.942% | 4,734 | 74.817% |
| fast | balanced | 2,759 | 57.507% | 1,831 | 69.288% |
| fast | fast | 2,639 | 58.230% | 1,830 | 69.288% |
| fast | ultra_fast | 4,569 | 62.531% | 4,993 | 78.485% |
| balanced | balanced | 4,073 | 49.978% | 3,158 | 53.189% |
| balanced | fast | 2,788 | 53.256% | 2,008 | 59.128% |
| balanced | ultra_fast | 3,999 | 60.640% | 3,807 | 74.917% |
| dense | balanced | 1,835 | 49.630% | 1,061 | 52.446% |
| dense | fast | 2,723 | 53.256% | 1,905 | 59.128% |
| dense | ultra_fast | 3,825 | 60.640% | 3,427 | 74.917% |
| ultra_dense | balanced | 1,735 | 49.619% | 995 | 52.422% |
| ultra_dense | fast | 2,408 | 52.278% | 1,621 | 57.037% |
| ultra_dense | ultra_fast | 3,967 | 60.640% | 3,691 | 74.917% |

| Reference codec | All MB/s | All size | Real MB/s | Real size |
|---|---:|---:|---:|---:|
| LZ4-fast1 | 3,660 | 65.247% | 3,289 | 64.388% |
| LZ4-fast4 | 3,795 | 68.542% | 3,354 | 71.080% |
| LZ4-fast16 | 5,507 | 74.119% | 6,913 | 80.704% |
| LZ4-HC12 | 2,986 | 54.929% | 2,640 | 52.876% |
| ZXC-1 | 9,661 | 76.876% | 9,527 | 85.128% |
| ZXC-2 | 7,812 | 71.625% | 6,271 | 74.298% |
| ZXC-3 | 6,701 | 66.512% | 5,430 | 68.852% |
| ZXC-4 | 5,194 | 61.047% | 3,899 | 57.794% |
| ZXC-5 | 5,746 | 59.532% | 4,060 | 56.648% |
| ZXC-6 | 5,330 | 53.051% | 3,915 | 54.589% |
| ZXC-7 | 3,764 | 50.071% | 2,686 | 50.207% |
| ZXC-7-F25 | 3,914 | 50.846% | 2,783 | 50.617% |
| Zstd-1 | 863 | 49.740% | 664 | 49.920% |
| Zstd-19 | 731 | 44.446% | 526 | 40.907% |

See `results/benchmark-profiles-256.csv` and `results/summary-profiles.csv`. All eight CTest suites pass, including the new profile tests (420 goal/level/budget cases with two batch sizes, plus stream and archive checks). No new sanitizer or Windows/GCC 16.2 run.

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
    lzpb::stream_reader<8> reader;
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

This example assumes the producer uses chunks at most 256 KiB. For arbitrary valid streams allocate up to `max_chunk_size`, or resize upon `need_input_buffer`/`need_output_buffer` and retry. A callback transfers exactly the supplied span or returns false. Partial or failed transfers are terminal. The linear format uses an 8-byte magic, followed by 8-byte little-endian `{compressed_size, raw_size}` headers and compressed payloads; a zero/zero header ends the stream. It does not require seeking. Each payload retains the previous block encoding. The new linear container is distinct from the existing indexed archive.

Writing:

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
auto archive = lzpb::pack(source, 256 * 1024);
auto mapped = lzpb::archive_view::open(archive);
if (mapped) {
    auto info = mapped->info(0);
    // With an output span of exactly info->raw_size bytes:
    // mapped->decode<8>(0, destination);
    lzpb::archive_cursor<8> cursor(*mapped);
    // cursor.next(destination) reads consecutive chunks, no payload copies.
}
```

`archive_index::open(header_and_table, file_size)` allows random access using a `read_at(offset, span)` callback without mapping the whole file. Keep the table alive and immutable. `archive_view` validates the complete table once, then exposes independent payload spans via `compressed_chunk(i)`. A caller-owned thread pool can decode different chunks in parallel into disjoint destinations. The library does not create worker threads. The linear stream requires no index, but random access requires one. Independent chunks are the minimum unit of decoding; arbitrary byte ranges within a chunk require decoding from its beginning.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DTE_NATIVE=ON -DLZPB_BATCH_SIZE=8
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Use CMake target `lzpb::lzpb`. Include `<lzpb.hpp>` and use namespace `lzpb`. Old `te::compression`/`te::lzpb` aliases remain only for source compatibility. `TE_NATIVE=ON` lets GCC/Clang target the host using `-march=native`; it is OFF by default for portable distribution. Use consistent compile flags across translation units. `TE_CXX_STANDARD=26` is the default, with 23 available for older toolchains. C++26 is not a requirement for using the core algorithms; no unsupported C++26 features are emulated. No ISA-specific code paths exist in the library.

## Historical v0.8 benchmark

Single-thread, independent 256 KiB blocks, Intel Xeon Platinum 8573C (virtualized), GCC 14.2, `-O3 -march=native`, C++26 mode. LZPB uses standard C++ only; LZ4 1.10.0, Zstd 1.5.7 and ZXC 1.1.0 use their supplied implementations. LZ4 and ZXC use safe block decoding. Seven interleaved timing rounds per dataset; median per dataset followed by byte-weighted aggregation. Output verified bitwise. Ratios exclude archive metadata. New measurements on v0.8, not estimates.

The encoder and stored format are unchanged. v0.8 specializes all 33 integer widths at compile time, uses independent shifts for small widths, and copies contiguous periodic-template runs in bulk. Palette decoding combines four lookup results in a single portable word store. No SIMD intrinsics, ISA-specific branches or assembler. Sparse decoding retains the previous implementation because alternatives did not consistently improve it.

### All eight datasets (three real, five synthetic)

| Codec | Decode MB/s (higher is better) | Size (lower is better) |
|---|---:|---:|
| LZPB ultra-fast | 1,961 | 65.836% |
| LZPB fast | 2,716 | 57.507% |
| LZPB balanced | 4,065 | 49.978% |
| LZPB dense | 1,928 | 49.630% |
| LZPB ultra-dense | 1,875 | 49.619% |
| LZ4-fast1 | 3,508 | 65.247% |
| LZ4-fast4 | 3,637 | 68.542% |
| LZ4-fast16 | 5,289 | 74.119% |
| LZ4-HC3 | 2,913 | 56.693% |
| LZ4-HC9 | 3,078 | 55.120% |
| LZ4-HC12 | 3,047 | 54.929% |
| Zstd-1 | 894 | 49.740% |
| Zstd-19 | 681 | 44.446% |
| ZXC-1 | 9,945 | 76.876% |
| ZXC-2 | 7,173 | 71.625% |
| ZXC-3 | 6,996 | 66.512% |
| ZXC-4 | 5,774 | 61.047% |
| ZXC-5 | 6,239 | 59.532% |
| ZXC-6 | 5,840 | 53.051% |
| ZXC-7 | 3,689 | 50.071% |
| ZXC-7-F25 | 3,927 | 50.846% |

### Real data only (Bash, Git, license text)

| Codec | Decode MB/s (higher is better) | Size (lower is better) |
|---|---:|---:|
| LZPB ultra-fast | 1,802 | 64.022% |
| LZPB fast | 1,736 | 69.288% |
| LZPB balanced | 3,161 | 53.189% |
| LZPB dense | 1,112 | 52.446% |
| LZPB ultra-dense | 1,074 | 52.422% |
| LZ4-fast1 | 3,079 | 64.388% |
| LZ4-fast4 | 3,134 | 71.080% |
| LZ4-fast16 | 6,363 | 80.704% |
| LZ4-HC3 | 2,557 | 54.662% |
| LZ4-HC9 | 2,705 | 53.049% |
| LZ4-HC12 | 2,648 | 52.876% |
| Zstd-1 | 667 | 49.920% |
| Zstd-19 | 473 | 40.907% |
| ZXC-1 | 9,161 | 85.128% |
| ZXC-2 | 5,451 | 74.298% |
| ZXC-3 | 5,565 | 68.852% |
| ZXC-4 | 4,103 | 57.794% |
| ZXC-5 | 4,368 | 56.648% |
| ZXC-6 | 4,246 | 54.589% |
| ZXC-7 | 2,530 | 50.207% |
| ZXC-7-F25 | 2,622 | 50.617% |

The mixed-corpus balanced result exceeds LZ4 and ZXC 7 in decode speed and yields smaller payloads in this run. On real files, ZXC 7 still produces smaller payloads; ZXC 1 remains much faster. Synthetic results are not a substitute for game asset tests. The VM exhibits run-to-run variance. No claim of superiority on arbitrary data.

Reproduce with `-DTE_BUILD_BENCH=ON -DTE_BENCH_ZXC=ON -DZXC_INCLUDE=/path/to/zxc/include -DZXC_LIB=/path/to/libzxc.a`. LZ4, Zstd and zlib are benchmark-only dependencies; ZXC is not bundled. Run `te_bench` with optional filenames, or its default Linux corpus; set `LZPB_ALL_PROFILES=1` to include all encoder/decode-goal combinations; `TE_CHUNK=262144` sets the chunk size. See `results/benchmark-v08-native-256.csv` and `results/summary.csv` for details.

### GCC optimization study

`bench/compare_previous.cpp` compares v0.7 and v0.8 in the same process, decoding identical v0.7 blocks, alternating order and taking nine medians per dataset. Build with:

```sh
g++ -std=c++26 -O3 -march=native -Iinclude bench/compare_previous.cpp -o compare
./compare
```

For vectorization diagnostics add `-fopt-info-vec-optimized=vectorization.txt`. GCC reports vectorized 16-byte and 32-byte loops in the unpacker. An experimental `std::views::iota` version of its short loops did not improve the paired result reliably, so ordinary loops were retained. No assumption that ranges automatically vectorize a dependent LZ stream.

### Paired compiler profiles

| Profile | v0.7 decode MB/s | v0.8 decode MB/s | Change |
|---|---:|---:|---:|
| `-O3 -march=native` | 3,424 | 3,632 | +6.1% |
| Same, `-fno-tree-loop-vectorize -fno-tree-slp-vectorize` | 3,186 | 4,044 | +26.9% |
| Same O3, `-flto=auto -fipa-pta -funroll-loops` | 2,659 | 3,111 | +17.0% |

These separate runs use identical encoded blocks within each profile. VM variance is large; cross-profile throughput alone is not proof of an optimization benefit. The changes improve the periodic decoder independently of vectorization. Retain normal O3 as the baseline, and test deployment-specific options on physical hardware. See `results/paired-v07-v08-*.csv`, `results/experiment-ranges.csv`, `results/experiment-for-loop.csv` and `results/gcc-vectorization.txt`. The final O3 paired run improved total throughput by 6.1%, but regressed real-file throughput by 9.5% in that run; a preceding paired prototype run showed +18.5% total and +2.9% real-file throughput. The difference is not stable enough to claim a general real-file gain. Both versions decode identical payloads; the LZ token decoder itself was not changed.

## Verification and limitations

All seven CTest suites pass on v0.8 without manual ISA-specific source code (GCC 14.2, GNU C++26 mode, Release, native target): block roundtrips, archive random access/concurrency, forced modes, naming, configurable batch, and linear stream/partial I/O checks, plus 524 portable decoder edge cases. These 524 cases also pass with ASan and UBSan. No full C++26 conformance, Windows, GCC 16.2, ARM or RISC-V verification, real game asset benchmarking, or production security audit. The project is experimental. See `results/ctest-v08.txt` and `RESEARCH.md`.
