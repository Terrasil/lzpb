#include "io.hpp"
#include <chrono>
#include <iomanip>
#include <random>

namespace {
using decoder = bool (*)(view, output);
using timer = std::chrono::steady_clock;
auto zstd = std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)>(ZSTD_createDCtx(), ZSTD_freeDCtx);
auto zxc = std::unique_ptr<zxc_dctx, decltype(&zxc_free_dctx)>(zxc_create_dctx(), zxc_free_dctx);

decoder decode_for(const string &label) {
    if (label == "v0.10.2") return &prev102::decompress<8>;
    if (label.starts_with("LZ4-"))
        return [](view c, output dst) {
            return LZ4_decompress_safe(reinterpret_cast<const char *>(c.data()),
                                       reinterpret_cast<char *>(dst.data()), int(c.size()),
                                       int(dst.size())) == int(dst.size());
        };
    if (label.starts_with("ZXC-"))
        return [](view c, output dst) {
            return zxc_decompress_block_safe(zxc.get(), c.data(), c.size(), dst.data(), dst.size()) ==
                   std::int64_t(dst.size());
        };
    if (label.starts_with("Zstd-"))
        return [](view c, output dst) {
            return ZSTD_decompressDCtx(zstd.get(), dst.data(), dst.size(), c.data(), c.size()) == dst.size();
        };
    return &lzpb::decompress<8>;
}
struct entry {
    string label;
    const blocks &data;
    decoder decode;
    size_t packed_size() const {
        size_t n = 0;
        for (auto &c : data)
            n += c.size();
        return n;
    }
    void run(output dst, size_t stride) const {
        for (auto &c : data) {
            const auto n = std::min(dst.size(), stride);
            if (!n || !decode(c, dst.first(n))) throw std::runtime_error(label + " decode");
            dst = dst.subspan(n);
        }
        if (!dst.empty()) throw std::runtime_error(label + " truncated");
    }
    void check(const bytes &src, bytes &dst, size_t stride) const {
        std::ranges::transform(src, dst.begin(), [](byte x) { return byte(~x); });
        run(dst, stride);
        if (src != dst) throw std::runtime_error(label + " mismatched bytes");
    }
};
} // namespace
int main(int argc, char **argv) {
    if (!zstd || !zxc) return 1;
    std::cerr << "GCC " << __VERSION__ << " LZ4 " << LZ4_versionString() << " ZXC " << zxc_version_string()
              << " Zstd " << ZSTD_versionString() << "\n";
    std::mt19937 rng(1102027);
    std::cout << "file,chunk,codec,raw_bytes,packed_bytes,blocks,round,position,passes,elapsed_ns,MBps\n"
              << std::fixed << std::setprecision(6);
    const bool release = argc > 1 && string(argv[1]) == "--release";
    const auto &selected = release ? release_codecs : codecs;
    if (release && lzpb::default_batch_size != 32)
        throw std::runtime_error("release comparison requires the Batch32 build");
    for (const auto &f : files) {
        if (release && f == "silesia.tar") continue;
        const auto label = fs::path(f).filename().string();
        if (!release && argc > 1 && label != argv[1]) continue;
        const auto src = read_file(f);
        const auto stride = chunk(f);
        bytes dst(src.size());
        std::vector<blocks> payload;
        payload.reserve(selected.size());
        std::vector<entry> cases;
        for (auto &name : selected) {
            payload.push_back(load(folder(f) / name));
            decoder decode = decode_for(name);
            if (release && name == "Balanced") decode = &lzpb::decompress;
            cases.push_back({name, payload.back(), decode});
        }
        if (release) {
            if (selected.front() != "Balanced") throw std::runtime_error("invalid layout");
            cases.push_back({"Batch8", payload.front(), &lzpb::decompress<8>});
        } else {
            if (codecs.at(1) != "Balanced") throw std::runtime_error("invalid layout");
            entry{"compat", payload[0], &lzpb::decompress<8>}.check(src, dst, stride);
            for (size_t j = 0; j < payload[0].size(); ++j) {
                auto count = [&](size_t k) { return payload.at(k).at(j).size(); };
                if (count(6) > count(1) || count(1) > count(0) || count(4) > count(1) || count(5) > count(4))
                    throw std::runtime_error(label + " size regression at block " + std::to_string(j));
                if (count(2) > count(1) * 115 / 100 || count(3) > count(1) * 150 / 100)
                    throw std::runtime_error(label + " growth cap at block " + std::to_string(j));
            }
            cases.push_back({"Batch0", payload[1], &lzpb::decompress<0>});
            cases.push_back({"Batch4", payload[1], &lzpb::decompress<4>});
            cases.push_back({"Batch16", payload[1], &lzpb::decompress<16>});
            cases.push_back({"Batch32", payload[1], &lzpb::decompress<32>});
        }
        for (auto &e : cases)
            e.check(src, dst, stride);
        std::vector<size_t> order(cases.size());
        std::iota(order.begin(), order.end(), 0);
        std::cerr << label << " checked " << cases.size() << " decoders\n";
        for (int round = 1; round <= 11; ++round) {
            std::shuffle(order.begin(), order.end(), rng);
            size_t pos = 0;
            for (auto idx : order) {
                auto &e = cases[idx];
                int passes = 0;
                long long elapsed;
                auto start = timer::now();
                do {
                    e.run(dst, stride);
                    ++passes;
                    elapsed =
                        std::chrono::duration_cast<std::chrono::nanoseconds>(timer::now() - start).count();
                } while (elapsed < 15000000);
                if (src != dst) throw std::runtime_error(label + " " + e.label + " mismatch");
                double speed = 1000.0 * src.size() * passes / elapsed;
                std::cout << label << ',' << stride << ',' << e.label << ',' << src.size() << ','
                          << e.packed_size() << ',' << e.data.size() << ',' << round << ',' << ++pos << ','
                          << passes << ',' << elapsed << ',' << speed << '\n';
            }
            std::cout.flush();
        }
        for (auto &e : cases)
            e.check(src, dst, stride);
        std::cerr << label << " verified after 11 rounds\n";
    }
    return !std::cout;
}
