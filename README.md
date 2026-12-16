# LZPB 0.11.0

**Lempel-Ziv Pareto Batch** is a header-only C++ lossless codec for independent blocks, indexed archives and sequential reads. It targets data packed offline and read many times. The default profile is Balanced with Batch8. The batch size is a compile-time choice and does not change the stored bytes.

[Block API](#block-api) · [Sequential streaming](#sequential-streaming) · [Build](#build) · [Reproduce measurements](bench/v11/README.md) · [All results](results/v11/summary.csv)

## What changed

* An 8-bit command encodes a pair of literal and match lengths. The encoder evaluates 12 fixed tables for regular offsets. Dense levels can use another six with one-byte offsets for selected distances. Tables are generated at compile time. Unused symbols can represent frequent length pairs that would otherwise need extra bytes.
* Commands, distances, extensions and literals occupy separate regions. The encoder chooses a 16, 32 or 64 byte match copy width for each paired block. The decoder checks availability of input and output before grouped copies. Overlapping matches, escapes and tails have checked fallback paths. It needs no external padding.
* Balanced evaluates four forward parses with different costs for tokens, literals and fallback work in addition to the prior encoder. It rejects any representation larger than the prior Balanced block. Eligible literal runs containing only 7-bit bytes can save one byte per eight literals.
* Selective and UltraDense can code the commands, high offset bytes and literals independently with canonical Huffman codes of at most 11 bits. Four interleaved streams share a lookup table. Selective requires savings above 17% of the symbol count plus 50 bytes per coded section, relative to the existing representation. This heuristic was chosen on Silesia. UltraDense also checks deeper LZ parses.
* The decoder uses standard C++ templates, spans, bit operations, fixed-size copies and standard algorithms. The compiler selects instructions. No handwritten SIMD, assembly or ISA-specific LZPB implementation is required.

## Measurements

One pinned logical CPU on a Linux x86-64 VM with AMD EPYC 9V74, GCC 14.2.0, `-std=c++2c -O3 -march=native -DNDEBUG`. LZ4 1.10.0, ZXC 1.1.0 and Zstandard 1.5.7. Each case ran in 11 shuffled rounds, at least 15 ms per sample. All outputs were checked byte for byte. Higher MB/s and fewer packed bytes are better. Results are hardware and input dependent.

Throughput is original bytes divided by the sum of median per-file decoding times. Sizes count codec payloads including internal headers. The timer excludes disk I/O, encoding, validation of byte equality, and output buffer allocation. Timing covers independent checked block calls. Indexed and stream metadata are excluded from sizes.

### Silesia and the combined workload

The 12 Silesia files total 211,938,580 bytes in 815 blocks of up to 256 KiB. All 21 contains these files, six other files and three BC7 textures, for 256,556,010 bytes in 989 blocks. The combined result is weighted by bytes and mostly reflects Silesia.

| Codec | Silesia MB/s | Packed B | All 21 MB/s | Packed B |
|---|---:|---:|---:|---:|
| LZPB 0.10.2 | 2,975 | 79,473,728 | 3,067 | 100,137,820 |
| **LZPB Balanced (8)** | 4,090 | 76,931,122 | 4,202 | 97,392,752 |
| **LZPB Balanced (32)** | 4,232 | 76,931,122 | 4,366 | 97,392,752 |
| LZPB GoalFast | 4,109 | 77,349,874 | 4,223 | 97,811,504 |
| LZPB GoalUltra | 4,396 | 89,342,467 | 4,679 | 115,965,635 |
| LZPB Dense | 3,158 | 75,756,476 | 3,260 | 96,041,679 |
| LZPB Selective | 2,471 | 70,370,402 | 2,597 | 90,083,707 |
| LZPB UltraDense | 1,780 | 67,424,160 | 1,742 | 86,193,811 |
| LZ4-fast1 | 3,923 | 101,587,975 | 4,001 | 127,026,488 |
| LZ4-HC12 | 3,793 | 79,219,005 | 3,873 | 100,005,315 |
| ZXC-1 | 7,685 | 130,380,364 | 8,154 | 159,813,043 |
| ZXC-3 | 5,162 | 99,485,776 | 5,479 | 125,799,040 |
| ZXC-5 | 4,515 | 85,580,316 | 4,619 | 107,641,896 |
| ZXC-6 | 3,998 | 77,472,678 | 4,095 | 98,878,471 |
| ZXC-7 | 3,051 | 70,697,362 | 3,039 | 90,380,339 |
| ZXC-7-F25 | 3,505 | 74,156,923 | 3,479 | 94,517,701 |
| Zstd-1 | 1,265 | 73,332,573 | 1,259 | 94,064,146 |
| Zstd-3 | 1,074 | 69,675,730 | 1,081 | 88,705,858 |
| Zstd-19 | 968 | 60,351,589 | 967 | 77,666,343 |

On Silesia the final Balanced (32) speed and size changes relative to LZ4-fast1 were +7.87% and -24.27%. The respective changes versus ZXC-6 were +5.83% and -0.70%. Against ZXC-7 they were +38.72% and +8.82%. A pooled result may hide losses on individual files. See [per-file medians](results/v11/by-file.csv) and [rounds](results/v11/rounds.csv).

### Separate controls

The six extra inputs are Perl, SQLite, a TrueType font, a PROJ database, documentation and MIME XML. BC7 covers three independent 3840 × 2160 Mode 6 textures, two upscaled and one procedural, without DDS headers or mipmaps. Lossless reconstruction concerns the encoded BC7 bytes. TAR uses 512 KiB chunks on the same Silesia files with archive headers and padding. It is reported separately because the file boundaries also change.

| Codec | Other MB/s | Packed B | BC7 MB/s | Packed B | TAR MB/s | Packed B |
|---|---:|---:|---:|---:|---:|---:|
| LZPB 0.10.2 | 2,784 | 5,845,430 | 4,667 | 14,818,662 | 3,047 | 78,541,995 |
| **LZPB Balanced (8)** | 3,894 | 5,717,922 | 5,960 | 14,743,708 | 4,086 | 76,076,587 |
| **LZPB Balanced (32)** | 4,113 | 5,717,922 | 6,413 | 14,743,708 | 4,333 | 76,076,587 |
| LZPB GoalFast | 3,915 | 5,717,922 | 6,011 | 14,743,708 | 4,012 | 76,490,221 |
| LZPB GoalUltra | 4,664 | 7,365,995 | 10,405 | 19,257,173 | 4,457 | 89,749,453 |
| LZPB Dense | 2,982 | 5,586,553 | 5,001 | 14,698,650 | 3,264 | 74,923,381 |
| LZPB Selective | 2,933 | 5,389,816 | 3,962 | 14,323,489 | 2,513 | 69,651,945 |
| LZPB UltraDense | 2,008 | 5,098,952 | 1,354 | 13,670,699 | 2,050 | 67,852,477 |
| LZ4-fast1 | 3,739 | 7,388,373 | 5,171 | 18,050,140 | 3,942 | 101,234,293 |
| LZ4-HC12 | 4,009 | 6,002,080 | 4,571 | 14,784,230 | 3,724 | 78,234,943 |
| ZXC-1 | 8,833 | 9,602,421 | 15,065 | 19,830,258 | 7,275 | 130,896,255 |
| ZXC-3 | 5,386 | 7,627,344 | 11,856 | 18,685,920 | 4,957 | 97,928,109 |
| ZXC-5 | 5,207 | 6,454,830 | 5,169 | 15,606,750 | 4,513 | 84,774,616 |
| ZXC-6 | 4,273 | 6,095,294 | 4,951 | 15,310,499 | 4,099 | 76,724,262 |
| ZXC-7 | 3,072 | 5,530,452 | 2,921 | 14,152,525 | 3,262 | 70,060,638 |
| ZXC-7-F25 | 3,673 | 5,991,549 | 3,150 | 14,369,229 | 3,473 | 73,550,338 |
| Zstd-1 | 1,293 | 5,441,828 | 1,183 | 15,289,745 | 1,354 | 73,919,247 |
| Zstd-3 | 1,211 | 5,022,790 | 1,053 | 14,007,338 | 1,177 | 68,232,365 |
| Zstd-19 | 1,082 | 4,241,316 | 883 | 13,073,438 | 995 | 58,637,053 |

### Batch sensitivity

All speeds below use the exact same Balanced bytes within each column. Values are decimal MB/s. A batch groups token handling under shared bounds checks. Each match can still depend on output from earlier commands. Zero disables grouping. The number of groups is unrelated to CPU vector register width.

| Batch | Silesia | TAR | Other | BC7 | All 21 |
|---:|---:|---:|---:|---:|---:|
| 0 | 3,351 | 3,419 | 3,532 | 4,184 | 3,431 |
| 4 | 3,857 | 3,774 | 4,023 | 5,507 | 3,985 |
| 8 | 4,090 | 4,086 | 3,894 | 5,960 | 4,202 |
| 16 | 4,212 | 4,079 | 4,033 | 6,247 | 4,335 |
| 32 | 4,232 | 4,333 | 4,113 | 6,413 | 4,366 |

### Repeatability and the GoalFast correction

Two runs used different shuffle seeds. Between them only GoalFast changed its choice of representation. All other cases retained the same input and packed bytes. The first GoalFast heuristic could increase both the number of packed bytes and the time needed to decode. The shipped Balanced + fast goal retains the Balanced block unless RAW fits its per-block budget. The main tables report the second run. [First run](results/v11/first-run/summary.csv) · [Final samples](results/v11/timing.csv) · [Block modes](results/v11/modes.csv)

| Silesia 256 KiB | First MB/s | Final MB/s | First B | Final B |
|---|---:|---:|---:|---:|
| **LZPB Balanced (8)** | 4,235 | 4,090 | 76,931,122 | 76,931,122 |
| Batch16 | 4,354 | 4,212 | 76,931,122 | 76,931,122 |
| **LZPB Balanced (32)** | 4,388 | 4,232 | 76,931,122 | 76,931,122 |
| LZPB GoalFast | 3,985 | 4,109 | 82,346,663 | 77,349,874 |
| ZXC-6 | 4,176 | 3,998 | 77,472,678 | 77,472,678 |
| ZXC-7 | 3,208 | 3,051 | 70,697,362 | 70,697,362 |
| LZ4-HC12 | 3,902 | 3,793 | 79,219,005 | 79,219,005 |
| LZ4-fast1 | 3,952 | 3,923 | 101,587,975 | 101,587,975 |

## Block API

```cpp
#include <lzpb.hpp>

bool round_trip(lzpb::view source) {
    auto packed = lzpb::compress<lzpb::level::balanced>(source);
    lzpb::bytes output(source.size());
    return !packed.empty() && lzpb::decompress<32>(packed, output)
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

The block decoder reads previous modes. New block tags 240 through 244 require this decoder. The current archive writer emits TEC version 3 and the stream writer emits LZPS version 2. Readers accept TEC versions 1 to 3 and LZPS versions 1 and 2. The supplied 0.10.2 decoder and containers are used in compatibility tests. To write raw blocks for that older decoder, use `compress_legacy`. The current container writers always use their new version headers.

Decoding does not allocate on the heap. The 7-bit paired path can use a 64 KiB local buffer, and entropy decoding can use a 256 KiB local buffer plus lookup tables and other stack frames. Check stack budgets for worker threads. See [GCC stack measurements](results/v11/stack-usage.txt) and the [vectorization report](results/v11/auto-vectorization.txt). Compression allocates and explores multiple parses. These tests target decode speed and stored size.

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

`archive_index::open(header_and_table, file_size)` allows random access using a `read_at(offset, span)` callback without mapping the whole file. Keep the table alive and immutable. `archive_view` validates the complete table once, then exposes independent payload spans via `compressed_chunk(i)`. A caller-owned thread pool can decode different chunks in parallel into disjoint destinations. The library does not create worker threads. The linear stream requires no index, but random access requires one. Independent chunks are the minimum unit of decoding. Arbitrary byte ranges within a chunk require decoding from its beginning.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DTE_NATIVE=ON -DLZPB_BATCH_SIZE=8
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Use CMake target `lzpb::lzpb`. Include `<lzpb.hpp>` and use namespace `lzpb`. Old `te::compression`/`te::lzpb` aliases remain only for source compatibility. `TE_NATIVE=ON` lets GCC/Clang target the host using `-march=native`. It is OFF by default for portable distribution. Use consistent compile flags across translation units. `TE_CXX_STANDARD=26` is the default, with 23 available for older toolchains. C++26 is not a requirement for using the core algorithms. No unsupported C++26 features are emulated. No ISA-specific code paths exist in the library.

Choose a compile-time group size from 0 to 128. Set `LZPB_BATCH_SIZE` consistently in all translation units, or pass an explicit size to `decompress<N>`, `archive_cursor<N>` and `stream_reader<N>`.

## Verification

The Release build passed 11 CTest targets. ASan and UBSan covered the new pair tables, entropy sections, malformed inputs and compatibility tests. See [test logs](results/v11/tests.txt) and [benchmark verification](results/v11/verify.log). Windows, GCC 16.2, ARM and GPU throughput were not measured.

The [previous README](README-v0.10.2.md) and [research notes](RESEARCH.md) document earlier experiments. Use the current benchmark directory for 0.11.0.
