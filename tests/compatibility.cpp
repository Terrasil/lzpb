#define lzpb prev102
#define te te_previous
#include "../bench/v11/previous/lzpb/stream.hpp"
#undef te
#undef lzpb
#include <lzpb.hpp>
#include <random>
#include <iostream>
using namespace lzpb;
void check(bool v) {
    if (!v) throw std::runtime_error("compatibility failure");
}
int main() {
    std::mt19937 rng(228877);
    bytes src(65536), dst(src.size()), temp(src.size() + 1);
    for (unsigned i = 0; i < src.size(); ++i)
        src[i] = i > 300 && rng() % 3 ? src[i - 200] : byte('a' + rng() % 20);
    auto test = [&]<level Lev>() {
        auto b = prev102::compress<static_cast<prev102::level>(Lev)>(src);
        check(b == compress_legacy<Lev>(src));
        check(decompress(b, dst) && dst == src);
    };
    test.template operator()<level::balanced>();
    test.template operator()<level::ultra_fast>();
    test.template operator()<level::fast>();
    test.template operator()<level::dense>();
    test.template operator()<level::ultra_dense>();
    auto old = prev102::pack(src, 65536);
    for (unsigned version : {1u, 2u}) {
        old[3] = byte(version);
        auto v = archive_view::open(old);
        check(v && v->decode<8>(0, dst) && dst == src);
        check(archive_index::open(view(old).first(32), old.size()).has_value());
    }
    auto now = pack<level::ultra_dense>(src, 65536);
    check(now[3] == 3 && !prev102::archive_view::open(now));
    auto v = archive_view::open(now);
    check(v && v->decode<0>(0, dst) && dst == src);
    now[3] = 4;
    check(!archive_view::open(now) && !archive_index::open(view(now).first(32), now.size()));
    bytes stream;
    auto wr = [&](view b) {
        stream.insert(stream.end(), b.begin(), b.end());
        return true;
    };
    prev102::stream_writer<> prev;
    check(prev.begin(wr) && prev.push(src, wr) && prev.finish(wr));
    auto decode_stream = [&]() {
        std::size_t p = 0;
        auto rd = [&](output d) {
            if (d.size() > stream.size() - p) return false;
            std::memcpy(d.data(), stream.data() + p, d.size());
            p += d.size();
            return true;
        };
        stream_reader<> reader;
        check(reader.begin(rd) == stream_status::ok && reader.next(rd, temp, dst) && dst == src &&
              reader.next(rd, temp, dst).status == stream_status::end);
    };
    check(stream[4] == 1);
    decode_stream();
    stream.clear();
    stream_writer<level::ultra_dense> current;
    check(current.begin(wr) && current.push(src, wr) && current.finish(wr));
    check(stream[4] == 2);
    decode_stream();
    std::cout << "v0.10.2 blocks at five levels, old and new archives, indexed headers and linear streams "
                 "passed.\n";
}
