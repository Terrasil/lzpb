#include "common.hpp"
int main() {
    for (unsigned id = 0; id < std::size(p::books); ++id)
        for (unsigned w = 0; w < 3; ++w) {
            const auto &b = p::books[id];
            bool local = id >= p::short_begin;
            bytes commands, offsets, extra, lit, expected;
            auto literals = [&](unsigned n) {
                for (unsigned k = 0; k < n; ++k) {
                    byte x = byte(rng());
                    lit.push_back(x);
                    expected.push_back(x);
                }
            };
            for (unsigned j = 0; j < 800; ++j) {
                unsigned symbol = j == 0 ? (local ? 191 : 255) : j < 257 ? j - 1 : rng() % 256;
                auto bits = b.lengths[symbol];
                unsigned ll = bits & 255, ml = (bits >> 8) & 255;
                if (bits & 65536) {
                    unsigned ext = j == 0 ? 65536 : rng() % 170;
                    ll += ext;
                    detail::var(extra, ext);
                }
                if (bits & 131072) {
                    unsigned ext = rng() % 151;
                    ml += ext;
                    detail::var(extra, ext);
                }
                literals(ll);
                unsigned d = j % 7 == 0 ? 1 + rng() % 65 : 1 + rng() % 65535;
                if (local && symbol >= 192) d = 1 + rng() % 255;
                commands.push_back(byte(symbol));
                offsets.push_back(byte(d));
                if (!local || symbol < 192) offsets.push_back(byte(d >> 8));
                for (unsigned k = 0; k < ml; ++k) {
                    byte x = expected[expected.size() - d];
                    expected.push_back(x);
                }
            }
            literals(37);
            bytes encoded{byte(mode::pairs), byte(4 * id + w)};
            detail::put32(encoded, unsigned(commands.size()));
            detail::put32(encoded, unsigned(lit.size()));
            if (local) detail::put32(encoded, unsigned(offsets.size()));
            for (auto *a : {&commands, &offsets, &extra, &lit})
                encoded.insert(encoded.end(), a->begin(), a->end());
            verify(encoded, expected);
        }
    for (unsigned n : {64, 65, 66, 67, 68, 69, 70, 71, 128, 255, 256, 257, 32768, 65535, 65536}) {
        bytes literals(n), packed, back(n);
        for (auto &c : literals)
            c = byte(rng() % 128);
        p::pack7(packed, literals);
        check(packed.size() == n - n / 8);
        p::unpack7(packed.data(), back.data(), n);
        check(literals == back);
    }
    std::cout << verified << " round trips across batch sizes, " << mutated
              << " perturbation/truncation passes.\n";
}
