#pragma once
#include <lzpb/block.hpp>
#include <optional>
#include <stdexcept>
namespace lzpb {
namespace detail {
inline void put64(bytes &b, std::uint64_t x) {
    for (unsigned i = 0; i < 8; ++i)
        b.push_back(byte(x >> (i * 8)));
}
inline std::uint64_t get64(const byte *p) {
    return get32(p) | (std::uint64_t(get32(p + 4)) << 32);
}
} // namespace detail
// Simple seekable container. For disk streaming, load only header/table and read entries via offsets.
struct chunk_info {
    std::uint64_t offset;
    std::uint32_t compressed_size, raw_size;
};
inline bytes pack(view input, std::size_t chunk = default_chunk_size, level lev = level::balanced) {
    if (!chunk || chunk > max_chunk_size) throw std::invalid_argument("chunk size");
    auto count = input.size() / chunk + (input.size() % chunk != 0);
    if (count > std::numeric_limits<std::uint32_t>::max() ||
        count > (std::numeric_limits<std::size_t>::max() - 16) / 16)
        throw std::length_error("archive size");
    bytes a{'T', 'E', 'C', 3};
    detail::put32(a, unsigned(count));
    detail::put64(a, input.size());
    a.resize(16 + count * 16);
    bytes table;
    table.reserve(count * 16);
    for (std::size_t pos = 0; pos < input.size();) {
        auto n = std::min(chunk, input.size() - pos);
        auto b = compress(input.subspan(pos, n), lev);
        detail::put64(table, a.size());
        detail::put32(table, unsigned(b.size()));
        detail::put32(table, unsigned(n));
        a.insert(a.end(), b.begin(), b.end());
        pos += n;
    }
    std::copy(table.begin(), table.end(), a.begin() + 16);
    return a;
}
template <level Lev, decode_goal Goal = decode_goal::balanced,
          unsigned MaxGrowthPct = default_growth_pct<Goal>>
inline bytes pack(view input, std::size_t chunk = default_chunk_size) {
    if (!chunk || chunk > max_chunk_size) throw std::invalid_argument("chunk size");
    auto count = input.size() / chunk + (input.size() % chunk != 0);
    if (count > std::numeric_limits<std::uint32_t>::max() ||
        count > (std::numeric_limits<std::size_t>::max() - 16) / 16)
        throw std::length_error("archive size");
    bytes a{'T', 'E', 'C', 3};
    detail::put32(a, unsigned(count));
    detail::put64(a, input.size());
    a.resize(16 + count * 16);
    bytes table;
    table.reserve(count * 16);
    for (std::size_t pos = 0; pos < input.size();) {
        auto n = std::min(chunk, input.size() - pos);
        auto b = compress<Lev, Goal, MaxGrowthPct>(input.subspan(pos, n));
        detail::put64(table, a.size());
        detail::put32(table, unsigned(b.size()));
        detail::put32(table, unsigned(n));
        a.insert(a.end(), b.begin(), b.end());
        pos += n;
    }
    std::copy(table.begin(), table.end(), a.begin() + 16);
    return a;
}
class archive_view {
    view a_;
    std::uint32_t count_ = 0;
    std::uint64_t size_ = 0;
    archive_view(view a, std::uint32_t n, std::uint64_t sz) : a_(a), count_(n), size_(sz) {}

  public:
    static std::optional<archive_view> open(view a) noexcept {
        if (a.size() < 16 || a[0] != 'T' || a[1] != 'E' || a[2] != 'C' ||
            (a[3] != 1 && a[3] != 2 && a[3] != 3))
            return {};
        auto n = detail::get32(a.data() + 4);
        if (n > (a.size() - 16) / 16) return {};
        std::uint64_t cursor = 16 + std::uint64_t(n) * 16, total = 0;
        for (std::uint32_t i = 0; i < n; ++i) {
            auto p = a.data() + 16 + std::size_t(i) * 16;
            auto off = detail::get64(p);
            auto c = detail::get32(p + 8), r = detail::get32(p + 12);
            if (off != cursor || !c || !r || r > max_chunk_size || c > r + 1 || c > a.size() - cursor)
                return {};
            cursor += c;
            total += r;
        }
        if (cursor != a.size() || total != detail::get64(a.data() + 8)) return {};
        return archive_view(a, n, total);
    }
    std::size_t count() const noexcept { return count_; }
    std::uint64_t raw_size() const noexcept { return size_; }
    std::optional<chunk_info> info(std::size_t i) const noexcept {
        if (i >= count_) return {};
        auto p = a_.data() + 16 + i * 16;
        return chunk_info{detail::get64(p), detail::get32(p + 8), detail::get32(p + 12)};
    }
    [[nodiscard]] std::optional<view> compressed_chunk(std::size_t i) const noexcept {
        auto e = info(i);
        if (!e) return {};
        return a_.subspan(std::size_t(e->offset), e->compressed_size);
    }
    template <unsigned BatchSize> bool decode(std::size_t i, output dst) const noexcept {
        static_assert(BatchSize <= max_batch_size, "LZPB batch size must be in [0, 128]");
        auto e = info(i);
        return e && dst.size() == e->raw_size &&
               decompress<BatchSize>(a_.subspan(std::size_t(e->offset), e->compressed_size), dst);
    }
    bool decode(std::size_t i, output dst) const noexcept { return decode<default_batch_size>(i, dst); }
};
} // namespace lzpb
