#define lzpb ns_v09
#define te te_v09
#include "reference/v09_block.hpp"
#undef lzpb
#undef te
#define lzpb ns_fold
#define te te_fold
#include "reference/fold_block.hpp"
#undef lzpb
#undef te
#define lzpb ns_forfold
#define te te_forfold
#include "reference/forfold_block.hpp"
#undef lzpb
#undef te
#define lzpb ns_for4
#define te te_for4
#include "reference/for4_block.hpp"
#undef lzpb
#undef te
#define lzpb ns_palette16
#define te te_palette16
#include "reference/palette16_block.hpp"
#undef lzpb
#undef te
#define lzpb ns_palettesimple
#define te te_palettesimple
#include "reference/palettesimple_block.hpp"
#undef lzpb
#undef te
#define lzpb ns_sparsegroup
#define te te_sparsegroup
#include "reference/sparsegroup_block.hpp"
#undef lzpb
#undef te
#define lzpb ns_sparseLUT
#define te te_sparseLUT
#include "reference/sparseLUT_block.hpp"
#undef lzpb
#undef te
#define lzpb ns_copydouble
#define te te_copydouble
#include "reference/copydouble_block.hpp"
#undef lzpb
#undef te
#define lzpb ns_deltaruns
#define te te_deltaruns
#include "reference/deltaruns_block.hpp"
#undef lzpb
#undef te
#include <chrono>
#include <iostream>
#include <fstream>
#include <random>
#include <string>
#include <iomanip>
using namespace ns_v09;
using clk=std::chrono::steady_clock;
int main(){std::mt19937 r(1234); std::vector<std::pair<std::string,bytes>> data;auto read=[](const char* path){std::ifstream f(path,std::ios::binary);return bytes(std::istreambuf_iterator<char>(f),{});};
for(auto name:{"bash","git"}){auto a=read((std::string("/usr/bin/")+name).c_str());a.resize(524288);data.emplace_back(name,std::move(a));}bytes text;for(auto p:{"/usr/share/common-licenses/GPL-3","/usr/share/common-licenses/GFDL-1.3","/usr/share/common-licenses/LGPL-3","/usr/share/common-licenses/Apache-2.0","/usr/share/common-licenses/MPL-1.1"}){auto a=read(p);text.insert(text.end(),a.begin(),a.end());}data.emplace_back("text",text);
bytes a(1<<18);for(auto&x:a)x=byte(r());data.emplace_back("random",a);for(auto&x:a)x=byte(r()%16);data.emplace_back("palette16",a);for(auto&x:a)x=r()%16?0:byte(r());data.emplace_back("sparse",a);for(size_t i=0;i<a.size();i+=4){unsigned v=(unsigned(i/4)%1024)+r()%8;for(int j=0;j<4;++j)a[i+j]=byte(v>>(8*j));}data.emplace_back("uint32-grid",a);for(size_t i=0;i<a.size();++i)a[i]=(i%64<32)?byte(i%32):byte(r());data.emplace_back("mixed-repeat",a);
for(size_t i=0;i<a.size();++i)a[i]=i<64?byte(r()):r()%16? a[i-64]:byte(r());data.emplace_back("delta-forced",a);
using Fn=bool(*)(view,output) noexcept;struct V{const char* name;Fn fn;};std::vector<V> variants={
{"v09",ns_v09::decompress<8>},
{"fold",ns_fold::decompress<8>},
{"forfold",ns_forfold::decompress<8>},
{"for4",ns_for4::decompress<8>},
{"palette16",ns_palette16::decompress<8>},
{"palettesimple",ns_palettesimple::decompress<8>},
{"sparsegroup",ns_sparsegroup::decompress<8>},
{"sparseLUT",ns_sparseLUT::decompress<8>},
{"copydouble",ns_copydouble::decompress<8>},
{"deltaruns",ns_deltaruns::decompress<8>} };
std::cout<<"dataset,input_bytes,compressed_bytes,mode,variant,median_MBps,min_MBps,max_MBps\n"<<std::fixed<<std::setprecision(3);
for(auto& [name,src]:data){std::vector<bytes> comp;size_t total=0;for(size_t p=0;p<src.size();p+=262144){auto v=view(src).subspan(p,std::min<size_t>(262144,src.size()-p));auto c=name=="delta-forced"?detail::delta_encode(v,64):compress<level::balanced>(v);total+=c.size();comp.push_back(std::move(c));}bytes dst(src.size());auto decode=[&](Fn fn){size_t p=0;for(auto& c:comp){auto n=std::min<size_t>(262144,src.size()-p);if(!fn(c,output(dst).subspan(p,n)))std::abort();p+=n;}};
std::vector<V> chosen;auto mode=comp[0][0];for(auto v:variants){std::string n=v.name;if(n=="v09" || ((n=="fold"||n=="copydouble")&&(mode==4||mode==5||mode==6)) || (n.starts_with("for")&&mode==8) || (n.starts_with("palette")&&mode==2) || (n.starts_with("sparse")&&mode==9) || (n=="deltaruns"&&mode==7))chosen.push_back(v);}
for(auto v:chosen){decode(v.fn);if(dst!=src)std::abort();}std::vector<std::array<double,9>> samples(chosen.size());for(unsigned round=0;round<9;++round)for(unsigned j=0;j<chosen.size();++j){auto k=(round+j)%chosen.size();auto start=clk::now();unsigned loops=0;double sec;do{decode(chosen[k].fn);++loops;sec=std::chrono::duration<double>(clk::now()-start).count();}while(sec<0.018);samples[k][round]=src.size()*loops/sec/1e6;}for(size_t k=0;k<chosen.size();++k){auto& v=samples[k];std::sort(v.begin(),v.end());std::cout<<name<<','<<src.size()<<','<<total<<','<<unsigned(mode)<<','<<chosen[k].name<<','<<v[4]<<','<<v.front()<<','<<v.back()<<'\n'<<std::flush;}}
}
