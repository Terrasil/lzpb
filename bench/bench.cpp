#include <lzpb/block.hpp>
#define lzpb lzpb_v09
#define te te_v09
#include "reference/v09_block.hpp"
#undef lzpb
#undef te
#include <lz4.h>
#ifdef TE_BENCH_ZXC
#include <zxc.h>
#include <memory>
#endif
#include <lz4hc.h>
#include <zstd.h>
#include <zlib.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <random>
#include <functional>
#include <string>
#include <iomanip>
#include <stdexcept>
#include <filesystem>
#include <cstdlib>
using namespace lzpb;
using clk=std::chrono::steady_clock;
struct codec{std::string name;std::function<bytes(view)> enc;std::function<bool(view,output)> dec;};
static volatile unsigned sink=0;
bytes read(const char* path){std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error(path);return bytes(std::istreambuf_iterator<char>(f),{});}
// Simple greedy LZ77 reference, not a standardized wire format.
bytes lz77ref(view s){auto m=detail::find_matches(s,level::fast);bytes r;unsigned n=s.size(),i=0,a=0;auto flush=[&](){while(a<i){unsigned k=std::min(128u,i-a);r.push_back(byte(k-1));r.insert(r.end(),s.begin()+a,s.begin()+a+k);a+=k;}};while(i<n){auto q=m[i];if(q.len>=4){flush();unsigned k=std::min(q.len,130u);r.push_back(byte(128+k-3));r.push_back(byte(q.dist));r.push_back(byte(q.dist>>8));i+=k;a=i;}else ++i;}flush();return r;}
bool lz77dec(view s,output o){size_t i=0,p=0;while(i<s.size()){unsigned t=s[i++],n=(t&127)+(t>=128?3:1);if(n>o.size()-p)return false;if(t<128){if(n>s.size()-i)return false;std::memcpy(o.data()+p,s.data()+i,n);i+=n;}else{if(s.size()-i<2)return false;unsigned d=s[i]|(unsigned(s[i+1])<<8);i+=2;if(!d||d>p)return false;detail::copy_match(o.data()+p,n,d);}p+=n;}return p==o.size();}

int main(int argc,char** argv){std::vector<std::pair<std::string,bytes>> data;std::mt19937 r(1234);if(argc>1){for(int i=1;i<argc;++i)data.emplace_back(std::filesystem::path(argv[i]).filename().string(),read(argv[i]));}else{
 auto b=read("/usr/bin/bash");b.resize(std::min<size_t>(b.size(),524288));data.emplace_back("ELF-bash",b);b=read("/usr/bin/git");b.resize(std::min<size_t>(b.size(),524288));data.emplace_back("ELF-git",b);bytes text;for(auto p:{"/usr/share/common-licenses/GPL-3","/usr/share/common-licenses/GFDL-1.3","/usr/share/common-licenses/LGPL-3","/usr/share/common-licenses/Apache-2.0","/usr/share/common-licenses/MPL-1.1"}){auto a=read(p);text.insert(text.end(),a.begin(),a.end());}data.emplace_back("license-text",text);
 bytes a(1<<18);for(auto&x:a)x=byte(r());data.emplace_back("random",a);for(auto&x:a)x=byte(r()%16);data.emplace_back("palette16",a);for(auto&x:a)x=r()%16?0:byte(r());data.emplace_back("sparse",a);for(size_t i=0;i<a.size();i+=4){unsigned v=(unsigned(i/4)%1024)+r()%8;for(int j=0;j<4;++j)a[i+j]=byte(v>>(8*j));}data.emplace_back("uint32-grid",a);for(size_t i=0;i<a.size();++i)a[i]=(i%64<32)?byte(i%32):byte(r());data.emplace_back("mixed-repeat",a);}
 std::vector<codec> c;
 for(auto [name,lev]:std::initializer_list<std::pair<const char*,level>>{{"te-ultra-fast",level::ultra_fast},{"te-fast",level::fast},{"te-balanced",level::balanced},{"te-dense",level::dense},{"te-ultra-dense",level::ultra_dense}})c.push_back({name,[=](view s){return compress(s,lev);},[](view s,output o){return decompress(s,o);}});
 c.push_back({"LZPB-v09-balanced",[](view s){return lzpb_v09::compress<lzpb_v09::level::balanced>(s);},[](view s,output o){return lzpb_v09::decompress<8>(s,o);}});
 if(std::getenv("LZPB_ALL_PROFILES")){
 c.push_back({"LZPB-ultra_fast-decode-fast",[](view s){return compress<level::ultra_fast,decode_goal::fast>(s);},[](view s,output o){return decompress(s,o);}});
 c.push_back({"LZPB-ultra_fast-decode-ultra_fast",[](view s){return compress<level::ultra_fast,decode_goal::ultra_fast>(s);},[](view s,output o){return decompress(s,o);}});
 c.push_back({"LZPB-fast-decode-fast",[](view s){return compress<level::fast,decode_goal::fast>(s);},[](view s,output o){return decompress(s,o);}});
 c.push_back({"LZPB-fast-decode-ultra_fast",[](view s){return compress<level::fast,decode_goal::ultra_fast>(s);},[](view s,output o){return decompress(s,o);}});
 c.push_back({"LZPB-balanced-decode-fast",[](view s){return compress<level::balanced,decode_goal::fast>(s);},[](view s,output o){return decompress(s,o);}});
 c.push_back({"LZPB-balanced-decode-ultra_fast",[](view s){return compress<level::balanced,decode_goal::ultra_fast>(s);},[](view s,output o){return decompress(s,o);}});
 c.push_back({"LZPB-dense-decode-fast",[](view s){return compress<level::dense,decode_goal::fast>(s);},[](view s,output o){return decompress(s,o);}});
 c.push_back({"LZPB-dense-decode-ultra_fast",[](view s){return compress<level::dense,decode_goal::ultra_fast>(s);},[](view s,output o){return decompress(s,o);}});
 c.push_back({"LZPB-ultra_dense-decode-fast",[](view s){return compress<level::ultra_dense,decode_goal::fast>(s);},[](view s,output o){return decompress(s,o);}});
 c.push_back({"LZPB-ultra_dense-decode-ultra_fast",[](view s){return compress<level::ultra_dense,decode_goal::ultra_fast>(s);},[](view s,output o){return decompress(s,o);}});
 }
 c.push_back({"te-balanced-Batch8-only",[](view s){return compress_base(s,level::balanced);},[](view s,output o){return decompress<8>(s,o);}});
 c.push_back({"LZ77-reference",lz77ref,lz77dec});
 for(int acc:{1,4,16})c.push_back({"LZ4-fast"+std::to_string(acc),[=](view s){bytes b(LZ4_compressBound(int(s.size())));int n=LZ4_compress_fast((const char*)s.data(),(char*)b.data(),int(s.size()),int(b.size()),acc);if(n<=0)throw std::runtime_error("lz4");b.resize(n);return b;},[](view s,output o){return LZ4_decompress_safe((const char*)s.data(),(char*)o.data(),int(s.size()),int(o.size()))==int(o.size());}});
 for(int lev:{3,9,12})c.push_back({"LZ4-HC"+std::to_string(lev),[=](view s){bytes b(LZ4_compressBound(int(s.size())));int n=lev?LZ4_compress_HC((const char*)s.data(),(char*)b.data(),int(s.size()),int(b.size()),lev):LZ4_compress_default((const char*)s.data(),(char*)b.data(),int(s.size()),int(b.size()));if(n<=0)throw std::runtime_error("lz4");b.resize(n);return b;},[](view s,output o){return LZ4_decompress_safe((const char*)s.data(),(char*)o.data(),int(s.size()),int(o.size()))==int(o.size());}});
 for(int lev:{1,19})c.push_back({"Zstd-"+std::to_string(lev),[=](view s){bytes b(ZSTD_compressBound(s.size()));auto n=ZSTD_compress(b.data(),b.size(),s.data(),s.size(),lev);if(ZSTD_isError(n))throw std::runtime_error("zstd");b.resize(n);return b;},[](view s,output o){return ZSTD_decompress(o.data(),o.size(),s.data(),s.size())==o.size();}});
 c.push_back({"zlib-6",[](view s){uLongf n=::compressBound(s.size());bytes b(n);if(::compress2(b.data(),&n,s.data(),s.size(),6)!=Z_OK)throw std::runtime_error("zlib");b.resize(n);return b;},[](view s,output o){uLongf n=o.size();return ::uncompress(o.data(),&n,s.data(),s.size())==Z_OK&&n==o.size();}});
#ifdef TE_BENCH_ZXC
 for(int lev:{1,2,3,4,5,6,7,107}){auto cc=std::shared_ptr<zxc_cctx>(zxc_create_cctx(),zxc_free_cctx);auto dc=std::shared_ptr<zxc_dctx>(zxc_create_dctx(),zxc_free_dctx);if(!cc||!dc||zxc_cctx_set_param(cc.get(),ZXC_C_LEVEL,lev%100)!=0)throw std::runtime_error("zxc context");if(lev>=100&&zxc_cctx_set_param(cc.get(),ZXC_C_FAVOR_DECODE_SPEED,25)!=0)throw std::runtime_error("zxc favor");c.push_back({"ZXC-"+std::to_string(lev%100)+(lev>=100?"-F25":""),[cc](view s){bytes b(zxc_compress_block_bound(s.size()));auto n=zxc_compress_block(cc.get(),s.data(),s.size(),b.data(),b.size());if(n<=0)throw std::runtime_error("zxc encode");b.resize(size_t(n));return b;},[dc](view s,output o){return zxc_decompress_block_safe(dc.get(),s.data(),s.size(),o.data(),o.size())==int64_t(o.size());}});}
#endif
 std::cerr<<"LZ4 "<<LZ4_versionString()<<" Zstd "<<ZSTD_versionString()<<" zlib "<<zlibVersion()<<"\n";
 std::cout<<"dataset,chunk_bytes,codec,input_bytes,compressed_bytes,ratio_pct,encode_MBps,decode_median_MBps,decode_min_MBps,decode_max_MBps\n"<<std::fixed<<std::setprecision(3);
 // Paired experiment: alternate codec order each measurement round to reduce time drift.
 for(auto& [name,src]:data){if(src.empty())continue;size_t chunk=std::getenv("TE_CHUNK")?std::stoul(std::getenv("TE_CHUNK")):262144;if(!chunk||chunk>max_chunk_size)throw std::runtime_error("chunk");
 struct prepared {codec* co;std::vector<bytes> comp;bytes dst;size_t size=0;double enc=0;std::array<double,7> samples{};};std::vector<prepared> a;
 for(auto& co:c){prepared q{&co,{},bytes(src.size())};auto t=clk::now();for(size_t p=0;p<src.size();p+=chunk){q.comp.push_back(co.enc(view(src).subspan(p,std::min(chunk,src.size()-p))));q.size+=q.comp.back().size();}q.enc=src.size()/std::chrono::duration<double>(clk::now()-t).count()/1e6;a.push_back(std::move(q));}
 auto decode=[&](prepared& q){size_t p=0;for(auto& b:q.comp){auto n=std::min(chunk,src.size()-p);if(!q.co->dec(b,output(q.dst).subspan(p,n)))throw std::runtime_error("decode");p+=n;}sink=q.dst[src.size()/2];};for(auto& q:a){decode(q);if(q.dst!=src)throw std::runtime_error("mismatch");}
 for(size_t round=0;round<7;++round)for(size_t j=0;j<a.size();++j){auto& q=a[(j+round)%a.size()];auto t=clk::now();unsigned loops=0;double sec;do{decode(q);++loops;sec=std::chrono::duration<double>(clk::now()-t).count();}while(sec<0.012);q.samples[round]=double(src.size())*loops/sec/1e6;}
 for(auto& q:a){if(q.dst!=src)throw std::runtime_error("mismatch");std::sort(q.samples.begin(),q.samples.end());std::cout<<name<<','<<chunk<<','<<q.co->name<<','<<src.size()<<','<<q.size<<','<<100.0*q.size/src.size()<<','<<q.enc<<','<<q.samples[3]<<','<<q.samples[0]<<','<<q.samples[6]<<'\n'<<std::flush;}
 }
}
