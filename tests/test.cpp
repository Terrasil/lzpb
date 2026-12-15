#include <te/compression.hpp>
#include <random>
#include <iostream>
#include <cstdlib>
using namespace te::compression;
void check(bool b){if(!b)std::abort();}
int main(){std::mt19937 rng(12345);unsigned tests=0;for(auto n:{0,1,2,3,4,7,15,16,17,31,255,256,257,4096,65535,65536,262144,524288,2097152})for(int kind=0;kind<6;++kind){if(n>524288&&kind>1)continue;bytes s(n);for(int i=0;i<n;++i){switch(kind){case 0:s[i]=byte(rng());break;case 1:s[i]=0;break;case 2:s[i]=byte(i%13);break;case 3:s[i]=byte(rng()%16);break;case 4:s[i]=rng()%8?0:byte(rng());break;case 5:s[i]=i>32&&rng()%3? s[i-32]:byte(rng());break;}}for(auto lev:{level::ultra_fast,level::fast,level::balanced,level::dense,level::ultra_dense}){auto c=compress(s,lev);bytes d(n);check(!c.empty()&&c.size()<=compress_bound(n)&&decompress(c,d)&&s==d);++tests;if(c.size()>1)check(!decompress(view(c).first(c.size()-1),d));}}
 for(int i=0;i<20000;++i){bytes s(rng()%512),o(rng()%512);for(auto& x:s)x=byte(rng());if(!s.empty())s[0]=byte(rng()%11);(void)decompress(s,o);}
 std::cout<<tests<<" roundtrips; 20000 malformed/random inputs\n";
}
