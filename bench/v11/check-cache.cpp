// Build this file once against the original 0.11.0 headers. Compare one file
// at a time with the cache produced by the new release. No codec dependencies.
#include <lzpb.hpp>
#include <array>
#include <fstream>
#include <iostream>

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    std::ifstream input(argv[1], std::ios::binary), packed(argv[2], std::ios::binary);
    if (!input || !packed) return 2;
    lzpb::bytes raw(256 * 1024);
    std::size_t count = 0, total = 0;
    while (input.read(reinterpret_cast<char *>(raw.data()), raw.size()) || input.gcount()) {
        auto src = lzpb::view(raw).first(static_cast<std::size_t>(input.gcount()));
        auto reference = lzpb::compress<lzpb::level::balanced>(src);
        std::array<unsigned char, 4> len{};
        if (!packed.read(reinterpret_cast<char *>(len.data()), len.size())) return 1;
        auto n = std::uint32_t(len[0]) | (std::uint32_t(len[1]) << 8) |
                 (std::uint32_t(len[2]) << 16) | (std::uint32_t(len[3]) << 24);
        if (!n || n != reference.size()) return 1;
        lzpb::bytes current(n), decoded(src.size());
        if (!packed.read(reinterpret_cast<char *>(current.data()), n) || current != reference ||
            !lzpb::decompress(current, decoded) || !std::ranges::equal(src, decoded)) return 1;
        ++count;
        total += n;
    }
    if (!input.eof() || input.bad() || !count || packed.peek() != std::char_traits<char>::eof() || packed.bad())
        return 1;
    std::cout << argv[1] << ',' << count << ',' << total << '\n';
}
