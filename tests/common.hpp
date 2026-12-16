#pragma once
#include <source_location>
#include <lzpb.hpp>
#include <random>
#include <stdexcept>
#include <iostream>
using namespace lzpb;
namespace p = lzpb::detail::paired;
namespace h = lzpb::detail::entropy;
static void check(bool result, std::source_location loc = std::source_location::current()) {
    if (!result)
        throw std::runtime_error(std::string(loc.file_name()) + " line " + std::to_string(loc.line()));
}
static std::mt19937 rng(228877);
static unsigned verified = 0, mutated = 0;
void verify(view block, view expected) {
    bytes guarded(expected.size() + 2, 0xa5);
    auto dst = output(guarded).subspan(1, expected.size());
    auto guards = [&] { check(guarded.front() == 0xa5 && guarded.back() == 0xa5); };
    for (auto batch : {0, 8, 32}) {
        std::ranges::fill(dst, 0xF5);
        check(batch == 0   ? decompress<0>(block, dst)
              : batch == 8 ? decompress<8>(block, dst)
                           : decompress<32>(block, dst));
        check(std::ranges::equal(expected, dst));
        guards();
        ++verified;
    }
    // A palette byte stores two values. An external length disambiguates the last nibble.
    if (block.front() == byte(mode::palette4)) {
        check(!decompress<8>(block, dst.first(dst.size() - 2)));
        check(decompress<8>(block, dst.first(dst.size() - 1)));
        check(std::ranges::equal(expected.first(dst.size() - 1), dst.first(dst.size() - 1)));
        guards();
    } else
        check(!decompress<8>(block, dst.first(dst.size() - 1)));
    for (unsigned n = 0; n < std::min<std::size_t>(15, block.size()); ++n) {
        check(!decompress<8>(block.first(n), dst));
        guards();
    }
    bytes test(block.begin(), block.end());
    for (unsigned i = 0; i < 80; i++) {
        std::size_t pos = i < 24 ? i % test.size() : rng() % test.size();
        byte flip = byte(1u << (rng() % 8));
        test[pos] ^= flip;
        (void)decompress<8>(test, dst);
        test[pos] ^= flip;
        guards();
        (void)decompress<8>(block.first(rng() % block.size()), dst);
        guards();
        mutated += 2;
    }
}
