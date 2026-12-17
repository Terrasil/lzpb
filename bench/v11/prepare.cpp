#include "io.hpp"
#include <thread>
#include <atomic>

bytes encode(view s, const string &name, zxc_cctx *cc) {
    if (name == "v0.10.2") return prev102::compress<prev102::level::balanced>(s);
    if (name == "Balanced") return compress<level::balanced>(s);
    if (name == "GoalFast") return compress<level::balanced, decode_goal::fast>(s);
    if (name == "GoalUltra") return compress<level::balanced, decode_goal::ultra_fast>(s);
    if (name == "Dense") return compress<level::dense>(s);
    if (name == "Selective") return compress<level::selective>(s);
    if (name == "UltraDense") return compress<level::ultra_dense>(s);
    if (name.starts_with("LZ4-")) {
        bool hc = name.starts_with("LZ4-HC");
        int lev = std::stoi(name.substr(hc ? 6 : 8));
        bytes b(LZ4_compressBound(s.size()));
        auto in = reinterpret_cast<const char *>(s.data());
        auto out = reinterpret_cast<char *>(b.data());
        int n = hc ? LZ4_compress_HC(in, out, s.size(), b.size(), lev)
                   : LZ4_compress_fast(in, out, s.size(), b.size(), lev);
        if (n <= 0) throw std::runtime_error(name);
        b.resize(n);
        return b;
    }
    if (name.starts_with("ZXC-")) {
        int lev = name[4] - '0';
        if (zxc_cctx_set_param(cc, ZXC_C_LEVEL, lev) != 0 ||
            zxc_cctx_set_param(cc, ZXC_C_FAVOR_DECODE_SPEED, name.ends_with("F25") ? 25 : 0) != 0)
            throw std::runtime_error(name + " parameters");
        bytes b(zxc_compress_block_bound(s.size()));
        auto n = zxc_compress_block(cc, s.data(), s.size(), b.data(), b.size());
        if (n <= 0) throw std::runtime_error(name);
        b.resize(n);
        return b;
    }
    if (name.starts_with("Zstd-")) {
        int lev = std::stoi(name.substr(5));
        bytes b(ZSTD_compressBound(s.size()));
        auto n = ZSTD_compress(b.data(), b.size(), s.data(), s.size(), lev);
        if (ZSTD_isError(n)) throw std::runtime_error(name);
        b.resize(n);
        return b;
    }
    throw std::runtime_error(name);
}
int main(int argc, char **argv) {
    int workers = argc >= 2 ? std::stoi(argv[1]) : 8;
    if (workers < 1 || workers > 64) return 1;
    const bool release = argc > 2 && string(argv[2]) == "--release";
    const auto &selected = release ? release_codecs : codecs;
    for (auto &f : files) {
        if (release && f == "silesia.tar") continue;
        auto src = read_file(f);
        auto dir = folder(f);
        fs::create_directories(dir);
        auto size = chunk(f), count = (src.size() + size - 1) / size;
        if (argc > 2 && string(argv[2]) == "verify") {
            if (!fs::exists(dir / "UltraDense")) continue;
            auto sample = view(src).first(std::min(size, src.size()));
            for (std::size_t idx = 1; idx <= 6; ++idx) {
                if (!fs::exists(dir / codecs[idx])) continue;
                auto result = encode(sample, codecs[idx], nullptr);
                if (result != load(dir / codecs[idx]).front())
                    throw std::runtime_error(f + " " + codecs[idx] + " mismatch");
            }
            std::cout << f << " first LZPB blocks match the encoder" << std::endl;
            continue;
        }
        std::vector<string> needed;
        for (size_t idx = 0; idx < selected.size(); ++idx) {
            if (!release && argc > 2 && (idx >= 1 && idx <= 6)) continue;
            if (!fs::exists(dir / selected[idx])) needed.push_back(selected[idx]);
        }
        if (needed.empty()) continue;
        std::vector<blocks> data(needed.size(), blocks(count));
        std::atomic<size_t> next = 0;
        {
            std::vector<std::jthread> pool;
            for (int w = 0; w < workers; ++w)
                pool.emplace_back([&] {
                    auto ctx =
                        std::unique_ptr<zxc_cctx, decltype(&zxc_free_cctx)>(zxc_create_cctx(), zxc_free_cctx);
                    if (!ctx) throw std::runtime_error("ZXC context");
                    for (;;) {
                        auto j = next.fetch_add(1);
                        if (j >= count) break;
                        auto s = view(src).subspan(j * size, std::min(size, src.size() - j * size));
                        for (size_t i = 0; i < needed.size(); ++i) {
                            auto b = encode(s, needed[i], ctx.get());
                            if (b.empty()) throw std::runtime_error(needed[i]);
                            bytes check(s.size());
                            if ((needed[i] == "Balanced" || needed[i] == "GoalFast" ||
                                 needed[i] == "GoalUltra" || needed[i] == "Dense" ||
                                 needed[i] == "UltraDense" || needed[i] == "Selective") &&
                                (!decompress<8>(b, check) || !std::ranges::equal(s, check)))
                                throw std::runtime_error(f + " " + needed[i] + " failed " +
                                                         std::to_string(j));
                            data[i][j] = std::move(b);
                        }
                        if (j % 64 == 0) std::cerr << f << " assigned " << j + 1 << "/" << count << "\n";
                    }
                });
        }
        for (size_t i = 0; i < needed.size(); ++i)
            save(dir / needed[i], data[i]);
        std::cout << f << " " << src.size() << " bytes, " << count << " blocks, " << needed.size()
                  << " streams ready\n"
                  << std::flush;
    }
}
