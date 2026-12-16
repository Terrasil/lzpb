#include <lzpb/block.hpp>
#include "tuned.hpp"
#include <zstd.h>
#include <lz4.h>
#include <lz4hc.h>
#include <zxc.h>
#include <iostream>
#include <fstream>
#include <chrono>
#include <map>
#include <functional>
using namespace lzpb;
using clk=std::chrono::steady_clock;
using Dec=bool(*)(view,output);
struct V{const char* name;Dec fn;};
static volatile unsigned sink;
int main(int argc,char**argv){std::cout<<"data,codec,bytes,MBps,min,max\n";for(int f=1;f<argc;++f){std::ifstream in(argv[f],std::ios::binary);bytes src(std::istreambuf_iterator<char>(in),{});if(src.empty())return 2;std::vector<bytes> comp,lc,lc1,zc,z3,zs1,zs19;std::vector<size_t> sizes;size_t cb=0,lb=0,lb1=0,zb=0,z3b=0,zs1b=0,zs19b=0;std::map<int,int> modes;unsigned long long nt=0,fast8=0,fast16=0;std::array<size_t,66> hist{},eligible{};auto cc=zxc_create_cctx();auto dc=zxc_create_dctx();unsigned raw3=0;
 for(size_t p=0;p<src.size();p+=262144){auto s=view(src).subspan(p,std::min<size_t>(262144,src.size()-p));sizes.push_back(s.size());auto b=compress<level::balanced>(s);++modes[b[0]];if(b[0]==byte(mode::compact_lz)||b[0]==byte(mode::fixed_lz)){bool compact=b[0]==byte(mode::compact_lz);auto c=view(b).subspan(5,detail::get32(b.data()+1));size_t cp=0;while(cp<c.size()){unsigned ll,ml,d,lim=compact?15:255;if(compact){auto x=c[cp++];ll=x>>4;ml=x&15;d=c[cp]|(unsigned(c[cp+1])<<8);cp+=2;}else{auto x=detail::get32(c.data()+cp);cp+=4;ll=x&255;ml=(x>>8)&255;d=x>>16;}unsigned e;if(ll==lim){detail::unvar(c,cp,e);ll+=e;}if(ml==lim){detail::unvar(c,cp,e);ml+=e;}++nt;++hist[std::min(ll,65u)];if(ml<=12&&d>=16)++eligible[std::min(ll,65u)];fast8+=ll<=8&&ml<=12&&d>=16;fast16+=ll<=14&&ml<=12&&d>=16;}}
 for(int lev:{1,19}){bytes z(ZSTD_compressBound(s.size()));auto n=ZSTD_compress(z.data(),z.size(),s.data(),s.size(),lev);if(ZSTD_isError(n))return 9;z.resize(n);if(lev==1){zs1b+=n;zs1.push_back(std::move(z));}else{zs19b+=n;zs19.push_back(std::move(z));}} cb+=b.size();comp.push_back(std::move(b));bytes l(LZ4_compressBound(s.size()));l.resize(LZ4_compress_HC((const char*)s.data(),(char*)l.data(),s.size(),l.size(),12));lb+=l.size();lc.push_back(std::move(l));bytes l1(LZ4_compressBound(s.size()));l1.resize(LZ4_compress_default((const char*)s.data(),(char*)l1.data(),s.size(),l1.size()));lb1+=l1.size();lc1.push_back(std::move(l1));for(int lev:{3,7}){zxc_cctx_set_param(cc,ZXC_C_LEVEL,lev);bytes z(zxc_compress_block_bound(s.size()));auto n=zxc_compress_block(cc,s.data(),s.size(),z.data(),z.size());if(n<=0)return 5;z.resize(n);if(lev==3){raw3+=z.size()>=s.size();z3b+=z.size();z3.push_back(std::move(z));}else{zb+=z.size();zc.push_back(std::move(z));}}}
 std::cerr<<argv[f]<<" tokens="<<nt<<" fast8="<<fast8<<" fast16="<<fast16<<" zxc3_no_saving="<<raw3;for(auto [k,v]:modes)std::cerr<<" mode"<<k<<"="<<v;std::cerr<<"\n";std::cerr<<"histogram";for(unsigned i=0;i<66;++i)std::cerr<<","<<i<<":"<<hist[i]<<":"<<eligible[i];std::cerr<<"\n";
 struct Case{const char* name;std::vector<bytes>* blocks;size_t packed;std::function<bool(view,output)> fn;std::array<double,7> a;};
 std::vector<Case> a;for(V v: {V{"baseline",decompress<8>},V{"batch12",decompress<12>},V{"batch16",decompress<16>},V{"fallback14",tune::dec<8,12,16,16,true>},V{"fallback14M14",tune::dec<8,14,24,16,true>},V{"batch12fallback",tune::dec<12,12,16,16,true>},V{"batch12M14",tune::dec<12,14,24,16,true>}})a.push_back({v.name,&comp,cb,v.fn,{}});
 a.push_back({"LZ4",&lc1,lb1,[](view b,output o){return LZ4_decompress_safe((const char*)b.data(),(char*)o.data(),b.size(),o.size())==int(o.size());},{}});a.push_back({"LZ4HC12",&lc,lb,[](view b,output o){return LZ4_decompress_safe((const char*)b.data(),(char*)o.data(),b.size(),o.size())==int(o.size());},{}});auto zd=[&](view b,output o){return zxc_decompress_block_safe(dc,b.data(),b.size(),o.data(),o.size())==int64_t(o.size());};a.push_back({"ZXC7",&zc,zb,zd,{}});a.push_back({"ZXC3",&z3,z3b,zd,{}});
 auto zsd=[](view b,output o){return ZSTD_decompress(o.data(),o.size(),b.data(),b.size())==o.size();};a.push_back({"Zstd1",&zs1,zs1b,zsd,{}});a.push_back({"Zstd19",&zs19,zs19b,zsd,{}});
 bytes dst(src.size());auto run=[&](Case& x){size_t p=0;for(size_t j=0;j<sizes.size();++j){if(!x.fn((*x.blocks)[j],output(dst).subspan(p,sizes[j])))throw std::runtime_error(x.name);p+=sizes[j];}sink=dst[src.size()/2];};for(auto& x:a){run(x);if(dst!=src)throw std::runtime_error(x.name);}for(unsigned k=0;k<7;++k)for(unsigned j=0;j<a.size();++j){auto& x=a[(j+k)%a.size()];auto t=clk::now();unsigned loops=0;double sec;do{run(x);++loops;sec=std::chrono::duration<double>(clk::now()-t).count();}while(sec<0.025);x.a[k]=src.size()*double(loops)/sec/1e6;}for(auto& x:a){run(x);if(dst!=src)throw std::runtime_error(x.name);std::ranges::sort(x.a);std::cout<<argv[f]<<','<<x.name<<','<<x.packed<<','<<x.a[3]<<','<<x.a[0]<<','<<x.a[6]<<'\n'<<std::flush;}zxc_free_cctx(cc);zxc_free_dctx(dc);}}
