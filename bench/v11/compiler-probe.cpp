#include <lzpb.hpp>
bool run(lzpb::view src,lzpb::output dst) {return lzpb::decompress<8>(src,dst);}
