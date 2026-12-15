#define lzpb lzpb_old
#define te te_old
#include "reference/v09_block.hpp"
#undef lzpb
#undef te
#include <lzpb/block.hpp>
#include <chrono>
#include <iostream>
#include <fstream>
#include <random>
#include <string>
#include <iomanip>
using namespace lzpb;
using clk=std::chrono::steady_clock;
int main(){std::mt19937 r(1234); std::vector<std::pair<std::string,bytes>> data;auto read=[](const char* path){std::ifstream f(path,std::ios::binary);return bytes(std::istreambuf_iterator<char>(f),{});};
for(auto name:{"bash","git"}){auto a=read((std::string("/usr/bin/")+name).c_str());a.resize(524288);data.emplace_back(name,std::move(a));}bytes text;for(auto p:{"/usr/share/common-licenses/GPL-3","/usr/share/common-licenses/GFDL-1.3","/usr/share/common-licenses/LGPL-3","/usr/share/common-licenses/Apache-2.0","/usr/share/common-licenses/MPL-1.1"}){auto a=read(p);text.insert(text.end(),a.begin(),a.end());}data.emplace_back("text",text);
bytes a(1<<18);for(auto&x:a)x=byte(r());data.emplace_back("random",a);for(auto&x:a)x=byte(r()%16);data.emplace_back("palette16",a);for(auto&x:a)x=r()%16?0:byte(r());data.emplace_back("sparse",a);for(size_t i=0;i<a.size();i+=4){unsigned v=(unsigned(i/4)%1024)+r()%8;for(int j=0;j<4;++j)a[i+j]=byte(v>>(8*j));}data.emplace_back("uint32-grid",a);for(size_t i=0;i<a.size();++i)a[i]=(i%64<32)?byte(i%32):byte(r());data.emplace_back("mixed-repeat",a);
std::cout<<"dataset,input_bytes,compressed_bytes,mode,old_MBps,new_MBps\n"<<std::fixed<<std::setprecision(3);
for(auto& [name,src]:data){std::vector<bytes> comp;size_t total=0;for(size_t p=0;p<src.size();p+=262144){auto c=lzpb_old::compress<lzpb_old::level::balanced>(view(src).subspan(p,std::min<size_t>(262144,src.size()-p))); total+=c.size();comp.push_back(std::move(c));}bytes dst(src.size());auto decode=[&](bool newer){size_t p=0;for(auto& c:comp){auto n=std::min<size_t>(262144,src.size()-p);bool ok=newer?lzpb::decompress<8>(c,output(dst).subspan(p,n)):lzpb_old::decompress<8>(c,output(dst).subspan(p,n));if(!ok)std::abort();p+=n;}};for(bool b:{false,true}){decode(b);if(dst!=src)std::abort();}std::array<std::array<double,9>,2> samples{};for(unsigned round=0;round<9;++round)for(unsigned j=0;j<2;++j){bool b=(round+j)%2;auto start=clk::now();unsigned loops=0;double sec;do{decode(b);++loops;sec=std::chrono::duration<double>(clk::now()-start).count();}while(sec<0.035);samples[b][round]=src.size()*loops/sec/1e6;}for(auto& v:samples)std::sort(v.begin(),v.end());std::cout<<name<<','<<src.size()<<','<<total<<','<<unsigned(comp[0][0])<<','<<samples[0][4]<<','<<samples[1][4]<<'\n'<<std::flush;}
}
