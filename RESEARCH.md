# Research notes and next experiments

Goal: approach the density of ZXC level 7 while retaining the decode rate of level 1, using independent blocks. This is a research target, not a proven bound or a result. The sources below informed design decisions at the abstract/technical documentation level; not every paper was read in full or reproduced.

1. Ziv & Lempel (1977), A Universal Algorithm for Sequential Data Compression. https://doi.org/10.1109/TIT.1977.1055714 — LZ phrase representation.
2. Ferragina et al., Bicriteria Data Compression (SODA 2014). https://pages.di.unipi.it/rossano/assets/pdf/papers/SODA14.pdf — optimize storage and decode cost separately.
3. Bicriteria Data Compression: Efficient and Usable. https://arpi.unipi.it/retrieve/e0d6c92c-339a-fcf8-e053-d805fe0aa794/paper.pdf — practical parsing and decode-cost modeling.
4. Lemire & Boytsov, Decoding billions of integers per second through vectorization. https://arxiv.org/abs/1209.2137 — metadata bit packing.
5. Lemire, Kurz & Rupp, Stream VByte: Faster Byte-Oriented Integer Compression. https://arxiv.org/abs/1709.08990 — separate control and data streams.
6. Duda, Asymmetric numeral systems (2013). https://arxiv.org/abs/1311.2540 — evaluate multi-lane entropy codes for density.
7. Masui et al., A compression scheme for radio data in high performance computing. https://arxiv.org/abs/1503.00638 — the reversible Bitshuffle stage (not the paper's separate lossy precision reduction).
8. ndzip: A High-Throughput Parallel Lossless Compressor for Scientific Data. https://dps.uibk.ac.at/~fabian/publications/2021-ndzip-a-high-throughput-parallel-lossless-compressor-for-scientific-data.pdf — parallel block transforms.
9. ZXC whitepaper. https://libzxc.org/docs/whitepaper/ — modern split-stream LZ, parse optimization and fast entropy decoding.
10. ZXC format and API. https://libzxc.org/docs/format/ ; https://libzxc.org/docs/api/ — block format and strict-size benchmarking.
11. RFC 8878, Zstandard. https://www.rfc-editor.org/rfc/rfc8878.html — repeated offsets, entropy streams.
12. LZ4 block specification. https://github.com/lz4/lz4/blob/dev/doc/lz4_Block_format.md — fast copy baseline.
13. meshoptimizer. https://github.com/zeux/meshoptimizer — reversible vertex compression, use exact-byte validation and do not quantize.
14. WZIP / WLZ4. https://github.com/icodywu/WZIP — match-length-dependent windows; preprint project, not treated as peer-reviewed evidence.
15. MinLZ. https://github.com/minio/minlz — alternative practical codec.
16. Lemire, Boytsov & Kurz, SIMD Compression and the Intersection of Sorted Integers. https://arxiv.org/abs/1401.6399 — packed integer decoding.

## Research directions

- Replace approximate DP cost by measured phrase classes (literal run, distance, match length, overlap, cache footprint), store multiple candidate offsets and choose a Pareto point. The original DP ignored several true wire costs and saw only one match per position; current bounded candidate search is still heuristic.
- Separate offsets and lengths further; experiment with repeat offsets, 8/16-bit distance classes, 4-lane or 8-lane entropy coding and direct tables. Benchmark standalone subdecoders before combining them.
- Add reversible typed transforms for BC texture fields, vertex attributes, indices and SPIR-V; preserve exact input bytes. A specialized codec must not be presented as a universal-codec win.
- Add trained immutable dictionaries with IDs; track dictionary working set and count its storage overhead.
- Evaluate 4 KiB to 2 MiB chunks, packed archive size including metadata, cache-cold and cache-hot cases, padded and strictly bounded buffers separately, and real I/O and worker scheduling. Test multiple x86 and ARM CPUs. Measure medians and dispersion, pin threads, inspect performance counters.
- Validate against Silesia and actual asset bundles, and add ZXC 1/3/7, MISA77, ACEAPEX, Snappy and Oodle if legitimately available. ZXC 1.1.0 is now available from a supplied source archive; Silesia and actual asset bundles remain untested.
- Long-running fuzzing, corruption detection and ABI/format stabilization before production integration.

## v0.3 experiments

Implemented short LZ tokens with repeat distances, a two-level sparse bitmap, delta-mask prediction, periodic templates, and frame-of-reference bit packing. Earlier experimental vector paths used byte shuffle, bit deposit, masked expansion, and variable shifts; they have been removed from v0.7. These techniques are adaptations of established ideas, not a claim of novel algorithms. The main unresolved bottleneck remains general-purpose LZ decoding for executables and text. Next work should prototype independently decoded entropy streams and a more regular token representation, with measured decode-cost-aware parsing and held-out corpora. Do not select solely on compressed size when throughput is the primary objective.

## v0.6 update
The active encoder uses bounded candidate search and the compatible Batch8 decoder. Earlier research notes describe prior experiments, not necessarily active functionality. Experimental graph, patched and entropy modes are not included.

## v0.6.1 update
LZPB is the new name. The existing grouped decoder now exposes a compile-time batch size (0–128), default 8. No format or encoder change.

## v0.7 update
Primary namespace `lzpb`, compile-time level and batch configuration, sequential no-index stream, mapped archive cursor and callback-based indexed chunk I/O. All manual ISA-specific code paths have been removed. Compiler and standard library alone select machine instructions. See the portable benchmark and limitations in README.

## v0.8 compiler-oriented decoder optimization

- Preserve the exact encoder, Pareto parser, Batch8 LZ decoder and wire format.
- Frame-of-reference: specialize widths 0 through 32; fixed bit offsets eliminate the serial accumulator on full groups. Use independent 32-bit shifts for narrow widths, fixed-size copies, and a checked scalar tail. GCC 14.2 reports 16-byte and 32-byte vectorization.
- Periodic template: contiguous changed-byte runs are copied in bulk. Two half-block masks use two fixed-size copies; scattered masks use the prior scalar patch loop.
- Palette: four table lookups combine into one portable 64-bit store. Local table is 1 KiB.
- Sparse2: tested fused and bulk-run variants; retained the previous decoder because improvements were not reproducible.
- Ranges and GCC profiles: tested iota views, no tree vectorization, and LTO/IPA-PTA/unrolling; no reliable gain justifies forcing these flags or replacing the simple loops.
- Results in `results/` include old/new paired runs and a full new competitor benchmark. Synthetic cases and VM timing variability are explicitly separated from real-file results.

## v0.9 independent encoder goals

Experimental static cost ranking for alternative existing encodings; not a calibrated cycle model. Default balanced unchanged. The new fast goal regressed on real files in this run; the ultra-fast goal traded larger payloads for increased real-file throughput. Do not equate profile names with measured speed. See README and `results/summary-profiles.csv`.


## v0.10 standard C++ decoder study

- Retain the v0.9 encoder, bounded Pareto-style parsing, format, default Batch8 and independent chunk APIs. No hand-coded SIMD, intrinsics, assembler or processor-specific branches.
- Sparse2: an immutable 2 KiB table of shifts is generated with `consteval`. A single active group uses `std::countr_zero`; other groups rebuild the mask using indexed shifts. Fixed-size zero fill for complete output groups. This adds no mutable state or per-chunk allocations.
- Frame-of-reference: separate full 16-value groups from the final partial group to simplify the hot loop. Preserve all bounds checks and all 33 supported widths.
- Experiments (see `results/decoder-variants*.csv`): explicit short-circuit fold unrolling, independent bit extraction variants, smaller palette, `std::ranges::copy` with static-extent `span`, `std::ranges::transform`, alternative pointer loops, run patching, and doubling copies. Individual wins did not consistently survive integration; the final build retains the original palette and LZ hot path. The earlier combined candidate and its measurements are retained only for comparison.
- `bench/run_pgo.sh` trains with separate ELF/text samples and a distinct random seed. PGO did not improve the two evaluation runs of the first combined candidate; the library does not force any PGO or architecture flags. The `std::assume_aligned` precondition is not part of the public API, and assuming it would be unsafe. `[[assume]]` is not used to remove validation.
- Experimental source headers in `bench/reference` are not part of the public API. The final implementation is `include/lzpb/block.hpp`.
