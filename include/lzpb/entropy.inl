// Canonical Huffman coding for independent sections. Four interleaved lanes
// share one 11-bit decode table. An incompressible section stays verbatim.
namespace entropy {
inline constexpr unsigned bits = 11, size = 1u << bits;
inline constexpr std::size_t capacity = 256 * 1024;
using alphabet = std::array<byte, 256>;
using codes = std::array<unsigned, 256>;
inline alphabet lengths(view src) {
    codes freq{};
    for (auto c : src)
        ++freq[c];
    for (unsigned floor = 1; floor <= max_chunk_size; floor *= 2) {
        std::array<unsigned, 511> count{}, parent{}, heap{};
        unsigned n = 0, next = 256;
        for (unsigned i = 0; i < 256; ++i)
            if (freq[i]) {
                count[i] = std::max(floor, freq[i]);
                heap[n++] = i;
            }
        if (n < 2) return {};
        auto cmp = [&](unsigned a, unsigned b) { return count[a] == count[b] ? a > b : count[a] > count[b]; };
        std::make_heap(heap.begin(), heap.begin() + n, cmp);
        auto pop = [&]() {
            std::pop_heap(heap.begin(), heap.begin() + n, cmp);
            return heap[--n];
        };
        while (n > 1) {
            auto a = pop(), b = pop();
            count[next] = count[a] + count[b];
            parent[a] = parent[b] = next;
            heap[n++] = next++;
            std::push_heap(heap.begin(), heap.begin() + n, cmp);
        }
        alphabet len{};
        unsigned maxlen = 0;
        for (unsigned i = 0; i < 256; ++i)
            if (freq[i]) {
                for (unsigned k = i; parent[k]; k = parent[k])
                    ++len[i];
                maxlen = std::max(maxlen, unsigned(len[i]));
            }
        if (maxlen <= bits) return len;
    }
    return {};
}
inline bool canonical(const alphabet &len, codes &code) noexcept {
    std::array<unsigned, bits + 1> n{}, next{};
    for (auto v : len) {
        if (v > bits) return false;
        if (v) ++n[v];
    }
    unsigned prefix = 0;
    for (unsigned k = 1; k <= bits; ++k) {
        prefix <<= 1;
        next[k] = prefix;
        prefix += n[k];
        if (prefix > (1u << k)) return false;
    }
    if (prefix != size) return false;
    for (unsigned i = 0; i < 256; ++i)
        if (len[i]) code[i] = next[len[i]]++;
    return true;
}
inline bytes pack_section(view s) {
    if (s.size() < 256) return {};
    const auto len = lengths(s);
    codes code{};
    if (!canonical(len, code)) return {};
    bytes result;
    result.reserve(s.size());
    for (unsigned i = 0; i < 256; i += 2)
        result.push_back(byte(len[i] + 16 * len[i + 1]));
    for (unsigned lane = 0; lane < 4; ++lane) {
        auto at = result.size();
        put32(result, 0);
        unsigned pending = 0, value = 0;
        for (std::size_t j = lane; j < s.size(); j += 4) {
            byte c = s[j];
            value = (value << len[c]) | code[c];
            pending += len[c];
            while (pending >= 8) {
                pending -= 8;
                result.push_back(byte(value >> pending));
            }
        }
        if (pending) result.push_back(byte(value << (8 - pending)));
        store_unpacked32(result.data() + at, unsigned(result.size() - at - 4));
        if (result.size() >= s.size()) return {};
    }
    return result;
}
template <unsigned Stride> inline bool unpack_section(view &s, byte *dst, std::size_t count) noexcept {
    if (s.size() < 128 || count < 256) return false;
    alphabet len{};
    codes code{};
    for (unsigned i = 0; i < 128; ++i) {
        len[2 * i] = s[i] & 15;
        len[2 * i + 1] = s[i] >> 4;
    }
    s = s.subspan(128);
    if (!canonical(len, code)) return false;
    std::array<std::uint16_t, size> table;
    for (unsigned i = 0; i < 256; ++i)
        if (len[i]) {
            auto scale = 1u << (bits - len[i]);
            std::fill_n(table.data() + code[i] * scale, scale, std::uint16_t((i << 8) | len[i]));
        }
    std::array<view, 4> streams;
    std::array<unsigned, 4> phase{};
    for (auto &stream : streams) {
        if (s.size() < 4) return false;
        std::size_t n = get32(s.data());
        s = s.subspan(4);
        if (!n || n > s.size() || n > capacity * 2) return false;
        stream = s.first(n);
        s = s.subspan(n);
    }
    std::size_t i = 0;
    while (i + 20 <= count && streams[0].size() >= 8 && streams[1].size() >= 8 && streams[2].size() >= 8 &&
           streams[3].size() >= 8) {
        std::array<std::uint64_t, 4> cursor;
        for (unsigned j = 0; j < 4; ++j)
            cursor[j] = std::byteswap(load_le<8>(streams[j].data())) << phase[j];
        for (unsigned k = 0; k < 5; ++k)
            for (unsigned j = 0; j < 4; ++j) {
                unsigned v = table[cursor[j] >> (64 - bits)];
                dst[(i + 4 * k + j) * Stride] = byte(v >> 8);
                cursor[j] <<= v & 255;
                phase[j] += v & 255;
            }
        for (unsigned j = 0; j < 4; ++j) {
            streams[j] = streams[j].subspan(phase[j] / 8);
            phase[j] %= 8;
        }
        i += 20;
    }
    for (; i < count; ++i) {
        unsigned j = i % 4;
        auto &stream = streams[j];
        if (stream.empty()) return false;
        unsigned v = unsigned(stream[0]) << 16;
        if (stream.size() > 1) v |= unsigned(stream[1]) << 8;
        if (stream.size() > 2) v |= stream[2];
        unsigned h = table[(v >> (24 - bits - phase[j])) & (size - 1)];
        unsigned used = phase[j] + (h & 255);
        if (used > stream.size() * 8) return false;
        dst[i * Stride] = byte(h >> 8);
        stream = stream.subspan(used / 8);
        phase[j] = used % 8;
    }
    for (unsigned j = 0; j < 4; ++j) {
        if (streams[j].size() != std::size_t(phase[j] != 0)) return false;
        if (phase[j] && (streams[j].front() & ((1u << (8 - phase[j])) - 1))) return false;
    }
    return true;
}
template <unsigned MinSavingsPct = 0> inline bytes encode(view b) {
    static_assert(MinSavingsPct <= 100);
    if (b.size() < 512 || b[0] < paired::tag || b[0] > paired::tag + 3 || b[1] / 4 >= paired::short_begin)
        return {};
    std::size_t n = get32(b.data() + 2), l = get32(b.data() + 6);
    auto rest = b.subspan(10);
    auto patch = (b[0] & 2) ? 1 + 3u * rest.front() : 0;
    auto header = rest.first(patch);
    rest = rest.subspan(patch);
    std::size_t litBytes = l - ((b[0] & 1) ? l / 8 : 0);
    const auto commandSize = rest.size() - litBytes;
    if (commandSize > capacity || !n) return {};
    bytes low(n), high(n), plain;
    for (std::size_t i = 0; i < n; ++i) {
        low[i] = rest[n + 2 * i];
        high[i] = rest[n + 2 * i + 1];
    }
    auto literals = rest.last(litBytes);
    if (b[0] & 1) {
        plain.resize(l);
        paired::unpack7(literals.data(), plain.data(), l);
        literals = plain;
    }
    auto cmds = rest.first(n);
    auto ce = pack_section(cmds), he = pack_section(high);
    bytes le;
    if (l <= capacity - commandSize) le = pack_section(literals);
    bool keep7 = false;
    if constexpr (MinSavingsPct > 0) {
        // Compare with the representation actually used by Balanced. A per-table
        // allowance discourages marginal savings in small sections.
        auto prune = [](bytes &candidate, std::size_t baseline, std::size_t symbols) {
            if (100 * (candidate.size() + 50) + MinSavingsPct * symbols >= 100 * baseline) candidate.clear();
        };
        prune(ce, n, n);
        prune(he, n, n);
        prune(le, litBytes, l);
        keep7 = le.empty() && (b[0] & 1);
        if (keep7 && l > capacity - commandSize) return {};
    }
    byte flags = byte((keep7 << 4) | (!ce.empty()) | ((!he.empty()) << 1) | ((!le.empty()) << 2) |
                      ((patch != 0) << 3));
    if (!(flags & 7)) return {};
    bytes result{byte(mode::entropy), b[1], flags};
    put32(result, unsigned(n));
    put32(result, unsigned(l));
    put32(result, unsigned(commandSize - 3 * n));
    auto append = [&](view r) { result.insert(result.end(), r.begin(), r.end()); };
    append(header);
    append(ce.empty() ? cmds : view(ce));
    append(low);
    append(he.empty() ? view(high) : view(he));
    append(rest.subspan(3 * n, commandSize - 3 * n));
    append(keep7 ? rest.last(litBytes) : le.empty() ? literals : view(le));
    return result;
}
// This transformation accepts only the current encoder's own valid block.
template <unsigned MinSavingsPct> inline bytes selective(bytes best) {
    auto candidate = encode<MinSavingsPct>(best);
    if (!candidate.empty() && candidate.size() < best.size()) return candidate;
    return best;
}
template <unsigned Batch> inline bool decode(view s, output dst) noexcept {
    if (s.size() < 14) return false;
    unsigned id = s[0] / 4, w = s[0] % 4, flags = s[1];
    if (id >= paired::short_begin || w > 2 || flags >= 32 || !(flags & 7) || (flags & 20) == 20) return false;
    std::size_t n = get32(s.data() + 2), l = get32(s.data() + 6), e = get32(s.data() + 10);
    s = s.subspan(14);
    if (l > dst.size() || !n || n > (dst.size() - l) / 4 || e > capacity || 3 * n + e > capacity)
        return false;
    if ((flags & 20) && l > capacity - 3 * n - e) return false;
    view overrides;
    if (flags & 8) {
        if (s.empty() || !s[0] || s[0] > 128 || 1 + 3u * s[0] > s.size()) return false;
        overrides = s.subspan(1, 3u * s[0]);
        s = s.subspan(1 + overrides.size());
    }
    std::array<byte, capacity> storage;
    auto *p = storage.data();
    if (flags & 1) {
        if (!unpack_section<1>(s, p, n)) return false;
    } else {
        if (s.size() < n) return false;
        std::memcpy(p, s.data(), n);
        s = s.subspan(n);
    }
    if (s.size() < n) return false;
    for (std::size_t i = 0; i < n; ++i)
        p[n + 2 * i] = s[i];
    s = s.subspan(n);
    if (flags & 2) {
        if (!unpack_section<2>(s, p + n + 1, n)) return false;
    } else {
        if (s.size() < n) return false;
        for (std::size_t i = 0; i < n; ++i)
            p[n + 2 * i + 1] = s[i];
        s = s.subspan(n);
    }
    if (s.size() < e) return false;
    if (e) std::memcpy(p + 3 * n, s.data(), e);
    s = s.subspan(e);
    const auto *lit = s.data();
    if (flags & 4) {
        lit = p + 3 * n + e;
        if (!unpack_section<1>(s, p + 3 * n + e, l) || !s.empty()) return false;
    } else if (flags & 16) {
        if (l < 64 || l > 65536 || s.size() != l - l / 8) return false;
        lit = p + 3 * n + e;
        paired::unpack7(s.data(), p + 3 * n + e, l);
    } else if (s.size() != l)
        return false;
    return paired::dispatch<Batch>(id, w, view(p, 3 * n + e), dst, n, l, 2 * n, lit, overrides);
}
} // namespace entropy
