// Included in lzpb::detail. Each command describes one literal run and one
// match. A final run of literals consumes the remainder without a command.
namespace paired {
struct codebook {
    unsigned stop;
    std::array<unsigned, 64> count{}, start{};
    std::array<unsigned, 16> short_counts{}, base{};
    std::array<unsigned, 256> lengths{};
    std::array<std::array<unsigned, 256>, 3> fast{};
    consteval codebook(unsigned rows, std::initializer_list<unsigned> sizes,
                       std::initializer_list<unsigned> local = {})
        : stop(rows - 1) {
        unsigned limit = local.size() ? 192 : 256;
        unsigned id = 0;
        auto add = [&](unsigned ll, unsigned ml, bool le, bool me) {
            if (id >= 256 || ml >= 192) throw "Invalid entry";
            lengths[id] = ll + (ml << 8) + (unsigned(le) << 16) + (unsigned(me) << 17);
            for (unsigned w = 0; w < 3; ++w) {
                unsigned lim = le || me || ml > (16u << w) ? 65535 : ml - 1;
                fast[w][id] = ll + ((ll + ml) << 8) + (lim << 16);
            }
            ++id;
        };
        for (unsigned l = 0; l <= stop; ++l) {
            unsigned n = sizes.size() == 0 ? limit / rows : l == stop ? limit - id : sizes.begin()[l];
            if (n == 0 || id + n > limit) throw "Invalid row";
            start[l] = id;
            count[l] = n;
            for (unsigned k = 0; k < n; ++k)
                add(l, 4 + k, l == stop, k + 1 == n);
        }
        if (id != limit) throw "Missing entries";
        unsigned l = 0;
        for (unsigned n : local) {
            base[l] = id;
            short_counts[l] = n;
            for (unsigned k = 0; k < n; ++k)
                add(l, k + 4, false, false);
            ++l;
        }
        if (id != 256) throw "Invalid alphabet";
    }
};
inline constexpr codebook books[]{
    {16, {}},
    {16, {48, 38, 28, 22, 18, 16, 14, 12, 10, 8, 7, 6, 5, 5, 4}},
    {8, {62, 62, 40, 28, 21, 15, 12}},
    {6, {62, 62, 62, 35, 19}},
    {32, {}},
    {16, {62, 46, 24, 18, 14, 12, 11, 10, 9, 8, 7, 7, 6, 6, 5}},
    {16, {34, 29, 25, 22, 20, 18, 16, 14, 12, 11, 10, 9, 8, 7, 6}},
    {8, {}},
    {4, {62, 62, 62}},
    {64, {}},
    {4, {105, 72, 48}},
    {3, {142, 80}},
    {16, {}, {24, 12, 8, 6, 4, 4, 3, 3}},
    {16, {35, 26, 21, 17, 14, 12, 11, 9, 8, 7, 6, 5, 4, 4, 3}, {32, 12, 6, 4, 4, 2, 2, 2}},
    {8, {54, 37, 29, 20, 16, 13, 11}, {32, 12, 6, 4, 4, 2, 2, 2}},
    {4, {62, 55, 45}, {44, 12, 5, 3}},
    {32, {}, {10, 8, 7, 6, 6, 5, 4, 4, 3, 3, 2, 2, 1, 1, 1, 1}},
    {16,
     {22, 20, 18, 16, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4},
     {10, 10, 8, 6, 5, 4, 4, 3, 3, 3, 2, 2, 1, 1, 1, 1}}};
constexpr unsigned short_begin = 12;
inline constexpr unsigned tag = unsigned(mode::pairs);
struct seq {
    unsigned ll, ml, d;
};
inline std::vector<seq> extract(view in) {
    auto c = in.subspan(5, get32(in.data() + 1));
    std::vector<seq> v;
    v.reserve(c.size() / 3);
    for (std::size_t p = 0; p < c.size();) {
        unsigned code = c[p++], ll = code >> 4, ml = 4 + (code & 15), d = unsigned(load_le<2>(c.data() + p)),
                 ext = 0;
        p += 2;
        if (ll == 15) {
            unvar(c, p, ext);
            ll += ext;
        }
        if (ml == 19) {
            unvar(c, p, ext);
            ml += ext;
        }
        if (d) v.push_back({ll, ml, d});
    }
    return v;
}
// The high bit of each of the first seven planes holds one bit of the eighth.
inline void pack7(bytes &result, view lits) {
    std::size_t k = lits.size() / 8, off = result.size();
    result.resize(off + lits.size() - k);
    auto *dst = result.data() + off;
    for (unsigned j = 0; j < 7; ++j)
        for (std::size_t i = 0; i < k; ++i)
            dst[j * k + i] = byte(lits[j * k + i] | ((lits[7 * k + i] >> j) << 7));
    if (lits.size() % 8) std::memcpy(dst + 7 * k, lits.data() + 8 * k, lits.size() % 8);
}
inline void unpack7(const byte *src, byte *dst, std::size_t n) {
    const auto k = n / 8;
    auto *last = dst + 7 * k;
    // Keep each pass contiguous. The first plane initializes the last row.
    for (unsigned j = 0; j < 7; ++j) {
        const auto *from = src + j * k;
        auto *to = dst + j * k;
        for (std::size_t i = 0; i < k; ++i) {
            unsigned v = from[i];
            to[i] = byte(v & 127);
            last[i] = byte((j ? last[i] : 0u) | ((v >> 7) << j));
        }
    }
    if (n % 8) std::memcpy(dst + 8 * k, src + 7 * k, n % 8);
}
struct plan {
    unsigned id = 0, saved = 0, ext = 0;
};
inline unsigned varcost(unsigned v) {
    return 1 + (v >= 128) + (v >= 16384) + (v >= 2097152);
}
inline bool nearby(const codebook &b, seq q) {
    return q.d <= 255 && q.ll < 16 && q.ml - 4 < b.short_counts[q.ll];
}
inline unsigned index_of(const codebook &b, unsigned ll, unsigned ml) {
    auto row = std::min(ll, b.stop);
    return b.start[row] + std::min(b.count[row] - 1, ml - 4);
}
inline plan select(const std::vector<seq> &seqs, bool dense) {
    plan best;
    int prev = std::numeric_limits<int>::max();
    for (unsigned id = 0; id < (dense ? std::size(books) : short_begin); ++id) {
        const auto &b = books[id];
        unsigned ext = 0, saved = 0, slow = 0;
        for (auto q : seqs) {
            if (id >= short_begin && nearby(b, q)) {
                ++saved;
                continue;
            }
            unsigned cap = 3 + b.count[std::min(q.ll, b.stop)];
            if (q.ll >= b.stop) ext += varcost(q.ll - b.stop);
            if (q.ml >= cap) ext += varcost(q.ml - cap);
            slow += (q.ll >= b.stop || q.ml >= cap);
        }
        int cost = static_cast<int>(ext + 4 * (id >= short_begin)) - int(saved) + (dense ? 0 : int(slow));
        if (cost < prev) {
            best = {id, saved, ext};
            prev = cost;
        }
    }
    return best;
}
// Recover unused codes for frequent escaped pairs. An override has a 3 byte cost.
inline bytes emit(const std::vector<seq> &seqs, view lits, plan q) {
    const auto &b = books[q.id];
    const bool local = q.id >= short_begin;
    std::array<unsigned, 256> used{};
    std::array<unsigned, 4096> freq{};
    std::array<unsigned short, 4096> change{};
    bytes patch;
    unsigned big = 0, medium = 0;
    for (auto [ll, ml, d] : seqs) {
        if (ml > 32 && ml <= 64 && d >= ml) ++big;
        if (ml > 16 && ml <= 32 && d >= ml) ++medium;
        if (local) continue;
        auto k = index_of(b, ll, ml);
        ++used[k];
        if ((b.lengths[k] >> 16) && ll < (b.stop > 16 ? 32 : 16) && ml < 128) ++freq[ll * 128 + ml];
    }
    if (!local) {
        std::vector<unsigned> candidates;
        for (unsigned k = 0; k < freq.size(); ++k)
            if (freq[k] >= 6) candidates.push_back(k);
        std::sort(candidates.begin(), candidates.end(),
                  [&](unsigned a, unsigned z) { return freq[a] != freq[z] ? freq[a] > freq[z] : a < z; });
        unsigned pos = 0;
        for (unsigned x : candidates) {
            while (pos < 256 && used[pos])
                ++pos;
            if (pos == 256 || patch.size() >= 384) break;
            patch.insert(patch.end(), {byte(pos), byte(x / 128), byte(x % 128)});
            change[x] = static_cast<unsigned short>(1 + pos++);
        }
    }
    const auto n = seqs.size();
    unsigned w = big * 32 > n ? 2u : (medium + big) * 48 > n ? 1u : 0u;
    bytes result{byte(tag), byte(q.id * 4 + w)};
    put32(result, unsigned(n));
    put32(result, unsigned(lits.size()));
    if (local) put32(result, unsigned(2 * n - q.saved));
    if (!patch.empty()) {
        result[0] += 2;
        result.push_back(byte(patch.size() / 3));
        result.insert(result.end(), patch.begin(), patch.end());
    }
    auto hdr = result.size();
    result.reserve(hdr + 3 * n - q.saved + q.ext + lits.size());
    result.resize(hdr + 3 * n - q.saved);
    std::size_t i = hdr, k = hdr + n;
    for (auto [ll, ml, d] : seqs) {
        unsigned over = ll < 32 && ml < 128 ? change[ll * 128 + ml] : 0;
        if (over) {
            result[i++] = byte(over - 1);
            result[k++] = byte(d);
            result[k++] = byte(d >> 8);
        } else if (local && nearby(b, {ll, ml, d})) {
            result[i++] = byte(b.base[ll] + ml - 4);
            result[k++] = byte(d);
        } else {
            auto row = std::min(ll, b.stop), cap = 3 + b.count[row];
            result[i++] = byte(index_of(b, ll, ml));
            result[k++] = byte(d);
            result[k++] = byte(d >> 8);
            if (ll >= b.stop) var(result, ll - b.stop);
            if (ml >= cap) var(result, ml - cap);
        }
    }
    if (lits.size() >= 64 && lits.size() <= 65536 &&
        std::ranges::all_of(lits, [](byte x) { return x < 128; })) {
        ++result[0];
        pack7(result, lits);
    } else
        result.insert(result.end(), lits.begin(), lits.end());
    return result;
}
template <unsigned W, unsigned L, bool Local, unsigned Batch = default_batch_size>
inline bool kernel(const unsigned *cold, const unsigned *table, view in, output dst, std::size_t n,
                   std::size_t l, std::size_t len, const byte *lit) {
    auto ext = in.subspan(n + len);
    const byte *cmd = in.data();
    const byte *offsets = cmd + n;
    auto *out = dst.data();
    std::size_t i = 0, op = 0, lp = 0, ep = 0, dp = 0;
    while (i < n) {
        if constexpr (Batch)
            if (n - i >= Batch && (!Local || len - dp >= 2 * Batch) && dst.size() - op >= Batch * (L + W) &&
                l - lp >= Batch * L) {
                auto run = [&]<bool Past>() {
                    for (unsigned j = 0; j < Batch; ++j) {
                        unsigned t = cmd[i];
                        unsigned x = table[t], d = load_le<2>(offsets + (Local ? dp : 2 * i));
                        const unsigned ll = x & 255;
                        if constexpr (Local) d &= (t >= 192 ? 255u : 65535u);
                        if (d <= (x >> 16)) [[unlikely]]
                            return false;
                        if constexpr (!Past)
                            if (d > op + ll) return false;
                        if constexpr (Local) dp += 1 + (t < 192);
                        auto *p = out + op;
                        std::memcpy(p, lit + lp, L);
                        p += ll;
                        // Actual match bytes are already available. Only the unused end
                        // of the fixed-size transfer can overlap, hence memmove.
                        std::memmove(p, p - d, W);
                        lp += ll;
                        op += (x >> 8) & 255;
                        ++i;
                    }
                    return true;
                };
                if (op >= 65535 ? run.template operator()<true>() : run.template operator()<false>())
                    continue;
            }
        unsigned t = cmd[i], x = cold[t], d;
        if constexpr (Local) {
            unsigned step = 1 + (t < 192);
            if (len - dp < step) return false;
            d = step == 1 ? offsets[dp] : load_le<2>(offsets + dp);
            dp += step;
        } else
            d = load_le<2>(offsets + 2 * i);
        ++i;
        unsigned ll = x & 255, ml = (x >> 8) & 255, v;
        if (x & 65536) {
            if (!unvar(ext, ep, v)) return false;
            ll += v;
        }
        if (x & 131072) {
            if (!unvar(ext, ep, v)) return false;
            ml += v;
        }
        if (ll > l - lp || ll > dst.size() - op) return false;
        if (ll <= 16 && l - lp >= 16 && dst.size() - op >= 16)
            std::memcpy(out + op, lit + lp, 16);
        else if (ll)
            std::memcpy(out + op, lit + lp, ll);
        op += ll;
        lp += ll;
        if (!d || d > op || ml > dst.size() - op) return false;
        if (d >= ml && ml <= 32 && dst.size() - op >= 32)
            std::memmove(out + op, out + op - d, 32);
        else if (d >= ml && ml <= 64 && dst.size() - op >= 64)
            std::memmove(out + op, out + op - d, 64);
        else
            copy_match(out + op, ml, d);
        op += ml;
    }
    if ((Local && dp != len) || ep != ext.size() || dst.size() - op != l - lp) return false;
    if (l > lp) std::memcpy(out + op, lit + lp, l - lp);
    return true;
}
template <unsigned Batch>
inline bool dispatch(unsigned id, unsigned w, view in, output dst, std::size_t n, std::size_t l,
                     std::size_t len, const byte *lit, view overrides) {
    auto &b = books[id];
    auto table = b.fast[w].data();
    const unsigned *cold = b.lengths.data();
    std::array<unsigned, 256> patched, slow;
    if (!overrides.empty()) {
        patched = b.fast[w];
        slow = b.lengths;
        for (std::size_t p = 0; p < overrides.size(); p += 3) {
            unsigned index = overrides[p], ll = overrides[p + 1], ml = overrides[p + 2];
            if (ll >= (b.stop > 16 ? 32 : 16) || ml < 4 || ml >= 128) return false;
            const unsigned lim = ml > (16u << w) ? 65535u : ml - 1;
            patched[index] = ll + ((ll + ml) << 8) + (lim << 16);
            slow[index] = ll + (ml << 8);
        }
        table = patched.data();
        cold = slow.data();
    }
    auto pick = [&]<unsigned L, bool Local>() {
        switch (w) {
        case 0:
            return kernel<16, L, Local, Batch>(cold, table, in, dst, n, l, len, lit);
        case 1:
            return kernel<32, L, Local, Batch>(cold, table, in, dst, n, l, len, lit);
        default:
            return kernel<64, L, Local, Batch>(cold, table, in, dst, n, l, len, lit);
        }
    };
    if (id >= short_begin)
        return b.stop > 16 ? pick.template operator()<32, true>() : pick.template operator()<16, true>();
    if (b.stop > 32) return pick.template operator()<64, false>();
    return b.stop > 16 ? pick.template operator()<32, false>() : pick.template operator()<16, false>();
}
template <unsigned Batch>
inline bool unpack_and_run(unsigned id, unsigned w, view in, output dst, std::size_t n, std::size_t l,
                           std::size_t len, const byte *packed, view overrides) {
    if (l < 64 || l > 65536) return false;
    std::array<byte, 65536> buf;
    unpack7(packed, buf.data(), l);
    return dispatch<Batch>(id, w, in, dst, n, l, len, buf.data(), overrides);
}
template <unsigned Batch = default_batch_size> inline bool decode(view in, output dst) {
    if (in.size() < 10 || dst.size() > max_chunk_size) return false;
    if (in[0] < tag || in[0] > tag + 3) return false;
    const bool packed = (in[0] & 1);
    bool patch = (in[0] & 2);
    unsigned id = in[1] >> 2, w = in[1] & 3;
    if (id >= std::size(books) || w == 3) return false;
    std::size_t n = get32(in.data() + 2), l = get32(in.data() + 6);
    in = in.subspan(10);
    if (l > dst.size() || n > (dst.size() - l) / 4) return false;
    std::size_t len = 2 * n;
    if (id >= short_begin) {
        if (in.size() < 4) return false;
        len = get32(in.data());
        in = in.subspan(4);
        if (len < n || len > 2 * n) return false;
    }
    view overrides;
    if (patch) {
        if (in.empty() || !in[0] || in[0] > 128 || id >= short_begin) return false;
        std::size_t bytes = 3 * in[0];
        if (bytes + 1 > in.size()) return false;
        overrides = in.subspan(1, bytes);
        in = in.subspan(bytes + 1);
    }
    std::size_t wire = l - (packed ? l / 8 : 0);
    if (n + len + wire > in.size()) return false;
    const auto *lit = in.data() + in.size() - wire;
    in = in.first(in.size() - wire);
    if (packed) return unpack_and_run<Batch>(id, w, in, dst, n, l, len, lit, overrides);
    return dispatch<Batch>(id, w, in, dst, n, l, len, lit, overrides);
}
// Forward parse. Costs are in sixteenths of a byte. A node ends a
// match or extends the current literal run. Retain the cheapest path.
inline std::vector<phrase> parse_cost(view s, const std::vector<match> &m, const codebook &b, unsigned token,
                                      unsigned fallback, unsigned literal) {
    struct node {
        unsigned cost = ~0u, run = 0, len = 0;
    };
    unsigned n = unsigned(s.size());
    std::vector<node> dp(n + 1);
    dp[0].cost = 0;
    for (unsigned i = 0; i < n; ++i) {
        const auto state = dp[i];
        if (state.cost + literal < dp[i + 1].cost) dp[i + 1] = {state.cost + literal, state.run + 1, 0};
        const auto [lim, d] = m[i];
        if (lim < 4) continue;
        const unsigned ll = state.run, cap = 3 + b.count[std::min(ll, b.stop)];
        const unsigned fixed = state.cost + 48 + token + (ll >= b.stop ? 16 * varcost(ll - b.stop) : 0);
        auto try_match = [&](unsigned len) {
            unsigned cost = fixed + (len >= cap ? 16 * varcost(len - cap) : 0);
            if (len >= cap || ll >= b.stop || d < len || len > 64) cost += fallback;
            if (cost < dp[i + len].cost) dp[i + len] = {cost, 0, len};
        };
        for (unsigned len = 4; len <= std::min(lim, 24u); ++len)
            try_match(len);
        if (lim > 24) {
            if (cap > 25 && cap <= lim) try_match(cap - 1);
            for (unsigned len : {32u, 48u, 64u, 96u, 128u, 146u, 255u, 512u, 1024u, 2048u})
                if (len < lim) try_match(len);
            try_match(lim);
        }
    }
    std::vector<phrase> out;
    for (unsigned i = n; i;) {
        const auto len = dp[i].len;
        if (!len) {
            auto ll = dp[i].run;
            out.push_back({i - ll, ll, 0, 0});
            i -= ll;
            continue;
        }
        unsigned start = i - len, ll = dp[start].run;
        out.push_back({start - ll, ll, len, m[start].dist});
        i = start - ll;
    }
    std::ranges::reverse(out);
    return out;
}
inline bytes reencode(view s, const std::vector<phrase> &p, bool dense = false) {
    std::vector<seq> seqs;
    seqs.reserve(p.size());
    bytes lits;
    for (auto q : p) {
        if (q.len) seqs.push_back({q.lit, q.len, q.dist});
        lits.insert(lits.end(), s.begin() + q.start, s.begin() + q.start + q.lit);
    }
    return emit(seqs, lits, select(seqs, dense));
}
inline unsigned workcost(view b) {
    if (b[0] < tag || b[0] > tag + 3) return unsigned(b.size() * 3);
    unsigned n = get32(b.data() + 2), l = get32(b.data() + 6);
    bool local = b[1] / 4 >= short_begin;
    unsigned header = 10 + (local ? 4 : 0) + ((b[0] & 2) ? 1 + 3 * b[10] : 0);
    unsigned extra = unsigned(b.size()) - header - n - (local ? get32(b.data() + 10) : 2 * n) -
                     (l - ((b[0] & 1) ? l / 8 : 0));
    return 16 * n + 48 * extra + (local ? 8 * n : 0) + ((b[0] & 1) ? l : 0);
}
inline bytes refit(view s, bytes original, bytes *dense) {
    if (original.empty() || original[0] != byte(mode::compact_lz) || s.size() < 128) return original;
    const auto seqs = extract(original);
    const auto lits = view(original).subspan(5 + get32(original.data() + 1));
    auto best = emit(seqs, lits, select(seqs, false));
    const auto &book = books[best[1] >> 2];
    const unsigned literal_price = (best[0] & 1) ? 14 : 16;
    auto price = [](view r) { return std::uint64_t(r.size()) * 160 + 7 * std::uint64_t(workcost(r)); };
    if (dense) {
        *dense = emit(seqs, lits, select(seqs, true));
        if (best.size() < dense->size()) *dense = best;
    }
    if (best.size() > original.size()) best = original;
    const auto m = find_matches(s, level::balanced, 192);
    for (auto weights :
         {std::array<unsigned, 3>{9, 4, 16}, {14, 12, 16}, {15, 15, literal_price}, {17, 14, 16}}) {
        auto p = parse_cost(s, m, book, weights[0], weights[1], weights[2]);
        auto r = reencode(s, p);
        if (dense) {
            if (r.size() < dense->size()) *dense = r;
            auto local = reencode(s, p, true);
            if (local.size() < dense->size()) *dense = std::move(local);
        }
        if (r.size() <= original.size() && (best[0] < tag || price(r) < price(best))) best = std::move(r);
    }
    return best;
}
} // namespace paired
