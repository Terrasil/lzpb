#include <te/lzpb.hpp>
#include <te/lzpb_archive.hpp>
#include <cstdlib>
#include <iostream>
#include <random>
using namespace te::lzpb;
void check(bool v){if(!v)std::abort();}
template<unsigned B> void verify(view c,view source){
 bytes dst(source.size());check(decompress<B>(c,dst));check(std::equal(dst.begin(),dst.end(),source.begin(),source.end()));
 if(c.size()>1)check(!decompress<B>(c.first(c.size()-1),dst));
}
int main(){
 std::mt19937 rng(842);unsigned cases=0;
 for(unsigned n:{1u,15u,64u,257u,4096u,65536u,262144u}){
  bytes src(n);for(unsigned i=0;i<n;++i)src[i]=i>=48&&rng()%8?src[i-48]:byte(rng());
  auto m=detail::find_matches(src,level::balanced);auto p=detail::parse(src,m,level::balanced);
  for(bool compact:{false,true}){
   auto c=detail::lz(src,p,compact);
   verify<0>(c,src);verify<1>(c,src);verify<2>(c,src);verify<4>(c,src);verify<8>(c,src);verify<16>(c,src);verify<32>(c,src);verify<64>(c,src);verify<128>(c,src);cases+=9;
  }
  auto c=compress(src);bytes dst(n);check(decompress(c,dst)&&dst==src);
 }
 bytes src(65537);for(unsigned i=0;i<src.size();++i)src[i]=byte(i%47);auto a=pack(src,65536);auto ar=archive_view::open(a);check(bool(ar));bytes dst(65536);check(ar->decode<0>(0,dst));check(ar->decode<16>(0,dst));check(std::equal(dst.begin(),dst.end(),src.begin()));
 std::cout<<cases<<" forced fixed/compact batch roundtrips and truncation checks; archive compatibility PASS\n";
}
