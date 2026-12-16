#include <lzpb.hpp>
#include <random>
#include <iostream>
using namespace lzpb;
template <level L, decode_goal G, unsigned P = default_growth_pct<G>> bool check(view a, view base) {
    auto c = compress<L, G, P>(a);
    bytes dst(a.size());
    return c.size() <= base.size() + base.size() * P / 100 && decompress<0>(c, dst) &&
           std::equal(a.begin(), a.end(), dst.begin()) && decompress<8>(c, dst) &&
           std::equal(a.begin(), a.end(), dst.begin());
}
template <level L> bool verify(view a) {
    auto b = compress<L>(a);
    return b == compress<L, decode_goal::balanced>(a) && check<L, decode_goal::fast>(a, b) &&
           check<L, decode_goal::ultra_fast>(a, b) && check<L, decode_goal::fast, 0>(a, b);
}
int main() {
    std::mt19937 gen(1);
    for (unsigned n : {0, 1, 3, 7, 128, 1024, 4096})
        for (unsigned m = 0; m < 4; ++m) {
            bytes a(n);
            for (unsigned i = 0; i < n; ++i)
                a[i] = m == 0 ? byte(gen()) : m == 1 ? byte(i % 23) : m == 2 ? byte(gen() % 16) : byte(0);
            if (!verify<level::ultra_fast>(a) || !verify<level::fast>(a) || !verify<level::balanced>(a) ||
                !verify<level::selective>(a) || !verify<level::dense>(a) || !verify<level::ultra_dense>(a))
                return 1;
        }
    bytes a(8192);
    for (unsigned i = 0; i < a.size(); ++i)
        a[i] = byte(i % 19);
    auto b = pack<level::balanced, decode_goal::fast>(a, 4096);
    auto v = archive_view::open(b);
    bytes dst(4096);
    if (!v || !v->decode<8>(0, dst) || !std::equal(dst.begin(), dst.end(), a.begin())) return 2;
    stream_writer<level::balanced, 4096, decode_goal::ultra_fast> w;
    bytes stream;
    auto wr = [&](view s) {
        stream.insert(stream.end(), s.begin(), s.end());
        return true;
    };
    if (!w.begin(wr) || !w.push(view(a).first(4096), wr) || !w.finish(wr)) return 3;
    size_t pos = 0;
    auto rd = [&](output d) {
        if (d.size() > stream.size() - pos) return false;
        std::memcpy(d.data(), stream.data() + pos, d.size());
        pos += d.size();
        return true;
    };
    stream_reader<8> r;
    bytes scratch(4097);
    if (r.begin(rd) != stream_status::ok || !r.next(rd, scratch, dst) ||
        !std::equal(dst.begin(), dst.end(), a.begin()) ||
        r.next(rd, scratch, dst).status != stream_status::end)
        return 4;
    std::cout << "504 profile cases and archive/stream checks passed\n";
}
