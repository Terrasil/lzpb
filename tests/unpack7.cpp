#include <lzpb.hpp>
#include <iostream>
#include <stdexcept>

using namespace lzpb;

// Assemble the wire bytes independently of pack7, one group of eight at a time.
static void verify_size(unsigned n) {
    const auto k = n / 8;
    bytes source(n);
    for (unsigned i = 0; i < n; ++i)
        source[i] = byte((73u * i + (i >> 3) + n) & 127u);
    bytes block{byte(mode::pairs_ascii), 0};
    detail::put32(block, 0); // No matches. All literals are in the final run.
    detail::put32(block, n);
    const auto pos = block.size();
    block.resize(pos + n - k);
    for (unsigned i = 0; i < k; ++i) {
        const auto bits = source[7 * k + i];
        for (unsigned j = 0; j < 7; ++j) {
            const unsigned index = j * k + i;
            block[pos + index] = byte(source[index] | (((bits >> j) & 1u) << 7));
        }
    }
    for (unsigned i = 8 * k; i < n; ++i)
        block[pos + i - k] = source[i];

    // Start both input and output at non-aligned addresses. A stale OR into
    // the last plane must fail even when the previous buffer held all ones.
    bytes guarded(n + 2, 0xff);
    auto out = output(guarded).subspan(1, n);
    auto check = [&]() {
        if (guarded.front() != 0xff || guarded.back() != 0xff || !std::ranges::equal(source, out))
            throw std::runtime_error("unpack7 data or guard mismatch");
    };
    detail::paired::unpack7(block.data() + pos, out.data(), n);
    check();
    std::ranges::fill(out, 0xa5);
    if (!decompress(block, out)) throw std::runtime_error("valid 7-bit block rejected");
    check();
    if (decompress(view(block).first(block.size() - 1), out))
        throw std::runtime_error("truncated 7-bit block accepted");
}

int main() {
    unsigned cases = 0;
    for (unsigned k : {8u, 9u, 15u, 16u, 17u, 31u, 32u, 33u, 63u, 64u, 65u,
                       127u, 128u, 129u, 255u, 256u, 257u, 4095u, 4096u, 8191u, 8192u})
        for (unsigned tail = 0; tail < 8 && 8 * k + tail <= 65536; ++tail) {
            verify_size(8 * k + tail);
            ++cases;
        }
    std::cout << cases << " lengths, all tail sizes, guard and truncation checks passed. Batch "
              << default_batch_size << '\n';
}
