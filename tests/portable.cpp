#include <lzpb.hpp>
#include <random>
#include <cstdlib>
#include <iostream>
using namespace lzpb;
void check(bool b){if(!b)std::abort();}
int main(){std::mt19937 rng(481);unsigned cases=0;
for(unsigned w=0;w<=32;++w)for(unsigned n:{1,2,15,16,17,31,32,33,64,127}){
 bytes a(n*4),d(a.size());for(unsigned i=0;i<n;++i){auto mask=std::uint32_t((std::uint64_t(1)<<w)-1);auto x=i%16==0?0u:i%16==1?mask:rng()&mask;detail::store_unpacked32(a.data()+4*i,x);}auto c=detail::for_encode(a);check(decompress(c,d)&&a==d);check(!decompress(view(c).first(c.size()-1),d));++cases;
}
for(unsigned stride:{64,128,256,512,1024})for(unsigned extra:{0,1,7,31,32,63})for(unsigned kind=0;kind<6;++kind){bytes a(stride*8+extra),d(a.size());for(size_t i=0;i<a.size();++i){auto x=i%64;bool varies=kind==0?x<32:kind==1?x>=32:kind==2?x%3==0:kind==3?x>=9&&x<34:kind==4?x==63:false;a[i]=varies?byte(rng()):byte(i%stride);}auto c=detail::periodic_encode(a,stride);check(!c.empty()&&decompress(c,d)&&a==d);if(c.size()>1)check(!decompress(view(c).first(c.size()-1),d));++cases;}
for(unsigned n:{1,2,3,7,15,16,17,31,32,33,255,256,257,4096}){bytes a(n),d(n);bytes c{byte(mode::palette4)};for(unsigned i=0;i<16;++i)c.push_back(byte(i*13+1));for(unsigned i=0;i<n;i+=2){auto x=rng()%16,y=rng()%16;c.push_back(byte(x|(y<<4)));a[i]=c[1+x];if(i+1<n)a[i+1]=c[1+y];}check(decompress(c,d)&&a==d);check(!decompress(view(c).first(c.size()-1),d));++cases;}
// All group bit patterns and variable per-group masks, including truncated streams.
for(unsigned group=0;group<256;++group)for(unsigned seed:{0u,1u,17u,255u}){
 bytes c{byte(mode::sparse2),byte(group)},a(64),dst(66,0xCC);std::array<byte,8> masks{};
 for(unsigned j=0;j<8;++j)if(group&(1u<<j)){masks[j]=byte(seed+j*37);c.push_back(masks[j]);}
 for(unsigned j=0;j<8;++j)for(unsigned k=0;k<8;++k)if(masks[j]&(1u<<k)){auto v=byte(1+rng()%255);c.push_back(v);a[j*8+k]=v;}
 check(decompress(c,output(dst).subspan(1,64)));check(std::equal(a.begin(),a.end(),dst.begin()+1));check(dst.front()==0xCC&&dst.back()==0xCC);check(!decompress(view(c).first(c.size()-1),output(dst).subspan(1,64)));++cases;
}
std::cout<<cases<<" portable decoder edge cases PASS\n";
}
