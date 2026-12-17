#pragma once
#include <lzpb/block.hpp>
#define te te_previous
#define lzpb prev102
#include "previous/lzpb/block.hpp"
#undef lzpb
#undef te
#include <filesystem>
#include <iostream>
#include <fstream>
#include <stdexcept>
#include <memory>
#include <numeric>
#include <string>
#include <zxc.h>
#include <zstd.h>
#if __has_include(<lz4.h>) && __has_include(<lz4hc.h>)
#include <lz4.h>
#include <lz4hc.h>
#else
extern "C" {
const char *LZ4_versionString();
int LZ4_compressBound(int);
int LZ4_compress_fast(const char *, char *, int, int, int);
int LZ4_compress_HC(const char *, char *, int, int, int);
int LZ4_decompress_safe(const char *, char *, int, int);
}
#endif
namespace fs = std::filesystem;
using namespace lzpb;
using std::string;
using blocks = std::vector<bytes>;
inline bytes read_file(const fs::path &path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f || f.tellg() <= 0) throw std::runtime_error(path.string());
    bytes data(static_cast<size_t>(f.tellg()));
    f.seekg(0);
    if (!f.read(reinterpret_cast<char *>(data.data()), data.size()))
        throw std::runtime_error("read " + path.string());
    return data;
}
inline void save(const fs::path &file, const blocks &chunks) {
    std::ofstream out(file.string() + ".tmp", std::ios::binary);
    for (const auto &block : chunks) {
        if (block.empty()) throw std::runtime_error("empty block");
        auto n = std::uint32_t(block.size());
        out.write(reinterpret_cast<const char *>(&n), 4);
        out.write(reinterpret_cast<const char *>(block.data()), n);
    }
    out.close();
    if (!out) throw std::runtime_error("write " + file.string());
    fs::rename(file.string() + ".tmp", file);
}
inline blocks load(const fs::path &file) {
    auto tmp = read_file(file);
    blocks ret;
    for (size_t p = 0; p < tmp.size();) {
        if (tmp.size() - p < 4) throw std::runtime_error("header");
        std::uint32_t n;
        std::memcpy(&n, tmp.data() + p, 4);
        p += 4;
        if (!n || n > tmp.size() - p) throw std::runtime_error("length");
        ret.emplace_back(tmp.begin() + p, tmp.begin() + p + n);
        p += n;
    }
    return ret;
}
inline const std::vector<string> codecs = {"v0.10.2",    "Balanced",  "GoalFast",  "GoalUltra", "Dense",
                                           "UltraDense", "Selective", "LZ4-fast1", "LZ4-HC12",  "ZXC-1",
                                           "ZXC-3",      "ZXC-5",     "ZXC-6",     "ZXC-7",     "ZXC-7-F25",
                                           "Zstd-1",     "Zstd-3",    "Zstd-19"};
// The release comparison uses the 21 distinct 256 KiB inputs only.
inline const std::vector<string> release_codecs = {
    "Balanced", "LZ4-fast1", "LZ4-HC12", "ZXC-1", "ZXC-3", "ZXC-5", "ZXC-6", "ZXC-7",
    "Zstd-1", "Zstd-3", "Zstd-19"};
inline const std::vector<string> files = {"data/dickens",
                                          "data/mozilla",
                                          "data/mr",
                                          "data/nci",
                                          "data/ooffice",
                                          "data/osdb",
                                          "data/reymont",
                                          "data/samba",
                                          "data/sao",
                                          "data/webster",
                                          "data/xml",
                                          "data/x-ray",
                                          "silesia.tar",
                                          "data/Perl",
                                          "data/SQLite",
                                          "data/Font",
                                          "data/PROJ",
                                          "data/Docs",
                                          "data/MIME",
                                          "data/photo_upscaled.bc7",
                                          "data/brick_upscaled.bc7",
                                          "data/terrain_procedural.bc7"};
inline size_t chunk(const string &f) {
    return f == "silesia.tar" ? 524288 : 262144;
}
inline fs::path folder(const string &f) {
    return fs::path("work/packed") / fs::path(f).filename();
}
