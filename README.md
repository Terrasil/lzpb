# LZPB 1.0.0

LZPB is a header-only C++ library for general-purpose lossless compression. It supports independent blocks, sequential streams and indexed archives. It has no third-party dependencies.

## Integration

Add the entire `include/` directory to your compiler's search path, or use the CMake interface target.

```cmake
add_subdirectory(LZPB-1.0.0)
target_link_libraries(my_target PRIVATE lzpb::lzpb)
```

CMake defaults to C++26. Use `-DTE_CXX_STANDARD=23` for C++23. Optional `-DTE_NATIVE=ON` enables host-specific compiler optimization with GCC or Clang.

## Independent blocks

```cpp
#include <lzpb.hpp>

bool round_trip(lzpb::view input) {
    auto packed = lzpb::compress<lzpb::level::balanced>(input);
    if (packed.empty()) return false;
    lzpb::bytes decoded(input.size());
    return lzpb::decompress(packed, decoded)
        && std::ranges::equal(input, decoded);
}
```

For a single block, store the original size separately and pass an output span of exactly that size. The input and output buffers must be disjoint. Discard the output if decoding fails. The maximum block size is 2 MiB.

Available levels are `ultra_fast`, `fast`, `balanced` (default), `dense`, `selective` and `ultra_dense`.

## Chunked I/O

The default chunk size is 256 KiB. Each chunk can be decoded independently.

* For a sequential stream, use `lzpb::stream_writer<>` with `begin`, `push` and `finish`. Read it using `lzpb::stream_reader<>` with `begin` and `next`. Each callback must transfer the entire requested span or return false.
* For random access, use `lzpb::pack` and `lzpb::archive_view::open`. Use `info(i)` to obtain the output size and `decode(i, destination)` to read one chunk. Keep the packed data alive while using the view.
* Use `lzpb::archive_cursor<>` for sequential iteration over an archive, or `lzpb::archive_index::open` for offset-based reads.

## Batch size

The decoder groups up to 32 commands per batch. Choose a value from 0 to 128 with `-DLZPB_BATCH_SIZE=32` or override one call with `lzpb::decompress<8>(packed, decoded)`. A value of 0 disables grouping. Use the same macro value across all translation units. Batch size affects decoding only and leaves the stored bytes unchanged.
