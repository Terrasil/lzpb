#include "common.hpp"
int main() {
    for (unsigned n : {257, 512, 1023, 2048, 8191, 65536, 65537, 131072})
        for (unsigned alphabet : {2, 5, 16, 30, 63, 128, 256}) {
            bytes src(n), dst(n);
            for (auto &v : src)
                v = byte(rng() % 5 ? rng() % alphabet : 0);
            auto huff = h::pack_section(src);
            if (huff.empty()) continue;
            view s = huff;
            check(h::unpack_section<1>(s, dst.data(), n) && s.empty() && dst == src);
            for (unsigned i = 0; i < 40; ++i) {
                auto pos = rng() % huff.size();
                byte flip = byte(1u << (rng() % 8));
                huff[pos] ^= flip;
                s = huff;
                (void)h::unpack_section<1>(s, dst.data(), n);
                huff[pos] ^= flip;
                ++mutated;
            }
        }
    for (unsigned alphabet : {15u, 20u}) {
        std::mt19937 input(228877);
        bytes src(65536);
        for (std::size_t i = 0; i < src.size(); i++)
            src[i] =
                (i > 3072 && input() % 7) ? src[i - (1 + input() % 31) * 97] : byte('A' + input() % alphabet);
        auto balanced = compress<level::balanced>(src);
        auto dense = compress<level::dense>(src);
        auto ultra = compress<level::ultra_dense>(src);
        check(dense.size() <= balanced.size() && ultra.size() <= dense.size());
        if (alphabet == 15)
            check(balanced[0] == byte(mode::palette4));
        else {
            check(balanced[0] >= p::tag);
            check(ultra[0] == byte(mode::entropy));
        }
        auto selective = compress<level::selective>(src);
        check(selective.size() <= balanced.size() && selective == compress(src, level::selective));
        verify(selective, src);
        verify(balanced, src);
        verify(dense, src);
        verify(ultra, src);
        auto a = pack<level::ultra_dense>(src, 65536);
        auto ar = archive_view::open(a);
        bytes back(src.size());
        check(ar && ar->decode<8>(0, back) && back == src);
    }
    std::cout << verified << " round trips across batch sizes, " << mutated
              << " perturbation/truncation passes.\n";
}
