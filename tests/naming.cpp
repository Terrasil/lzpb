#include <te/lzpb.hpp>
#include <te/lzpb_archive.hpp>
#include <te/lzpb8.hpp>
#include <te/compression.hpp>
#include <type_traits>
int main() {
    static_assert(std::is_same_v<te::lzpb::level, te::compression::level>);
    static_assert(std::is_same_v<te::lzpb::level, te::lzpb8::level>);
    te::lzpb::bytes source(4096, 42), destination(source.size());
    const auto packed = te::lzpb::pack(source);
    const auto archive = te::compression::archive_view::open(packed);
    return archive && archive->decode(0, destination) && source == destination ? 0 : 1;
}
