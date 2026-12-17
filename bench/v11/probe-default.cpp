#include <lzpb.hpp>

bool decode_default(lzpb::view src, lzpb::output dst) {
    return lzpb::decompress(src, dst);
}
