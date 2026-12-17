# LZPB 0.11.1 benchmark

Run these commands in the directory containing the extracted `LZPB-0.11.1/` and the separate `zxc-main/` source tree. Use an empty working directory for each build. Benchmark tools and data are optional. The header-only library has no third-party dependencies.

## Release comparison

This run used Linux x86-64, GCC 14.2.0, liblz4 1.10.0, libzstd 1.5.7 and the supplied ZXC 1.1.0 sources. It requires the development headers for Zstd. The LZ4 block declarations are also available in `io.hpp`. The ZXC helper builds its own x86 variants. LZPB uses only compiler-selected instructions.

Start with a clean copy of this tree. The scripts write timing files into its `results/v11.1/` directory. Keep an original copy of the results. The 21 input paths and SHA-256 digests are recorded in [the manifest](../../results/v11.1/manifest.csv). For the six additional inputs, put exact copies of the files in `data/` using the names in the `file` column. The example uses their original Debian paths. Python dependencies below are only needed to generate the BC7 samples.

```bash
set -eu
b=LZPB-0.11.1/bench/v11
r=LZPB-0.11.1/results/v11.1
mkdir -p work data
curl -fLsS https://sun.aei.polsl.pl/~sdeor/corpus/silesia.zip -o silesia.zip
echo "0626e25f45c0ffb5dc801f13b7c82a3b75743ba07e3a71835a41e3d9f63c77af  silesia.zip" | sha256sum --check
unzip -q silesia.zip -d data
cp "$b/../literal_study/generate_bc7.py" data/
python3 -m pip install --target work/py numpy==2.3.5 Pillow==13.0.0 scikit-image==0.26.0
PYTHONPATH=work/py python3 data/generate_bc7.py
python3 - "$r/manifest.csv" <<'PY'
import csv, pathlib, shutil, sys
for row in csv.DictReader(open(sys.argv[1], newline='')):
    dest = pathlib.Path('data') / row['file']
    if row['group'] == 'other256' and not dest.exists():
        shutil.copyfile(row['source'], dest)
PY
python3 "$b/release-inputs.py"
bash "$b/zxc.sh" zxc-main work/zxc
bash "$b/build.sh"
work/prepare11 8 --release
taskset -c 3 work/measure11 --release > "$r/timing.csv" 2> "$r/verify.log"
python3 "$b/report.py" --release
```

All inputs start a new sequence of independent 256 KiB blocks. The last block can be shorter. The eight workers only prepare the compressed data. One pinned thread decodes all 12 cases in 11 shuffled rounds, with a minimum of 15 ms per sample. Choose a permitted CPU number if CPU 3 is unavailable. The release comparison calls the default `decompress` for `Balanced` (Batch32). `Batch8` decodes the very same payloads. The report validates sample completeness, block counts and positions, then computes total raw bytes divided by the sum of median per-file decoding times. The 512 KiB TAR control belongs to the historical comparison only.

Each decoder is checked byte for byte before timing, after every sample and at the end. Sizes include codec headers. They exclude the 4-byte cache length prefixes and application-specific stream or archive metadata. LZ4 uses acceleration 1 or HC level 12. ZXC uses its safe block decoder and the default speed preference of zero. Zstd uses independent frames. See [the timings](../../results/v11.1/timing.csv) and [the verification log](../../results/v11.1/verify.log).

To recompute the release tables from the shipped raw samples alone, run `python3 bench/v11/report.py --release` from the project root. With the optional original 0.11.0 headers in a sibling tree named `LZPB-0.11/`, the following commands re-encode every input using 0.11.0, compare all bytes with the new cache and decode it with the original library.

```bash
g++ -std=c++2c -O3 -march=native -DNDEBUG -ILZPB-0.11/include "$b/check-cache.cpp" -o work/check-cache
for dir in work/packed/*; do
    work/check-cache "data/$(basename "$dir")" "$dir/Balanced"
done
```

To inspect vectorization of the default decoder, run the following command from the project root.

```bash
g++ -std=c++2c -O3 -march=native -DNDEBUG -Iinclude -fopt-info-vec-optimized -c bench/v11/probe-default.cpp -o probe.o
```

## Historical comparison

The remaining notes describe the larger 0.11.0 experiment. Use the original release for exact reproduction. Running the historical harness against the new headers will use the new decoder. The old label `Balanced` explicitly calls Batch8 in that mode.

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
