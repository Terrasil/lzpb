// Alternate preparation for an existing v0.11.0 Balanced cache.
// Selective and GoalFast reuse the encoder's own Balanced output.
#include "io.hpp"
int main(int argc, char **argv) {
    const bool fast = argc > 1 && string(argv[1]) == "GoalFast";
    const string label = fast ? "GoalFast" : "Selective";
    for (const auto &f : files) {
        auto dir = folder(f);
        if (!fs::exists(dir / "Balanced") || fs::exists(dir / label)) continue;
        auto data = load(dir / "Balanced");
        auto src = read_file(f);
        std::size_t pos = 0, total = 0;
        for (auto &c : data) {
            const auto n = std::min(chunk(f), src.size() - pos);
            bytes dst(n);
            if (!decompress<8>(c, dst) || !std::ranges::equal(dst, view(src).subspan(pos, n)))
                throw std::runtime_error(f + " cache mismatch");
            c = fast ? detail::prefer_raw<15>(view(src).subspan(pos, n), std::move(c))
                     : detail::entropy::selective<17>(std::move(c));
            std::ranges::fill(dst, 0x55);
            if (!decompress<8>(c, dst) || !std::ranges::equal(dst, view(src).subspan(pos, n)))
                throw std::runtime_error(f + " transcoding mismatch");
            if (pos == 0 && c != (fast ? compress<level::balanced, decode_goal::fast>(view(src).first(n))
                                       : compress<level::selective>(view(src).first(n))))
                throw std::runtime_error(f + " profile mismatch");
            pos += n;
            total += c.size();
        }
        save(dir / label, data);
        std::cout << f << " " << total << "\n" << std::flush;
    }
}
