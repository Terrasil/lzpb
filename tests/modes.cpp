#include <te/compression.hpp>
#include <cstdlib>
#include <random>
#include <iostream>
using namespace te::compression;
void check(bool b){if(!b)std::abort();}
int main(){std::mt19937 r(812);unsigned cases=0;for(unsigned n:{257,263,511,512,513,1024,4093,4096,65536}){bytes a(n);for(unsigned i=0;i<n;++i)a[i]=(i%64<32)?byte(i%64):byte(r());auto c=detail::periodic_encode(a,64);bytes b(n);check(!c.empty()&&decompress(c,b)&&a==b);check(!decompress(view(c).first(c.size()-1),b));++cases;for(unsigned i=0;i<n;++i)a[i]=r()%16?0:byte(r());c=detail::sparse2_encode(a);check(decompress(c,b)&&a==b);check(!decompress(view(c).first(c.size()-1),b));++cases;for(unsigned i=0;i<n;++i)a[i]=(i<64||r()%16==0)?byte(r()):a[i-64];c=detail::delta_encode(a,64);check(decompress(c,b)&&a==b);check(!decompress(view(c).first(c.size()-1),b));++cases;for(unsigned i=0;i<n;++i)a[i]=i%31<20?byte(i%31):byte(r());auto m=detail::find_matches(a,level::balanced);auto q=detail::parse(a,m,level::balanced);c=detail::lz_short(a,q);check(decompress(c,b)&&a==b);check(!decompress(view(c).first(c.size()-1),b));++cases;}
for(unsigned w=0;w<=32;++w)for(unsigned n:{4,60,64,68,256,260,4096}){bytes a(n),b(n);for(unsigned i=0;i<n;i+=4){auto v=unsigned(r()) & unsigned((std::uint64_t(1)<<w)-1);for(unsigned j=0;j<4;++j)a[i+j]=byte(v>>(8*j));}auto c=detail::for_encode(a);check(decompress(c,b)&&a==b);check(!decompress(view(c).first(c.size()-1),b));++cases;}std::cout<<cases<<" forced-mode roundtrips and truncations PASS\n";}
