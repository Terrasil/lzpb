# Reproduce the LZPB 0.11.0 block benchmark

Run from a fresh directory containing the unpacked `LZPB-0.11` tree and the supplied `zxc-main` sources. This Linux example uses GCC and G++ 14.2.0, LZ4 1.10.0, Zstd 1.5.7 with headers, ZXC 1.1.0 at revision `265f3a273e210630219e5d43e9f3d94856290fa9`, Python 3.12, curl, gzip and taskset. The helper for upstream ZXC builds its native x86 dispatch variants. The LZPB headers use standard C++ only. Reserve about 6 GB of disk and 5 GB of available memory.

## Prepare inputs

The inputs are separate from the source distribution. Keep an unmodified copy of the original results before rerunning. The helper scripts write to the same results directory. The six additional files come from a Debian installation. Supply matching copies under `data/` or let the script use the listed local paths. Compare SHA-256 values with the [reference manifest](../../results/v11/manifest.csv) before comparing measurements. The BC7 script uses the two included sample images from scikit-image plus procedural noise.

```bash
set -eu
b=LZPB-0.11/bench/v11
r=LZPB-0.11/results/v11
curl -fLsS https://sun.aei.polsl.pl/~sdeor/corpus/silesia.zip -o silesia.zip
curl -fLsS https://github.com/DataCompression/corpus-collection/raw/main/Silesia-Corpus/silesia.tar.gz -o silesia.tar.gz
gzip -dk silesia.tar.gz
mkdir -p work/bc7
cp LZPB-0.11/bench/literal_study/generate_bc7.py work/bc7/
python3 -m pip install --target work/bc7/py numpy==2.3.5 Pillow==13.0.0 scikit-image==0.26.0
PYTHONPATH=work/bc7/py python3 work/bc7/generate_bc7.py
python3 "$b/inputs.py"
```

The script verifies both Silesia archive hashes and compares every ZIP member to its TAR counterpart. Pillow decodes each generated DDS and checks the pixel predictions of the Mode 6 encoder. The actual codec test requires exact reconstruction of BC7 bytes. It excludes DDS headers, mip levels, BC7 generation and GPU upload.

## Build and run

Use an empty `work/packed/` for each change of inputs, parameters or codecs. The encoder reuses any existing cache by filename. The count of eight workers applies only to preparation. Use an allowed logical CPU if CPU 3 is unavailable.

```bash
bash "$b/zxc.sh" zxc-main work/zxc
bash "$b/build.sh"
work/prepare11 8
python3 "$b/modes.py"
taskset -c 3 work/measure11 > "$r/timing.csv" 2> "$r/verify.log"
python3 "$b/report.py"
```

The complete run above obtains all payloads via the public encoders. Preparing the comparator blocks separately is also supported with `work/prepare11 8 refs`. The original run reused those blocks. The two profiles Selective and GoalFast are deterministic conversions of Balanced. To reuse an existing trusted Balanced cache, compile with `bash "$b/build.sh" derive`, run `work/derive11` for Selective and `work/derive11 GoalFast` for the fast decode goal. This path was used here. It checks every input and output and compares each file's first block with the public encoder. The optional command `work/prepare11 1 verify` re-encodes the first cached block for each LZPB profile.

## Inputs and weighting

* **silesia256** contains the 12 files from the original Silesia corpus, 211,938,580 bytes, with fresh 256 KiB boundaries at the start of each file.
* **tar512** uses a single uncompressed TAR of the same files including padding and headers, 211,947,520 bytes. The block size is 512 KiB. File boundaries also change, so the two series do not isolate block size.
* **other256** covers a Perl executable, SQLite shared library, TrueType font, PROJ database, Vim documentation and a MIME XML file.
* **bc7** includes three 3840 × 2160 textures with 8,294,400 bytes each. Two originate from upscaled samples and one from a deterministic procedural field. They do not represent every production texture.
* **all256** combines the 21 distinct 256 KiB inputs once, excluding the TAR. Silesia contributes most of the bytes. Some encoder parameters, including the Selective threshold, were chosen with knowledge of Silesia. Report the other groups separately.

Each file is partitioned into independently encoded blocks. The tests count the bytes actually returned by each codec, including internal headers. The four-byte block lengths in the temporary cache and application-specific indices or stream envelopes are excluded. LZ4 uses raw block calls with acceleration 1 or HC level 12. ZXC uses its block API with favor-decode-speed set to zero except for ZXC-7-F25, which sets 25. Zstd writes one independent frame per chunk.

The source of the comparison baseline is the supplied v0.10.2. Its headers are retained under `previous/` with relative includes for test isolation. Every legacy payload is also checked with the current decoder. Batch0, Batch4, Batch16 and Batch32 decode the same Balanced bytes as the default Batch8. GoalFast and GoalUltra use the Balanced encoder with a 15% or 50% per-block growth budget.

## Timing and checks

A single pinned thread decodes consecutive blocks into a preallocated output buffer. Input data is memory resident. Context allocation, I/O, encoding and output comparison are outside the timer. Status and output length checks are inside. The harness shuffles 22 cases with a fixed seed in each of 11 rounds. A sample repeats complete passes until at least 15 ms elapse. Every case is checked byte for byte after every sample. Separate checks before and after timing first fill the output with the complement of the source. The program aborts on mismatches, invalid block counts or per-block size budget violations.

For each file the reported time is the median of 11 values of elapsed nanoseconds divided by completed passes. The aggregate rate equals 1000 times the total number of input bytes divided by the sum of those file medians in nanoseconds. Size is the sum of all packed bytes, with a second column giving a percentage of the total original bytes. The separate round statistics pool times by round number before computing the median and inclusive quartiles. Each round across files spans different moments in the run. The spread is descriptive, not a confidence interval.

The count columns in `modes.csv` include subsets. Local offsets and patches belong to paired blocks. Packed seven-bit literals may occur in paired or entropy blocks. A single entropy block can have multiple Huffman-coded sections. With RAW, the main cost is a copy. The `both_files` column in `comparison.csv` uses strict inequalities for smaller size and faster median on the same file. A single overall win need not hold on every input.

The accompanying compiler reports come from a separate translation unit instantiating a single `decompress<8>` wrapper with the same optimization flags plus `-fstack-usage -fopt-info-vec-optimized`. Reports describe individual functions in this build. They do not give the total stack requirement of an application or guarantee vectorization of every loop.


## Repeatability

The [first series](../../results/v11/first-run/summary.csv) used shuffle seed 1102026. Its experimental GoalFast choice was discarded after it increased both size and decoding time on Silesia. It is included for comparison only. The final series used seed 1102027 with the revised GoalFast encoder. All other cases used the identical payloads from the first series. Each series has its own medians. Use the top-level `results/v11` CSV files for the delivered release.

Run `python3 "$b/html.py"` after `report.py` for an interactive Polish report. It contains all aggregate results and individual file medians, works offline and needs no external libraries. To rerun sanitizer tests with GCC from the root of the extracted source tree, run `bash bench/v11/sanitize.sh`.
