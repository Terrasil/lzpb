#include <lzpb.hpp>
#include <chrono>
#include <iostream>
#include <fstream>
#include <random>
#include <string>
#include <iomanip>
#include <filesystem>
using namespace lzpb;
using clk=std::chrono::steady_clock;
static volatile unsigned sink;
int main(int argc,char** argv){bool train=argc>1&&std::string_view(argv[1])=="train";std::mt19937 r(train?4567:1234); std::vector<std::pair<std::string,bytes>> data;auto read=[](const char* path){std::ifstream f(path,std::ios::binary);if(!f)std::abort();return bytes(std::istreambuf_iterator<char>(f),{});};
for(auto name:train?std::array{"ls","grep"}:std::array{"bash","git"}){auto a=read((std::string("/usr/bin/")+name).c_str());a.resize(std::min<size_t>(a.size(),524288));data.emplace_back(name,std::move(a));}bytes text;for(auto p:{"/usr/share/common-licenses/GPL-3","/usr/share/common-licenses/GFDL-1.3","/usr/share/common-licenses/LGPL-3","/usr/share/common-licenses/Apache-2.0","/usr/share/common-licenses/MPL-1.1"}){auto a=read(p);text.insert(text.end(),a.begin(),a.end());}if(train){text=read("/usr/share/common-licenses/GPL-2");}data.emplace_back("text",text);
bytes a(1<<18);for(auto&x:a)x=byte(r());data.emplace_back("random",a);for(auto&x:a)x=byte(r()%16);data.emplace_back("palette16",a);for(auto&x:a)x=r()%16?0:byte(r());data.emplace_back("sparse",a);for(size_t i=0;i<a.size();i+=4){unsigned v=(unsigned(i/4)%1024)+r()%8;for(int j=0;j<4;++j)a[i+j]=byte(v>>(8*j));}data.emplace_back("uint32-grid",a);for(size_t i=0;i<a.size();++i)a[i]=(i%64<32)?byte(i%32):byte(r());data.emplace_back("mixed-repeat",a);
std::cout<<"dataset,input_bytes,compressed_bytes,median_MBps,min_MBps,max_MBps\n"<<std::fixed<<std::setprecision(3);
for(auto& [name,src]:data){std::vector<bytes> comp;size_t total=0;for(size_t p=0;p<src.size();p+=262144){auto c=compress<level::balanced>(view(src).subspan(p,std::min<size_t>(262144,src.size()-p))); total+=c.size();comp.push_back(std::move(c));}bytes dst(src.size());auto decode=[&](){size_t p=0;for(auto& c:comp){auto n=std::min<size_t>(262144,src.size()-p);if(!decompress<8>(c,output(dst).subspan(p,n)))std::abort();p+=n;}sink=dst[src.size()/2];};decode();if(dst!=src)std::abort();std::array<double,9> samples{};for(unsigned round=0;round<9;++round){auto start=clk::now();unsigned loops=0;double sec;do{decode();++loops;sec=std::chrono::duration<double>(clk::now()-start).count();}while(sec<(train?0.008:0.025));samples[round]=src.size()*loops/sec/1e6;}if(dst!=src)std::abort();std::sort(samples.begin(),samples.end());std::cout<<name<<','<<src.size()<<','<<total<<','<<samples[4]<<','<<samples[0]<<','<<samples[8]<<'\n'<<std::flush;}
}
