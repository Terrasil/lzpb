# LZPB 1.0.0

LZPB (Lempel-Ziv Pareto Batch) is a header-only C++ library for general-purpose lossless compression. It stores data in independent blocks so you can decode a stream one chunk at a time, read a single chunk from an archive or distribute chunks across your own workers.

The default configuration uses the **Balanced** encoder, **256 KiB chunks** and **32 commands per decoder batch**. LZPB has no third-party dependencies. It uses standard C++ and compiler auto-vectorization without handwritten SIMD or assembly.

[Benchmarks](#benchmarks) · [Integration](#integration) · [Blocks](#independent-blocks) · [Streaming](#sequential-streams) · [Random access](#indexed-archives) · [Tuning](#tuning)

## Benchmarks

LZPB Balanced compressed 256.56 MB to **97.39 MB** (37.96% of the original size) and decoded at **4,250 MB/s** on one thread. All codecs processed the same 21 files in independent 256 KiB blocks on an AMD EPYC 9V74.

| Codec | All 21, packed MB ↓ | All 21, MB/s ↑ | Silesia, packed MB ↓ | Silesia, MB/s ↑ |
|:---|---:|---:|---:|---:|
| **LZPB Balanced, Batch32** | **97.39** | **4,250** | **76.93** | **4,145** |
| LZPB Balanced, Batch8 | 97.39 | 4,188 | 76.93 | 4,087 |
| LZ4 fast (acceleration 1) | 127.03 | 3,740 | 101.59 | 3,637 |
| LZ4 HC 12 | 100.01 | 3,658 | 79.22 | 3,573 |
| ZXC 1 | 159.81 | 7,900 | 130.38 | 7,432 |
| ZXC 3 | 125.80 | 5,276 | 99.49 | 4,963 |
| ZXC 5 | 107.64 | 4,361 | 85.58 | 4,249 |
| ZXC 6 | 98.88 | 3,783 | 77.47 | 3,671 |
| ZXC 7 | 90.38 | 2,884 | 70.70 | 2,877 |
| Zstd 1 | 94.06 | 1,175 | 73.33 | 1,174 |
| Zstd 3 | 88.71 | 1,011 | 69.68 | 998 |
| Zstd 19 | 77.67 | 901 | 60.35 | 902 |

The full set includes all 12 Silesia files, six additional files and three BC7 textures. Silesia accounts for 82.6% of the input bytes. Speeds measure decompression. MB means 1,000,000 bytes.

### How the results compare

- **LZ4 and LZ4 HC.** LZPB decoded 13.6% faster than LZ4 fast and used 23.3% fewer bytes. Against LZ4 HC 12 it decoded 16.2% faster and used 2.6% fewer bytes. On 15 of the 21 files, LZPB both decoded faster and produced smaller output than HC 12.
- **ZXC.** LZPB decoded 12.3% faster than level 6 and used 1.5% fewer bytes. Compared with level 7 it decoded 47.4% faster and used 7.8% more bytes. Levels 1, 3 and 5 decoded faster than LZPB on the full set.
- **Zstandard.** LZPB delivered 3.62 times the throughput of Zstd 1 and used 3.5% more bytes. Zstd 19 produced the smallest total at 77.67 MB.

<details>
<summary><strong>Six additional files and three 4K BC7 textures</strong></summary>

The six additional files total 19.73 MB and cover a Perl executable, the SQLite shared library, a TrueType font, a PROJ database, Vim documentation and MIME XML. On this subset, LZ4 HC 12 and ZXC 6 decoded faster than LZPB. LZPB produced the smallest output of the three.

The BC7 set contains 24.88 MB of Mode 6 blocks. Two upscaled images and one procedural terrain sample each measure 3840 × 2160 pixels. The test restores the original BC7 bytes. It excludes DDS headers, mipmaps and conversion to pixels.

| Codec | Six files, packed MB ↓ | Six files, MB/s ↑ | BC7, packed MB ↓ | BC7, MB/s ↑ |
|:---|---:|---:|---:|---:|
| **LZPB Balanced, Batch32** | **5.72** | **3,871** | **14.74** | **6,018** |
| LZPB Balanced, Batch8 | 5.72 | 3,944 | 14.74 | 5,658 |
| LZ4 fast (acceleration 1) | 7.39 | 3,768 | 18.05 | 4,892 |
| LZ4 HC 12 | 6.00 | 3,954 | 14.78 | 4,271 |
| ZXC 1 | 9.60 | 8,743 | 19.83 | 14,607 |
| ZXC 3 | 7.63 | 5,413 | 18.69 | 10,951 |
| ZXC 5 | 6.45 | 5,140 | 15.61 | 4,877 |
| ZXC 6 | 6.10 | 4,082 | 15.31 | 4,744 |
| ZXC 7 | 5.53 | 3,089 | 14.15 | 2,788 |
| Zstd 1 | 5.44 | 1,232 | 15.29 | 1,139 |
| Zstd 3 | 5.02 | 1,163 | 14.01 | 1,016 |
| Zstd 19 | 4.24 | 996 | 13.07 | 825 |

</details>

<details>
<summary><strong>Results for each of the 21 files</strong></summary>

Each cell shows **packed MB / decode MB/s**. The first 12 rows are the Silesia corpus. LZPB uses Balanced with Batch32. LZ4 fast uses acceleration 1.

| Input | LZPB | LZ4 fast | LZ4 HC 12 | ZXC 6 | ZXC 7 | Zstd 1 |
|:---|---:|---:|---:|---:|---:|---:|
| dickens | 4.421 / 4,206 | 6.474 / 3,358 | 4.540 / 2,781 | 4.101 / 3,816 | 3.799 / 3,298 | 4.201 / 953 |
| mozilla | 22.120 / 3,633 | 26.536 / 3,121 | 22.320 / 3,625 | 22.829 / 3,537 | 21.108 / 2,537 | 19.989 / 1,055 |
| mr | 4.280 / 4,590 | 5.467 / 3,865 | 4.274 / 3,512 | 4.312 / 4,470 | 3.541 / 2,979 | 3.770 / 1,194 |
| nci | 3.357 / 5,848 | 5.642 / 4,945 | 3.801 / 5,331 | 3.405 / 4,892 | 3.116 / 4,420 | 3.001 / 1,856 |
| ooffice | 3.586 / 3,507 | 4.355 / 3,047 | 3.590 / 2,817 | 3.748 / 3,133 | 3.420 / 2,202 | 3.483 / 720 |
| osdb | 3.993 / 5,477 | 5.346 / 3,425 | 4.146 / 4,305 | 4.136 / 4,463 | 3.665 / 2,967 | 3.757 / 1,270 |
| reymont | 2.063 / 5,247 | 3.209 / 2,874 | 2.139 / 3,365 | 2.002 / 4,181 | 1.863 / 3,641 | 2.149 / 963 |
| samba | 5.974 / 3,813 | 7.806 / 3,545 | 6.280 / 3,982 | 6.003 / 3,889 | 5.656 / 3,201 | 5.617 / 1,453 |
| sao | 5.639 / 6,015 | 6.797 / 4,538 | 5.728 / 3,155 | 5.895 / 3,155 | 5.596 / 2,158 | 6.130 / 919 |
| webster | 13.541 / 3,463 | 20.304 / 3,347 | 14.317 / 2,950 | 12.915 / 2,911 | 12.085 / 2,630 | 13.692 / 1,099 |
| xml | 0.742 / 5,474 | 1.250 / 3,829 | 0.798 / 5,148 | 0.741 / 5,256 | 0.682 / 4,539 | 0.772 / 1,748 |
| x-ray | 7.215 / 4,194 | 8.404 / 12,011 | 7.286 / 2,761 | 7.388 / 3,303 | 6.166 / 1,937 | 6.772 / 1,076 |
| Perl executable | 1.564 / 3,020 | 2.001 / 2,753 | 1.590 / 3,537 | 1.655 / 3,480 | 1.492 / 2,577 | 1.581 / 910 |
| SQLite library | 0.912 / 4,249 | 1.110 / 3,595 | 0.910 / 3,273 | 0.949 / 4,313 | 0.861 / 2,739 | 0.892 / 980 |
| DejaVu Sans | 0.436 / 2,746 | 0.502 / 5,399 | 0.447 / 3,558 | 0.455 / 4,146 | 0.415 / 2,673 | 0.417 / 949 |
| PROJ database | 1.992 / 3,808 | 2.633 / 4,251 | 2.201 / 4,140 | 2.219 / 4,218 | 2.009 / 3,196 | 1.754 / 1,447 |
| Vim docs | 0.416 / 5,564 | 0.603 / 3,627 | 0.430 / 3,597 | 0.404 / 4,399 | 0.376 / 3,178 | 0.421 / 1,122 |
| MIME XML | 0.397 / 6,219 | 0.540 / 4,273 | 0.423 / 5,255 | 0.413 / 4,374 | 0.378 / 4,406 | 0.377 / 1,811 |
| BC7 photo | 5.955 / 5,191 | 6.984 / 5,798 | 5.956 / 3,576 | 6.282 / 4,029 | 5.765 / 2,299 | 6.120 / 1,089 |
| BC7 brick | 2.380 / 4,985 | 3.313 / 3,738 | 2.403 / 4,153 | 2.498 / 4,596 | 2.266 / 3,126 | 2.485 / 1,291 |
| BC7 terrain | 6.409 / 9,500 | 7.753 / 5,773 | 6.425 / 5,496 | 6.530 / 6,002 | 6.122 / 3,114 | 6.685 / 1,062 |

</details>

<details>
<summary><strong>Test environment, calculation and verification</strong></summary>

- **Hardware and build.** One thread pinned to a logical CPU in a Linux x86-64 VM on an AMD EPYC 9V74. GCC 14.2.0 compiled the benchmark and LZPB with `-std=c++2c -O3 -march=native -DNDEBUG`.
- **Codecs.** LZ4 1.10.0 used `LZ4_decompress_safe` for both encoders. ZXC 1.1.0 used its safe block decoder with the encoder's `favor_decode_speed` set to 0. Zstandard 1.5.7 used one independent frame per chunk. Both LZPB batch settings decoded the same bytes.
- **Input.** Each file started a new sequence of independent 256 KiB blocks. The last block could be shorter. The 989 blocks contained 256,556,010 input bytes. Packed sizes include each codec's own headers and exclude external length prefixes, stream wrappers and archive indexes.
- **Timing.** All 12 configurations ran in shuffled order for 11 rounds per file. Each sample ran for at least 15 ms. The timer covered in-memory decoding into preallocated output buffers. Encoding, disk I/O, buffer setup and byte comparisons were outside the timed interval.
- **Throughput.** The benchmark divides each sample time by the number of complete passes and takes the median of the 11 times per file. Aggregate throughput equals total uncompressed bytes divided by the sum of those medians. Percentage comparisons use the values before display rounding.
- **Verification.** Output was compared byte for byte with the input before timing, after every sample and at the end. The timings come from the 0.11.1 run. All 13 headers in 1.0.0 are byte-for-byte identical. Re-encoding all 989 Balanced blocks with 1.0.0 reproduced the same 97,392,752 bytes, and all blocks decoded back to the original input.

These measurements describe this CPU, compiler, block size and mix of files. Test representative data with the build flags and chunk size you plan to ship.

</details>

## Integration

Copy the entire `include/` tree into your include path and use `#include <lzpb.hpp>`. With CMake, add the extracted library directory next to your project's `CMakeLists.txt` and link the interface target.

```cmake
add_subdirectory(LZPB-1.0.0)
target_link_libraries(my_target PRIVATE lzpb::lzpb)
```

| CMake option | Default | Purpose |
|:---|:---|:---|
| `TE_CXX_STANDARD` | `26` | Set to `23` to use C++23. |
| `TE_NATIVE` | `OFF` | Enable `-march=native` for GCC or Clang when targeting the build machine. |
| `LZPB_BATCH_SIZE` | `32` | Set the default decoder batch size from 0 to 128. |

## Independent blocks

```cpp
#include <lzpb.hpp>
#include <algorithm>

bool round_trip(lzpb::view input) {
    auto packed = lzpb::compress<lzpb::level::balanced>(input);
    if (packed.empty()) return false;
    lzpb::bytes decoded(input.size());
    return lzpb::decompress(packed, decoded)
        && std::ranges::equal(input, decoded);
}
```

Store the original size alongside each block. Pass an output span of exactly that size and keep it disjoint from the compressed input. Discard the output if decoding fails. A block can hold up to 2 MiB. For supported input sizes `lzpb::compress_bound(n)` returns `n + 1`. For larger inputs use a stream or archive.

## Sequential streams

Use `lzpb::stream_writer<>` to write a header with `begin(write)`, one nonempty chunk per `push(chunk, write)` and a terminator with `finish(write)`. The stream needs no index, seeking or prior decoded history.

The following reader passes one decoded chunk at a time to `consume` and reuses both buffers. It accepts streams written with the default chunk size or smaller.

```cpp
#include <lzpb.hpp>

template<class Read, class Consume>
bool decode_stream(Read&& read, Consume&& consume) {
    constexpr auto chunk = lzpb::default_chunk_size;
    lzpb::bytes scratch(lzpb::compress_bound(chunk));
    lzpb::bytes decoded(chunk);
    lzpb::stream_reader<> reader;
    if (reader.begin(read) != lzpb::stream_status::ok) return false;

    for (;;) {
        auto result = reader.next(read, scratch, decoded);
        if (result.status == lzpb::stream_status::end) return true;
        if (!result) return false;
        if (!consume(lzpb::view(decoded).first(result.size))) return false;
    }
}
```

`read(lzpb::output)` and `write(lzpb::view)` must transfer the entire span or return `false`. A failed transfer ends the stream. The example's `consume(lzpb::view)` returns `true` to continue. Copy the chunk if you need it after the callback returns.

For larger chunks, allocate for `lzpb::max_chunk_size` or handle `need_input_buffer` and `need_output_buffer` by growing the indicated buffer to `result.size` bytes and retrying `next`.

## Indexed archives

Create an archive with `auto packed = lzpb::pack(input)`. Open the view once, keep the packed bytes alive and unchanged, and decode any chunk by its zero-based index.

```cpp
#include <lzpb.hpp>

bool read_chunk(const lzpb::archive_view& archive,
                std::size_t index, lzpb::bytes& output) {
    auto entry = archive.info(index);
    if (!entry) return false;
    output.resize(entry->raw_size);
    return archive.decode(index, output);
}
```

- `auto archive = lzpb::archive_view::open(packed)` returns an optional view. Check it before passing `*archive` to `read_chunk`.
- `lzpb::archive_cursor<>` iterates over a mapped archive in order.
- `lzpb::archive_index::open(header_and_table, file_size)` keeps only a view of the header and table. Supply a `read_at(offset, destination)` callback to fetch a chunk from disk.
- Schedule independent chunks on your own workers with disjoint output buffers. LZPB creates no worker threads.

## Tuning

**Encoder level.** Choose `ultra_fast`, `fast`, `balanced`, `dense`, `selective` or `ultra_dense`. Start with `balanced`. For a smaller output, try `dense` or `ultra_dense` and measure the resulting decode speed.

**Decode preference.** The encoder can favor blocks that it estimates will decode faster. For example, `lzpb::compress<lzpb::level::balanced, lzpb::decode_goal::fast, 5>(input)` allows up to 5% more bytes per block than the regular Balanced result. The default allowances for `fast` and `ultra_fast` are 15% and 50%. The speed gain depends on the data.

**Batch size.** On eligible runs the decoder checks buffer space once for several literal and match commands, then executes them in order. The default is 32 commands. Use `lzpb::decompress<8>(packed, decoded)` to override one call or `-DLZPB_BATCH_SIZE=8` to set the build default. Keep the macro consistent across translation units. Zero disables grouping. Batch size leaves the stored bytes, chunk size and worker count unchanged. In these tests Batch32 was 1.5% faster overall than Batch8, while Batch8 was faster on the six additional files taken together.

## Compatibility and memory

The archive writer emits TEC v3 and the stream writer emits LZPS v2. Readers accept TEC v1 through v3 and LZPS v1 and v2. Block tags 240 through 244 require a decoder from 0.11.0 or later.

Block decoding uses caller-provided output and no heap allocation. Some modes need substantial stack space. Entropy decoding can use a 256 KiB local buffer plus lookup tables. Allow for this when sizing worker stacks. If your application needs to detect arbitrary changes to stored bytes, add an integrity check.
