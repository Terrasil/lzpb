#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <vector>
#include <bit>
#include <utility>
#include <initializer_list>
#ifndef LZPB_BATCH_SIZE
#ifdef TE_LZPB_BATCH_SIZE
#define LZPB_BATCH_SIZE TE_LZPB_BATCH_SIZE
#else
#define LZPB_BATCH_SIZE 32
#endif
#endif
namespace lzpb {
inline constexpr unsigned default_batch_size = LZPB_BATCH_SIZE;
inline constexpr unsigned max_batch_size = 128;
static_assert(default_batch_size <= max_batch_size, "LZPB batch size must be in [0, 128]");
using byte = std::uint8_t;
using bytes = std::vector<byte>;
using view = std::span<const byte>;
using output = std::span<byte>;
inline constexpr std::size_t max_chunk_size = 2 * 1024 * 1024, default_chunk_size = 256 * 1024;
enum class level { fast, balanced, dense, ultra_fast, ultra_dense, selective };
// Independent encoder preference for decoder throughput.
enum class decode_goal { balanced, fast, ultra_fast };
template <decode_goal Goal>
inline constexpr unsigned default_growth_pct = Goal == decode_goal::fast         ? 15
                                               : Goal == decode_goal::ultra_fast ? 50
                                                                                 : 0;
enum class mode : byte {
    raw,
    fill,
    palette4,
    sparse,
    fixed_lz,
    compact_lz,
    short_lz,
    delta_mask,
    for32,
    sparse2,
    periodic,
    pairs = 240,
    pairs_ascii,
    pairs_patch,
    pairs_patch_ascii,
    entropy
};
namespace detail {
// Inline compact lengths and safe fixed-size speculative transfers.
inline constexpr unsigned compact_length_escape = 15;
inline constexpr unsigned batch_literal_limit = compact_length_escape - 1;
inline constexpr unsigned batch_literal_copy = 16;
inline constexpr unsigned batch_match_copy = 16;
inline constexpr unsigned batch_match_limit = batch_match_copy - 4;
inline constexpr unsigned batch_min_distance = batch_match_copy;
inline constexpr unsigned batch_output_reserve = batch_literal_copy + batch_match_copy;
inline void put32(bytes &b, std::uint32_t x) {
    for (int i = 0; i < 4; ++i)
        b.push_back(byte(x >> (i * 8)));
}
inline std::uint32_t get32(const byte *p) {
    std::uint32_t v;
    std::memcpy(&v, p, 4);
    if constexpr (std::endian::native == std::endian::big) v = std::byteswap(v);
    return v;
}
// Constant-size transfers allow GCC to choose native instructions.
template <unsigned N> inline std::uint64_t load_le(const byte *p) noexcept {
    static_assert(N <= 8);
    std::uint64_t v = 0;
    if constexpr (N) {
        if constexpr (std::endian::native == std::endian::little)
            std::memcpy(&v, p, N);
        else
            for (unsigned i = 0; i < N; ++i)
                v |= std::uint64_t(p[i]) << (8 * i);
    }
    return v;
}
inline void store_unpacked32(byte *p, std::uint32_t v) noexcept {
    if constexpr (std::endian::native == std::endian::big) v = std::byteswap(v);
    std::memcpy(p, &v, 4);
}
inline void patch_runs(byte *dst, const byte *src, std::uint64_t mask) noexcept {
    while (mask) {
        unsigned start = std::countr_zero(mask);
        unsigned n = std::countr_one(mask >> start);
        std::memcpy(dst + start, src, n);
        src += n;
        if (n == 64 - start) break;
        mask &= (~std::uint64_t(0) << (start + n));
    }
}
inline void var(bytes &b, unsigned x) {
    while (x >= 128) {
        b.push_back(byte(x | 128));
        x >>= 7;
    }
    b.push_back(byte(x));
}
inline bool unvar(view b, std::size_t &p, unsigned &x) noexcept {
    x = 0;
    for (unsigned s = 0; s < 28; s += 7) {
        if (p == b.size()) return false;
        unsigned v = b[p++];
        x |= (v & 127) << s;
        if (v < 128) return true;
    }
    return false;
}
struct match {
    unsigned len = 0, dist = 0;
};
inline unsigned length(view s, unsigned i, unsigned j) {
    unsigned k = 4, n = std::min(unsigned(s.size()) - i, 4096u);
    while (k + 8 <= n) {
        std::uint64_t a, b;
        std::memcpy(&a, s.data() + i + k, 8);
        std::memcpy(&b, s.data() + j + k, 8);
        if (a != b) break;
        k += 8;
    }
    while (k < n && s[i + k] == s[j + k])
        ++k;
    return k;
}
inline unsigned hash(const byte *p) {
    return (get32(p) * 2654435761u) >> 16;
}
inline std::vector<match> find_matches(view s, level lev, unsigned search_depth = 0) {
    unsigned n = unsigned(s.size());
    std::vector<match> m(n);
    std::vector<int> prev(n, -1);
    std::vector<int> head(65536, -1);
    unsigned depth = search_depth ? search_depth : lev == level::fast ? 1 : 128;
    for (unsigned i = 0; i + 4 <= n; ++i) {
        unsigned h = hash(s.data() + i);
        int j = head[h];
        prev[i] = j;
        head[h] = int(i);
        unsigned best = 0, dist = 0;
        for (unsigned t = 0; t < depth && j >= 0 && i - unsigned(j) <= 65535; ++t, j = prev[j]) {
            unsigned d = i - unsigned(j);
            if (get32(s.data() + j) != get32(s.data() + i)) continue;
            if (best && best < n - i && s[j + best] != s[i + best]) continue;
            unsigned k = length(s, i, unsigned(j));
            if (k > best || (k == best && dist < 16 && d >= 16)) {
                best = k;
                dist = d;
            }
            if (k == n - i || k >= 1024) break;
        }
        m[i] = {best, dist};
    }
    return m;
}
struct phrase {
    unsigned start, lit, len, dist;
};
inline std::vector<phrase> parse(view s, const std::vector<match> &m, level lev, bool extended = false) {
    unsigned n = unsigned(s.size());
    std::vector<unsigned> choice(n, 0);
    std::vector<float> dp(n + 1); // approximate bicriteria parse, not a proof of optimality
    if (lev != level::fast) {
        for (unsigned i = n; i-- > 0;) {
            float best = 1 + dp[i + 1];
            unsigned lim = m[i].len;
            auto consider = [&](unsigned k) {
                if (k < 4) return;
                float cost =
                    3.0f + float(k >= 19) + float(k >= 147) +
                    float(lev == level::balanced) * (0.6f + float(m[i].dist < 16 && m[i].dist != 1) * 1.5f) +
                    dp[i + k];
                if (cost < best) {
                    best = cost;
                    choice[i] = k;
                }
            };
            for (unsigned k = 4; k <= std::min(lim, 16u); ++k)
                consider(k);
            consider(std::min(lim, 32u));
            consider(std::min(lim, 128u));
            if (extended)
                for (unsigned k :
                     {19u, 20u, 24u, 48u, 64u, 96u, 146u, 147u, 148u, 192u, 256u, 512u, 1024u, 2048u})
                    consider(std::min(lim, k));
            consider(lim);
            dp[i] = best;
        }
    }
    std::vector<phrase> p;
    unsigned i = 0, anchor = 0;
    while (i < n) {
        unsigned k = lev == level::fast ? m[i].len : choice[i];
        if (k >= (lev == level::fast ? 5u : 4u)) {
            p.push_back({anchor, i - anchor, k, m[i].dist});
            i += k;
            anchor = i;
        } else
            ++i;
    }
    if (anchor < n) p.push_back({anchor, n - anchor, 0, 0});
    return p;
}
using candidates = std::array<match, 5>;
inline std::vector<candidates> find_pareto(view s, unsigned history = 65535) {
    unsigned n = unsigned(s.size());
    std::vector<candidates> a(n);
    std::vector<int> prev(n, -1), head(65536, -1);
    for (unsigned i = 0; i + 4 <= n; ++i) {
        auto h = hash(s.data() + i);
        int j = head[h];
        prev[i] = j;
        head[h] = int(i);
        for (unsigned t = 0; t < 128 && j >= 0 && i - unsigned(j) <= history; ++t, j = prev[j]) {
            unsigned d = i - unsigned(j);
            if (get32(s.data() + j) != get32(s.data() + i)) continue;
            unsigned band = d < 8 ? 0 : d < 16 ? 1 : d <= 255 ? 2 : d <= 1022 ? 3 : 4;
            auto &m = a[i][band];
            if (m.len && m.len < n - i && s[j + m.len] != s[i + m.len]) continue;
            auto k = length(s, i, unsigned(j));
            if (k > m.len) m = {k, d};
            if (k >= 1024 || k == n - i) break;
        }
    }
    return a;
}
inline std::vector<phrase> parse_pareto(view s, const std::vector<candidates> &a,
                                        float token_penalty = 0.65f) {
    unsigned n = unsigned(s.size());
    std::vector<float> dp(n + 1);
    std::vector<match> choices(n);
    for (unsigned i = n; i-- > 0;) {
        float best = 1 + dp[i + 1];
        for (auto m : a[i]) {
            if (m.len < 4) continue;
            auto test = [&](unsigned k) {
                if (k < 4 || k > m.len) return;
                float cost = 3 + float(k >= 19) + float(k >= 147);
                cost += token_penalty * (1 + float(m.dist < 8 && m.dist != 1) * 2 + float(k > 16) * 0.4f);
                cost += dp[i + k];
                if (cost < best) {
                    best = cost;
                    choices[i] = {k, m.dist};
                }
            };
            for (unsigned k = 4; k <= std::min(24u, m.len); ++k)
                test(k);
            for (unsigned k : {32u, 64u, 128u, 146u, 255u, 512u, 1024u})
                test(k);
            test(m.len);
        }
        dp[i] = best;
    }
    std::vector<phrase> p;
    unsigned i = 0, anchor = 0;
    while (i < n) {
        auto m = choices[i];
        if (m.len) {
            p.push_back({anchor, i - anchor, m.len, m.dist});
            i += m.len;
            anchor = i;
        } else
            ++i;
    }
    if (anchor < n) p.push_back({anchor, n - anchor, 0, 0});
    return p;
}
inline bytes lz(view s, const std::vector<phrase> &p, bool compact) {
    bytes cmd, lits;
    for (auto q : p) {
        unsigned ml = q.len ? q.len - 4 : 0;
        if (compact) {
            cmd.push_back(byte((std::min(q.lit, 15u) << 4) | std::min(ml, 15u)));
            cmd.push_back(byte(q.dist));
            cmd.push_back(byte(q.dist >> 8));
            if (q.lit >= 15) var(cmd, q.lit - 15);
            if (ml >= 15) var(cmd, ml - 15);
        } else {
            cmd.push_back(byte(std::min(q.lit, 255u)));
            cmd.push_back(byte(std::min(ml, 255u)));
            cmd.push_back(byte(q.dist));
            cmd.push_back(byte(q.dist >> 8));
            if (q.lit >= 255) var(cmd, q.lit - 255);
            if (ml >= 255) var(cmd, ml - 255);
        }
        lits.insert(lits.end(), s.begin() + q.start, s.begin() + q.start + q.lit);
    }
    bytes r{byte(compact ? mode::compact_lz : mode::fixed_lz)};
    put32(r, unsigned(cmd.size()));
    r.insert(r.end(), cmd.begin(), cmd.end());
    r.insert(r.end(), lits.begin(), lits.end());
    return r;
}
// Repeat-distance token format: 3-bit literal length, 3-bit match length, 2-bit distance class.
inline bytes lz_short(view s, const std::vector<phrase> &p) {
    bytes cmd, lits;
    unsigned last = 0;
    for (auto q : p) {
        unsigned ml = q.len ? q.len - 4 : 0;
        unsigned dc = q.dist == last && q.dist ? 0 : q.dist <= 255 ? 1 : q.dist <= 65535 ? 2 : 3;
        cmd.push_back(byte((std::min(q.lit, 7u) << 5) | (std::min(ml, 7u) << 2) | dc));
        if (dc)
            for (unsigned j = 0; j < dc; ++j)
                cmd.push_back(byte(q.dist >> (8 * j)));
        if (q.lit >= 7) var(cmd, q.lit - 7);
        if (ml >= 7) var(cmd, ml - 7);
        if (q.dist) last = q.dist;
        lits.insert(lits.end(), s.begin() + q.start, s.begin() + q.start + q.lit);
    }
    bytes r{byte(mode::short_lz)};
    put32(r, unsigned(cmd.size()));
    r.insert(r.end(), cmd.begin(), cmd.end());
    r.insert(r.end(), lits.begin(), lits.end());
    return r;
}
inline bytes delta_encode(view s, unsigned lag) {
    bytes r{byte(mode::delta_mask), byte(std::countr_zero(lag))};
    r.insert(r.end(), s.begin(), s.begin() + lag);
    for (std::size_t i = lag; i < s.size(); i += 64) {
        auto n = std::min<std::size_t>(64, s.size() - i), at = r.size();
        r.resize(at + 8);
        std::uint64_t mask = 0;
        for (unsigned j = 0; j < n; ++j)
            if (s[i + j] != s[i + j - lag]) {
                mask |= std::uint64_t(1) << j;
                r.push_back(s[i + j]);
            }
        for (unsigned j = 0; j < 8; ++j)
            r[at + j] = byte(mask >> (8 * j));
    }
    return r;
}
inline bool delta_decode(view s, output o) noexcept {
    if (s.empty() || s[0] < 6 || s[0] > 10) return false;
    std::size_t lag = std::size_t(1) << s[0];
    s = s.subspan(1);
    if (lag > o.size() || lag > s.size()) return false;
    std::memcpy(o.data(), s.data(), lag);
    std::size_t p = lag;
    for (std::size_t i = lag; i < o.size(); i += 64) {
        auto n = std::min<std::size_t>(64, o.size() - i);
        if (s.size() - p < 8) return false;
        std::uint64_t mask;
        std::memcpy(&mask, s.data() + p, 8);
        if constexpr (std::endian::native == std::endian::big) mask = std::byteswap(mask);
        p += 8;
        auto k = std::size_t(std::popcount(mask));
        if (k > s.size() - p || (n < 64 && (mask >> n))) return false;
        std::memcpy(o.data() + i, o.data() + i - lag, n);
        while (mask) {
            auto bit = std::countr_zero(mask);
            o[i + bit] = s[p++];
            mask &= mask - 1;
        }
    }
    return p == s.size();
}
// Two-level sparse bitmap: group presence, group masks, non-zero bytes.
// A block-local periodic template: omit invariant bytes at each phase of a stride.
inline bytes periodic_encode(view s, unsigned stride) {
    if (s.size() < stride * 4) return {};
    std::array<byte, 1024> varies{};
    unsigned k = 0;
    for (std::size_t i = stride; i < s.size(); ++i) {
        auto j = i & (stride - 1);
        if (!varies[j] && s[i] != s[j]) {
            varies[j] = 1;
            if (++k * 4 > stride * 3) return {};
        }
    }
    bytes r{byte(mode::periodic), byte(std::countr_zero(stride))};
    r.insert(r.end(), s.begin(), s.begin() + stride);
    auto at = r.size();
    r.resize(at + stride / 8, 0);
    for (unsigned j = 0; j < stride; ++j)
        if (varies[j]) r[at + j / 8] |= byte(1u << (j % 8));
    for (std::size_t i = 0; i < s.size(); ++i)
        if (varies[i & (stride - 1)]) r.push_back(s[i]);
    return r;
}
inline bool periodic_decode(view s, output o) noexcept {
    if (s.empty() || s[0] < 6 || s[0] > 10) return false;
    std::size_t stride = std::size_t(1) << s[0];
    s = s.subspan(1);
    if (s.size() < stride + stride / 8 || o.size() < stride) return false;
    auto base = s.first(stride);
    auto masks = s.subspan(stride, stride / 8);
    auto values = s.subspan(stride + stride / 8);
    std::size_t p = 0;
    for (std::size_t i = 0; i < o.size(); i += 64) {
        auto j = i & (stride - 1), n = std::min<std::size_t>(64, o.size() - i);
        std::uint64_t mask;
        std::memcpy(&mask, masks.data() + j / 8, 8);
        if constexpr (std::endian::native == std::endian::big) mask = std::byteswap(mask);
        if (n < 64) mask &= (std::uint64_t(1) << n) - 1;
        auto k = std::size_t(std::popcount(mask));
        if (k > values.size() - p) return false;
        auto *dst = o.data() + i;
        auto *v = values.data() + p;
        if (n == 64 && mask == 0xffffffff00000000ULL) {
            std::memcpy(dst, base.data() + j, 32);
            std::memcpy(dst + 32, v, 32);
        } else if (n == 64 && mask == 0x00000000ffffffffULL) {
            std::memcpy(dst, v, 32);
            std::memcpy(dst + 32, base.data() + j + 32, 32);
        } else if (k == n) {
            std::memcpy(dst, v, n);
        } else {
            std::memcpy(dst, base.data() + j, n);
            if (k > 4 && std::popcount(mask & ~(mask << 1)) * 2u <= k)
                patch_runs(dst, v, mask);
            else
                while (mask) {
                    auto b = std::countr_zero(mask);
                    dst[b] = *v++;
                    mask &= mask - 1;
                }
        }

        p += k;
    }
    return p == values.size();
}
inline bytes sparse2_encode(view s) {
    bytes r{byte(mode::sparse2)};
    for (std::size_t i = 0; i < s.size(); i += 64) {
        auto n = std::min<std::size_t>(64, s.size() - i), at = r.size();
        r.push_back(0);
        unsigned group = 0;
        std::array<byte, 64> values{};
        unsigned k = 0;
        for (unsigned j = 0; j < n; j += 8) {
            unsigned mask = 0;
            for (unsigned b = 0; b < 8 && j + b < n; ++b)
                if (auto v = s[i + j + b]) {
                    mask |= 1u << b;
                    values[k++] = v;
                }
            if (mask) {
                group |= 1u << (j / 8);
                r.push_back(byte(mask));
            }
        }
        r[at] = byte(group);
        r.insert(r.end(), values.begin(), values.begin() + k);
    }
    return r;
}
inline constexpr auto sparse_group_table = [] consteval {
    std::array<std::array<unsigned char, 8>, 256> a{};
    for (unsigned m = 0; m < 256; ++m) {
        unsigned rank = 0;
        for (unsigned j = 0; j < 8; ++j)
            if (m & (1u << j)) a[m][rank++] = static_cast<unsigned char>(8 * j);
    }
    return a;
}();
inline bool sparse2_decode(view s, output o) noexcept {
    std::size_t p = 0;
    for (std::size_t i = 0; i < o.size(); i += 64) {
        auto n = std::min<std::size_t>(64, o.size() - i);
        if (p == s.size()) return false;
        unsigned group = s[p++];
        auto m = std::size_t(std::popcount(group));
        if (m > s.size() - p) return false;
        std::uint64_t mask = 0;
        if (m == 1)
            mask = std::uint64_t(s[p]) << (std::countr_zero(group) * 8);
        else
            for (std::size_t j = 0; j < m; ++j)
                mask |= std::uint64_t(s[p + j]) << sparse_group_table[group][j];
        p += m;
        auto k = std::size_t(std::popcount(mask));
        if (k > s.size() - p || (n < 64 && (mask >> n))) return false;
        if (n == 64)
            std::memset(o.data() + i, 0, 64);
        else
            std::memset(o.data() + i, 0, n);
        while (mask) {
            auto j = std::countr_zero(mask);
            o[i + j] = s[p++];
            mask &= mask - 1;
        }
    }
    return p == s.size();
}
inline bytes for_encode(view s) {
    bytes r{byte(mode::for32)};
    for (std::size_t i = 0; i < s.size(); i += 64) {
        auto n = std::min<std::size_t>(16, (s.size() - i) / 4);
        unsigned lo = ~0u, hi = 0;
        for (unsigned j = 0; j < n; ++j) {
            auto x = get32(s.data() + i + j * 4);
            lo = std::min(lo, x);
            hi = std::max(hi, x);
        }
        unsigned w = std::bit_width(hi - lo);
        r.push_back(byte(w));
        put32(r, lo);
        std::uint64_t acc = 0;
        unsigned bits = 0;
        for (unsigned j = 0; j < n; ++j) {
            acc |= std::uint64_t(get32(s.data() + i + j * 4) - lo) << bits;
            bits += w;
            while (bits >= 8) {
                r.push_back(byte(acc));
                acc >>= 8;
                bits -= 8;
            }
        }
        if (bits) r.push_back(byte(acc));
    }
    return r;
}
template <unsigned W, unsigned I> inline std::uint32_t unpack_value(const byte *p) noexcept {
    constexpr unsigned bit = I * W, shift = bit % 8, count = (shift + W + 7) / 8;
    constexpr auto mask = (std::uint64_t(1) << W) - 1;
    return std::uint32_t((load_le<count>(p + bit / 8) >> shift) & mask);
}
template <unsigned W, std::size_t... I>
inline void unpack_small8(const byte *p, byte *dst, std::uint32_t base, std::index_sequence<I...>) noexcept {
    const auto v = load_le<W>(p);
    constexpr auto mask = (std::uint64_t(1) << W) - 1;
    // Separate low/high groups so the compiler can use independent 32-bit lanes.
    constexpr unsigned mid = 4 * W;
    const auto lo = std::uint32_t(v);
    const auto hi = std::uint32_t(v >> mid);
    constexpr std::array<unsigned, 4> shifts{0, W, 2 * W, 3 * W};
    for (unsigned j = 0; j < 4; ++j)
        store_unpacked32(dst + 4 * j, base + ((lo >> shifts[j]) & std::uint32_t(mask)));
    for (unsigned j = 0; j < 4; ++j)
        store_unpacked32(dst + 16 + 4 * j, base + ((hi >> shifts[j]) & std::uint32_t(mask)));
}
template <unsigned W, std::size_t... I>
inline void unpack_full(const byte *p, byte *dst, std::uint32_t base, std::index_sequence<I...>) noexcept {
    if constexpr (W == 0) {
        for (unsigned j = 0; j < 16; ++j)
            store_unpacked32(dst + 4 * j, base);
    } else if constexpr (W <= 8) {
        unpack_small8<W>(p, dst, base, std::make_index_sequence<8>{});
        unpack_small8<W>(p + W, dst + 32, base, std::make_index_sequence<8>{});
    } else {
        (store_unpacked32(dst + 4 * I, base + unpack_value<W, I>(p)), ...);
    }
}
template <unsigned W> inline void unpack16(const byte *p, byte *dst, std::uint32_t base) noexcept {
    unpack_full<W>(p, dst, base, std::make_index_sequence<16>{});
}
inline void unpack_dispatch(unsigned w, const byte *p, byte *dst, std::uint32_t base) noexcept {
    switch (w) {
    case 0:
        unpack16<0>(p, dst, base);
        break;
    case 1:
        unpack16<1>(p, dst, base);
        break;
    case 2:
        unpack16<2>(p, dst, base);
        break;
    case 3:
        unpack16<3>(p, dst, base);
        break;
    case 4:
        unpack16<4>(p, dst, base);
        break;
    case 5:
        unpack16<5>(p, dst, base);
        break;
    case 6:
        unpack16<6>(p, dst, base);
        break;
    case 7:
        unpack16<7>(p, dst, base);
        break;
    case 8:
        unpack16<8>(p, dst, base);
        break;
    case 9:
        unpack16<9>(p, dst, base);
        break;
    case 10:
        unpack16<10>(p, dst, base);
        break;
    case 11:
        unpack16<11>(p, dst, base);
        break;
    case 12:
        unpack16<12>(p, dst, base);
        break;
    case 13:
        unpack16<13>(p, dst, base);
        break;
    case 14:
        unpack16<14>(p, dst, base);
        break;
    case 15:
        unpack16<15>(p, dst, base);
        break;
    case 16:
        unpack16<16>(p, dst, base);
        break;
    case 17:
        unpack16<17>(p, dst, base);
        break;
    case 18:
        unpack16<18>(p, dst, base);
        break;
    case 19:
        unpack16<19>(p, dst, base);
        break;
    case 20:
        unpack16<20>(p, dst, base);
        break;
    case 21:
        unpack16<21>(p, dst, base);
        break;
    case 22:
        unpack16<22>(p, dst, base);
        break;
    case 23:
        unpack16<23>(p, dst, base);
        break;
    case 24:
        unpack16<24>(p, dst, base);
        break;
    case 25:
        unpack16<25>(p, dst, base);
        break;
    case 26:
        unpack16<26>(p, dst, base);
        break;
    case 27:
        unpack16<27>(p, dst, base);
        break;
    case 28:
        unpack16<28>(p, dst, base);
        break;
    case 29:
        unpack16<29>(p, dst, base);
        break;
    case 30:
        unpack16<30>(p, dst, base);
        break;
    case 31:
        unpack16<31>(p, dst, base);
        break;
    case 32:
        unpack16<32>(p, dst, base);
        break;
    }
}
inline bool for_decode(view s, output o) noexcept {
    if (o.empty() || o.size() % 4) return false;
    std::size_t p = 0, i = 0;
    for (; o.size() - i >= 64; i += 64) {
        if (s.size() - p < 5) return false;
        unsigned w = s[p];
        if (w > 32) return false;
        std::size_t nb = 5 + 2 * w;
        if (nb > s.size() - p) return false;
        auto base = get32(s.data() + p + 1);
        auto *src = s.data() + p + 5;
        auto *dst = o.data() + i;
        if (w == 5)
            unpack16<5>(src, dst, base);
        else if (w == 4)
            unpack16<4>(src, dst, base);
        else
            unpack_dispatch(w, src, dst, base);
        p += nb;
    }
    if (i < o.size()) {
        auto n = (o.size() - i) / 4;
        if (s.size() - p < 5) return false;
        unsigned w = s[p++];
        if (w > 32) return false;
        auto base = get32(s.data() + p);
        p += 4;
        auto nb = (n * w + 7) / 8;
        if (nb > s.size() - p) return false;
        std::uint64_t mask = (std::uint64_t(1) << w) - 1, acc = 0;
        unsigned bits = 0;
        for (unsigned j = 0; j < n; ++j) {
            while (bits < w) {
                acc |= std::uint64_t(s[p++]) << bits;
                bits += 8;
            }
            store_unpacked32(o.data() + i + j * 4, base + std::uint32_t(acc & mask));
            acc >>= w;
            bits -= w;
        }
    }
    return p == s.size();
}
inline void copy_match(byte *dst, std::size_t len, std::size_t d) noexcept {
    if (d >= len) {
        std::memcpy(dst, dst - d, len);
        return;
    }
    if (d == 1) {
        std::memset(dst, dst[-1], len);
        return;
    }
    if (d >= 64) {
        while (len >= 64) {
            std::memcpy(dst, dst - d, 64);
            dst += 64;
            len -= 64;
        }
    }
    if (d >= 32) {
        while (len >= 32) {
            std::memcpy(dst, dst - d, 32);
            dst += 32;
            len -= 32;
        }
    }
    if (d >= 16) {
        while (len >= 16) {
            std::memcpy(dst, dst - d, 16);
            dst += 16;
            len -= 16;
        }
        if (len) std::memcpy(dst, dst - d, len);
        return;
    }
    std::memcpy(dst, dst - d, d);
    std::size_t k = d;
    while (k < len) {
        auto t = std::min(k, len - k);
        std::memcpy(dst + k, dst, t);
        k += t;
    }
}
template <bool compact, unsigned Batch, bool Wide> inline bool decode_bulk(view s, output out) noexcept {
    if (s.size() < 4) return false;
    std::size_t cs = get32(s.data());
    if (cs > s.size() - 4) return false;
    auto c = s.subspan(4, cs);
    auto l = s.subspan(4 + cs);
    std::size_t cp = 0, lp = 0, op = 0;
    constexpr unsigned lim = compact ? compact_length_escape : 255;
    while (cp < c.size()) {
        constexpr unsigned stride = compact ? 3 : 4;
        if constexpr (Batch != 0)
            if (c.size() - cp >= Batch * stride + (compact ? 1 : 0) &&
                l.size() - lp >= Batch * batch_literal_copy &&
                out.size() - op >= Batch * batch_output_reserve) {
                auto batch = [&]<bool Past>() {
                    unsigned k = 0;
                    for (; k < Batch; ++k) {
                        auto x = get32(c.data() + cp);
                        unsigned ll, ml, d;
                        if constexpr (compact) {
                            ll = (x >> 4) & 15;
                            ml = x & 15;
                            d = (x >> 8) & 65535;
                        } else {
                            ll = x & 255;
                            ml = (x >> 8) & 255;
                            d = x >> 16;
                        }
                        if (ll > batch_literal_limit || ml > batch_match_limit ||
                            d < (Wide ? batch_min_distance : 8u))
                            break;
                        if constexpr (!Past)
                            if (d > op + ll) break;
                        auto q = out.data() + op;
                        std::memcpy(q, l.data() + lp, batch_literal_copy);
                        q += ll;
                        if constexpr (Wide)
                            std::memcpy(q, q - d, batch_match_copy);
                        else {
                            std::memcpy(q, q - d, 8);
                            std::memcpy(q + 8, q + 8 - d, 8);
                        }
                        op += ll + ml + 4;
                        lp += ll;
                        cp += stride;
                    }
                    return k;
                };
                auto count =
                    op >= 65535 ? batch.template operator()<true>() : batch.template operator()<false>();
                if (count == Batch || cp == c.size()) continue;
            }
        if (c.size() - cp < (compact ? 3 : 4)) return false;
        unsigned ll, ml, d;
        if constexpr (compact) {
            unsigned x = c[cp++];
            ll = x >> 4;
            ml = x & 15;
            d = unsigned(c[cp]) | (unsigned(c[cp + 1]) << 8);
            cp += 2;
        } else {
            auto x = get32(c.data() + cp);
            cp += 4;
            ll = x & 255;
            ml = (x >> 8) & 255;
            d = x >> 16;
        }
        // Bounded speculative copies for frequent short phrases. No external padding needed.
        if (ll < lim && ml < lim && ll <= 8 && ml <= 12 && d >= 8 && d <= op + ll && l.size() - lp >= 8 &&
            out.size() - op >= ll + 16) {
            auto *q = out.data() + op;
            std::memcpy(q, l.data() + lp, 8);
            q += ll;
            if (d >= 16)
                std::memcpy(q, q - d, 16);
            else {
                std::memcpy(q, q - d, 8);
                std::memcpy(q + 8, q + 8 - d, 8);
            }
            op += ll + ml + 4;
            lp += ll;
            continue;
        }
        unsigned e;
        if (ll == lim) {
            if (!unvar(c, cp, e)) return false;
            ll += e;
        }
        if (ml == lim) {
            if (!unvar(c, cp, e)) return false;
            ml += e;
        }
        if (ll > l.size() - lp || ll > out.size() - op) return false;
        if (ll) {
            if (ll <= 8 && l.size() - lp >= 8 && out.size() - op >= 8)
                std::memcpy(out.data() + op, l.data() + lp, 8);
            else
                std::memcpy(out.data() + op, l.data() + lp, ll);
            op += ll;
            lp += ll;
        }
        if (!d) {
            if (ml || cp != c.size() || !ll) return false;
            break;
        }
        ml += 4;
        if (d > op || ml > out.size() - op) return false;
        if (d >= 8 && ml <= 16 && out.size() - op >= 16) {
            auto *q = out.data() + op;
            if (d >= 16)
                std::memcpy(q, q - d, 16);
            else {
                std::memcpy(q, q - d, 8);
                std::memcpy(q + 8, q + 8 - d, 8);
            }
        } else
            copy_match(out.data() + op, ml, d);
        op += ml;
    }
    return op == out.size() && lp == l.size();
}
inline bool decode_short(view s, output out) noexcept {
    if (s.size() < 4) return false;
    std::size_t cs = get32(s.data());
    if (cs > s.size() - 4) return false;
    auto c = s.subspan(4, cs);
    auto l = s.subspan(4 + cs);
    std::size_t cp = 0, lp = 0, op = 0;
    unsigned last = 0;
    while (cp < c.size()) {
        unsigned x = c[cp++], ll = x >> 5, ml = (x >> 2) & 7, dc = x & 3, d = last;
        if (dc) {
            if (c.size() - cp < dc) return false;
            d = c[cp++];
            if (dc >= 2) d |= unsigned(c[cp++]) << 8;
            if (dc == 3) d |= unsigned(c[cp++]) << 16;
        }
        if (ll < 7 && ml < 7 && d >= 8 && d <= op + ll && l.size() - lp >= 8 && out.size() - op >= ll + 16) {
            auto *q = out.data() + op;
            std::memcpy(q, l.data() + lp, 8);
            q += ll;
            if (d >= 16)
                std::memcpy(q, q - d, 16);
            else {
                std::memcpy(q, q - d, 8);
                std::memcpy(q + 8, q + 8 - d, 8);
            }
            op += ll + ml + 4;
            lp += ll;
            last = d;
            continue;
        }
        unsigned e;
        if (ll == 7) {
            if (!unvar(c, cp, e)) return false;
            ll += e;
        }
        if (ml == 7) {
            if (!unvar(c, cp, e)) return false;
            ml += e;
        }
        if (ll > l.size() - lp || ll > out.size() - op) return false;
        if (ll) {
            if (ll <= 8 && l.size() - lp >= 8 && out.size() - op >= 8)
                std::memcpy(out.data() + op, l.data() + lp, 8);
            else
                std::memcpy(out.data() + op, l.data() + lp, ll);
            op += ll;
            lp += ll;
        }
        if (!d) {
            if (ml || cp != c.size() || !ll) return false;
            break;
        }
        ml += 4;
        if (d > op || ml > out.size() - op) return false;
        if (d >= 8 && ml <= 16 && out.size() - op >= 16) {
            auto *q = out.data() + op;
            if (d >= 16)
                std::memcpy(q, q - d, 16);
            else {
                std::memcpy(q, q - d, 8);
                std::memcpy(q + 8, q + 8 - d, 8);
            }
        } else
            copy_match(out.data() + op, ml, d);
        op += ml;
        last = d;
    }
    return op == out.size() && lp == l.size();
}
// A single hash probe per visited position, adaptive skipping of literal runs.
inline bytes encode_ultra_fast(view s) {
    bytes raw{byte(mode::raw)};
    raw.insert(raw.end(), s.begin(), s.end());
    if (s.empty()) return raw;
    if (std::all_of(s.begin(), s.end(), [&](byte x) { return x == s[0]; })) return {byte(mode::fill), s[0]};
    if (s.size() < 16) return raw;
    std::array<unsigned, 16384> head{};
    std::vector<phrase> phrases;
    unsigned i = 0, anchor = 0, n = unsigned(s.size()), miss = 0;
    while (i + 4 <= n) {
        unsigned h = hash(s.data() + i) & 16383u;
        unsigned old = head[h];
        head[h] = i + 1;
        if (old) {
            unsigned j = old - 1, d = i - j;
            if (d && d <= 65535 && get32(s.data() + i) == get32(s.data() + j)) {
                unsigned k = length(s, i, j);
                if (k >= 5) {
                    phrases.push_back({anchor, i - anchor, k, d});
                    i += k;
                    anchor = i;
                    miss = 0;
                    if (i >= 2 && i + 2 <= n) head[hash(s.data() + i - 2) & 16383u] = i - 1;
                    continue;
                }
            }
        }
        i += 1 + std::min(miss++ / 64u, 15u);
    }
    if (anchor < n) phrases.push_back({anchor, n - anchor, 0, 0});
    if (phrases.size() == 1 && !phrases[0].len) return raw;
    auto r = lz(s, phrases, true);
    return r.size() < raw.size() ? std::move(r) : std::move(raw);
}
#include "paired.inl"
#include "entropy.inl"
} // namespace detail
// Independently encoded block. Size is external; output must be exact and nonoverlapping.
template <level lev> inline bytes compress_base(view s) {
    if constexpr (lev == level::selective) return compress_base<level::balanced>(s);
    if (s.size() > max_chunk_size) return {};
    if constexpr (lev == level::ultra_fast) return detail::encode_ultra_fast(s);
    if constexpr (lev == level::ultra_dense) {
        auto best = compress_base<level::dense>(s);
        if (s.size() < 4 || best[0] == byte(mode::fill)) return best;
        auto offer = [&](bytes r) {
            if (r.size() < best.size()) best = std::move(r);
        };
        auto m = detail::find_matches(s, level::dense, 512);
        auto p = detail::parse(s, m, level::dense, true);
        offer(detail::lz(s, p, true));
        offer(detail::lz(s, p, false));
        offer(detail::lz_short(s, p));
        return best;
    }
    bytes best{byte(mode::raw)};
    best.insert(best.end(), s.begin(), s.end());
    if (s.empty()) return best;
    auto offer = [&](bytes r) {
        if (r.size() < best.size()) best = std::move(r);
    };
    if (std::all_of(s.begin(), s.end(), [&](byte x) { return x == s[0]; })) return {byte(mode::fill), s[0]};
    std::array<int, 256> map;
    map.fill(-1);
    std::array<byte, 16> pal{};
    unsigned k = 0, nonzero = 0;
    for (byte x : s) {
        nonzero += x != 0;
        if (map[x] < 0 && k < 17) {
            if (k < 16) {
                map[x] = int(k);
                pal[k] = x;
            }
            ++k;
        }
    }
    if (k <= 16) {
        bytes r{byte(mode::palette4)};
        r.insert(r.end(), pal.begin(), pal.end());
        for (std::size_t i = 0; i < s.size(); i += 2)
            r.push_back(byte(map[s[i]] | ((i + 1 < s.size() ? map[s[i + 1]] : 0) << 4)));
        offer(std::move(r));
    }
    if (1 + (s.size() + 7) / 8 + nonzero < best.size()) {
        bytes r(1 + (s.size() + 7) / 8, 0);
        r[0] = byte(mode::sparse);
        for (std::size_t i = 0; i < s.size(); ++i)
            if (s[i]) {
                r[1 + i / 8] |= byte(1u << (i % 8));
                r.push_back(s[i]);
            }
        offer(std::move(r));
    }
    if (nonzero < s.size() / 5) offer(detail::sparse2_encode(s));
    auto m = detail::find_matches(s, lev);
    auto p = detail::parse(s, m, lev);
    offer(detail::lz(s, p, false));
    if constexpr (lev != level::fast) {
        offer(detail::lz(s, p, true));
        auto r = detail::lz_short(s, p);
        if (lev == level::dense || r.size() * 100 < best.size() * 90) offer(std::move(r));
    }
    if (s.size() >= 256) {
        for (unsigned stride : {64u, 128u, 256u, 512u, 1024u}) {
            auto r = detail::periodic_encode(s, stride);
            if (!r.empty()) offer(std::move(r));
        }
        for (unsigned lag : {64u, 128u, 256u, 512u, 1024u})
            if (s.size() > lag) {
                unsigned equal = 0, total = 0;
                auto end = std::min<std::size_t>(s.size(), lag + 8192);
                for (std::size_t i = lag; i < end; ++i) {
                    equal += s[i] == s[i - lag];
                    ++total;
                }
                if (equal * 8 > total * 3) offer(detail::delta_encode(s, lag));
            }
        if (s.size() % 4 == 0) {
            unsigned good = 0, total = 0;
            auto end = std::min<std::size_t>(s.size(), 8192);
            for (std::size_t i = 0; i + 64 <= end; i += 64) {
                unsigned lo = ~0u, hi = 0;
                for (unsigned j = 0; j < 16; ++j) {
                    auto x = detail::get32(s.data() + i + 4 * j);
                    lo = std::min(lo, x);
                    hi = std::max(hi, x);
                }
                good += std::bit_width(hi - lo) <= 20;
                ++total;
            }
            if (good * 2 > total) offer(detail::for_encode(s));
        }
    }
    return best;
}
// Production encoder: Pareto candidate selection for balanced; old wire format.
template <level lev> inline bytes compress_legacy(view s) {
    if constexpr (lev == level::selective) return compress_legacy<level::balanced>(s);
    auto best = compress_base<lev>(s);
    if (best.empty() || s.size() < 4) return best;
    if constexpr (lev == level::balanced) {
        auto m = mode(best[0]);
        if (m == mode::fixed_lz || m == mode::compact_lz || m == mode::short_lz) {
            auto p = detail::parse_pareto(s, detail::find_pareto(s));
            auto r = detail::lz(s, p, true);
            if (r.size() < best.size()) best = std::move(r);
        }
    } else if constexpr (lev == level::dense || lev == level::ultra_dense) {
        auto r = compress_legacy<level::balanced>(s);
        if (r.size() < best.size()) best = std::move(r);
    }
    return best;
}
template <level Lev> [[nodiscard]] inline bytes compress(view s) {
    if constexpr (Lev == level::fast || Lev == level::ultra_fast) return compress_legacy<Lev>(s);
    auto prev = compress_legacy<level::balanced>(s);
    bytes dense;
    constexpr bool need_dense = Lev == level::dense || Lev == level::ultra_dense;
    auto best = detail::paired::refit(s, std::move(prev), need_dense ? &dense : nullptr);
    if constexpr (Lev == level::selective) return detail::entropy::selective<17>(std::move(best));
    if constexpr (need_dense) {
        if (best.empty() || s.size() < 128 || best[0] == byte(mode::fill)) return best;
        auto offer = [&](bytes candidate) {
            if (!candidate.empty() && candidate.size() < best.size()) best = std::move(candidate);
        };
        if constexpr (Lev == level::ultra_dense) offer(detail::entropy::encode(best));
        offer(std::move(dense));
        offer(compress_base<Lev>(s));
    }
    return best;
}
namespace detail {
// Do not discard good matches to save a few commands. If the original
// bytes fit the requested budget, a RAW block avoids parsing altogether.
template <unsigned Growth> inline bytes prefer_raw(view src, bytes best) {
    if (best.empty() || src.size() < 4 || best[0] == byte(mode::fill) || best[0] == byte(mode::raw))
        return best;
    if (src.size() + 1 > best.size() + best.size() * Growth / 100) return best;
    bytes raw(src.size() + 1);
    raw[0] = byte(mode::raw);
    std::memcpy(raw.data() + 1, src.data(), src.size());
    return raw;
}
// Relative work units for valid internally generated candidates, not CPU cycles.
inline double estimate_decode_work(view b, std::size_t n) noexcept {
    if (b.empty()) return std::numeric_limits<double>::infinity();
    if (b[0] >= paired::tag && b[0] <= paired::tag + 3) return 0.10 * n + paired::workcost(b) * 0.22 + 10;
    if (b[0] == byte(mode::entropy)) return 0.55 * n + 5.0 * get32(b.data() + 3) + 500;
    switch (mode(b[0])) {
    case mode::raw:
        return 0.12 * n + 8;
    case mode::fill:
        return 0.08 * n + 8;
    case mode::palette4:
        return 0.55 * n + 512;
    case mode::periodic:
        return 0.24 * n + 2.0 * b.size();
    case mode::for32:
        return 1.1 * n + 16;
    case mode::sparse:
    case mode::sparse2:
        return 0.55 * n + 2.2 * b.size();
    case mode::delta_mask:
        return 0.3 * n + 2.0 * b.size();
    default:
        break;
    }
    if (b.size() < 5) return std::numeric_limits<double>::infinity();
    const auto kind = mode(b[0]);
    const auto cs = get32(b.data() + 1);
    if (cs > b.size() - 5) return std::numeric_limits<double>::infinity();
    auto c = b.subspan(5, cs);
    std::size_t p = 0;
    unsigned last = 0;
    double work = 0.16 * n + 8;
    while (p < c.size()) {
        unsigned ll = 0, ml = 0, d = 0, lim = 0;
        if (kind == mode::short_lz) {
            unsigned x = c[p++], dc = x & 3;
            ll = x >> 5;
            ml = (x >> 2) & 7;
            lim = 7;
            d = last;
            if (dc) {
                if (dc > c.size() - p) return std::numeric_limits<double>::infinity();
                d = 0;
                for (unsigned i = 0; i < dc; ++i)
                    d |= unsigned(c[p++]) << (8 * i);
            }
            last = d;
            work += 4;
        } else if (kind == mode::compact_lz) {
            if (c.size() - p < 3) return std::numeric_limits<double>::infinity();
            unsigned x = c[p++];
            ll = x >> 4;
            ml = x & 15;
            lim = 15;
            d = unsigned(c[p]) | (unsigned(c[p + 1]) << 8);
            p += 2;
        } else if (kind == mode::fixed_lz) {
            if (c.size() - p < 4) return std::numeric_limits<double>::infinity();
            auto x = get32(c.data() + p);
            ll = x & 255;
            ml = (x >> 8) & 255;
            d = x >> 16;
            lim = 255;
            p += 4;
        } else
            return std::numeric_limits<double>::infinity();
        unsigned e;
        bool extension = ll == lim || ml == lim;
        if (ll == lim) {
            if (!unvar(c, p, e)) return std::numeric_limits<double>::infinity();
            ll += e;
            work += 3;
        }
        if (ml == lim) {
            if (!unvar(c, p, e)) return std::numeric_limits<double>::infinity();
            ml += e;
            work += 3;
        }
        work += (!extension && ll <= batch_literal_limit && ml <= batch_match_limit &&
                 d >= batch_min_distance && kind != mode::short_lz)
                    ? 5
                    : 12;
        if (d && d < ml + 4 && d != 1) work += 3;
    }
    return work;
}
} // namespace detail
// Growth is relative to the original encoder at the selected level, per block.
// A speed preference is heuristic, not a speed guarantee. No runtime timing.
template <level Lev, decode_goal Goal, unsigned MaxGrowthPct = default_growth_pct<Goal>>
[[nodiscard]] inline bytes compress(view s) {
    static_assert(MaxGrowthPct <= 1000, "MaxGrowthPct must be in [0,1000]");
    auto best = compress<Lev>(s);
    if constexpr (Goal == decode_goal::balanced) return best;
    if constexpr (Lev == level::balanced && Goal == decode_goal::fast)
        return detail::prefer_raw<MaxGrowthPct>(s, std::move(best));
    if (best.empty() || s.size() < 4 || best[0] == byte(mode::fill)) return best;
    const auto limit = std::min(s.size() + 1, best.size() + best.size() * MaxGrowthPct / 100);
    double score = detail::estimate_decode_work(best, s.size());
    auto offer = [&](bytes r) {
        if (r.empty() || r.size() > limit) return;
        auto v = detail::estimate_decode_work(r, s.size());
        if (v < score || (v == score && r.size() < best.size())) {
            score = v;
            best = std::move(r);
        }
    };
    if (s.size() + 1 <= limit) {
        bytes raw{byte(mode::raw)};
        raw.insert(raw.end(), s.begin(), s.end());
        offer(std::move(raw));
        return best;
    }
    if constexpr (Lev != level::ultra_fast) {
        offer(detail::encode_ultra_fast(s));
        if constexpr (Lev != level::fast) {
            auto m = detail::find_matches(s, level::fast);
            auto p = detail::parse(s, m, level::fast);
            offer(detail::lz(s, p, true));
            offer(detail::lz(s, p, false));
            auto a = detail::find_pareto(s);
            constexpr float penalty = Goal == decode_goal::fast ? 2.5f : 6.0f;
            auto q = detail::parse_pareto(s, a, penalty);
            offer(detail::lz(s, q, true));
            offer(detail::lz(s, q, false));
            offer(detail::paired::reencode(s, q));
        }
    }
    return best;
}
inline bytes compress_base(view s, level lev = level::balanced) {
    switch (lev) {
    case level::selective:
        return compress_base<level::selective>(s);
    case level::ultra_fast:
        return compress_base<level::ultra_fast>(s);
    case level::fast:
        return compress_base<level::fast>(s);
    case level::balanced:
        return compress_base<level::balanced>(s);
    case level::dense:
        return compress_base<level::dense>(s);
    case level::ultra_dense:
        return compress_base<level::ultra_dense>(s);
    }
    return {};
}
inline bytes compress(view s, level lev = level::balanced) {
    switch (lev) {
    case level::selective:
        return compress<level::selective>(s);
    case level::ultra_fast:
        return compress<level::ultra_fast>(s);
    case level::fast:
        return compress<level::fast>(s);
    case level::balanced:
        return compress<level::balanced>(s);
    case level::dense:
        return compress<level::dense>(s);
    case level::ultra_dense:
        return compress<level::ultra_dense>(s);
    }
    return {};
}
template <unsigned BatchSize> [[nodiscard]] inline bool decompress(view s, output o) noexcept {
    static_assert(BatchSize <= max_batch_size, "LZPB batch size must be in [0, 128]");
    if (s.empty() || o.size() > max_chunk_size) return false;
    const auto whole = s;
    auto md = mode(s[0]);
    s = s.subspan(1);
    switch (md) {
    case mode::pairs:
    case mode::pairs_ascii:
    case mode::pairs_patch:
    case mode::pairs_patch_ascii:
        return detail::paired::decode<BatchSize>(whole, o);
    case mode::entropy:
        return detail::entropy::decode<BatchSize>(s, o);
    case mode::raw:
        if (s.size() != o.size()) return false;
        if (!o.empty()) std::memcpy(o.data(), s.data(), o.size());
        return true;
    case mode::fill:
        if (s.size() != 1 || o.empty()) return false;
        std::memset(o.data(), s[0], o.size());
        return true;
    case mode::palette4: {
        if (s.size() != 16 + (o.size() + 1) / 2) return false;
        std::array<std::uint32_t, 256> table;
        for (unsigned i = 0; i < 256; ++i)
            table[i] = unsigned(s[i & 15]) | (unsigned(s[i >> 4]) << 8);
        auto *src = s.data() + 16;
        auto *dst = o.data();
        std::size_t i = 0, pairs = o.size() / 2;
        for (; i + 4 <= pairs; i += 4) {
            auto v = std::uint64_t(table[src[i]]) | (std::uint64_t(table[src[i + 1]]) << 16) |
                     (std::uint64_t(table[src[i + 2]]) << 32) | (std::uint64_t(table[src[i + 3]]) << 48);
            if constexpr (std::endian::native == std::endian::big) v = std::byteswap(v);
            std::memcpy(dst + 2 * i, &v, 8);
        }
        for (; i < pairs; ++i) {
            auto v = table[src[i]];
            dst[2 * i] = byte(v);
            dst[2 * i + 1] = byte(v >> 8);
        }
        if (o.size() % 2) o.back() = s[s.back() & 15];
        return true;
    }
    case mode::sparse: {
        auto masks = (o.size() + 7) / 8;
        if (s.size() < masks) return false;
        std::size_t p = masks;
        if (!o.empty()) std::memset(o.data(), 0, o.size());
        std::size_t i = 0;
        for (; i < masks; ++i) {
            unsigned mask = s[i];
            while (mask) {
                unsigned bit = std::countr_zero(mask);
                if (p == s.size() || 8 * i + bit >= o.size()) return false;
                o[8 * i + bit] = s[p++];
                mask &= mask - 1;
            }
        }
        return p == s.size();
    }
    case mode::periodic:
        return detail::periodic_decode(s, o);
    case mode::sparse2:
        return detail::sparse2_decode(s, o);
    case mode::short_lz:
        return detail::decode_short(s, o);
    case mode::delta_mask:
        return detail::delta_decode(s, o);
    case mode::for32:
        return detail::for_decode(s, o);
    case mode::fixed_lz:
        return detail::decode_bulk<false, BatchSize, true>(s, o);
    case mode::compact_lz:
        return detail::decode_bulk<true, BatchSize, true>(s, o);
    default:
        return false;
    }
}
[[nodiscard]] inline bool decompress(view s, output o) noexcept {
    return decompress<default_batch_size>(s, o);
}
inline constexpr std::size_t compress_bound(std::size_t n) noexcept {
    return n <= max_chunk_size ? n + 1 : 0;
}
} // namespace lzpb

namespace te {
namespace compression = ::lzpb;
namespace lzpb = ::lzpb;
namespace lzpb8 = ::lzpb;
} // namespace te
