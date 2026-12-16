#include <lzpb/block.hpp>
#include <fstream>
#include <iostream>
#include <chrono>
#include <filesystem>
using namespace lzpb; using namespace lzpb::detail;
using clk=std::chrono::steady_clock;
// Test alternative token layouts with exactly the same LZ parse and literal stream.
template<unsigned L> bytes repack(view b) {
 if(b[0]!=byte(mode::compact_lz))return bytes(b.begin(),b.end());
 constexpr unsigned A=(1u<<L)-1,B=(1u<<(8-L))-1;
 auto c=b.subspan(5,get32(b.data()+1));auto l=b.subspan(5+c.size());bytes cmd;size_t p=0;
 while(p<c.size()){unsigned x=c[p++],ll=x>>4,ml=x&15,d=c[p]|(unsigned(c[p+1])<<8);p+=2;unsigned e;if(ll==15){if(!unvar(c,p,e))throw 1;ll+=e;}if(ml==15){if(!unvar(c,p,e))throw 1;ml+=e;}cmd.push_back(byte((std::min(ll,A)<<(8-L))|std::min(ml,B)));cmd.push_back(byte(d));cmd.push_back(byte(d>>8));if(ll>=A)var(cmd,ll-A);if(ml>=B)var(cmd,ml-B);}
 bytes r{byte(mode::compact_lz)};put32(r,cmd.size());r.insert(r.end(),cmd.begin(),cmd.end());r.insert(r.end(),l.begin(),l.end());return r;
}
template<unsigned L> bool dec(view s,output o){if(s.empty())return false;if(s[0]!=byte(mode::compact_lz))return lzpb::decompress<8>(s,o);s=s.subspan(1);if(s.size()<4)return false;size_t cs=get32(s.data());if(cs>s.size()-4)return false;auto c=s.subspan(4,cs),l=s.subspan(4+cs);size_t cp=0,lp=0,op=0;constexpr unsigned A=(1u<<L)-1,B=(1u<<(8-L))-1,W=1u<<L,M=std::min(12u,B-1),Batch=8;
 while(cp<c.size()){
  if(c.size()-cp>=Batch*3+1&&l.size()-lp>=Batch*W&&o.size()-op>=Batch*(W+16)){
   auto batch=[&]<bool Past>(){unsigned k=0;for(;k<Batch;++k){auto x=get32(c.data()+cp);unsigned ll=(x&255)>>(8-L),ml=x&B,d=(x>>8)&65535;if(ll>=A||ml>M||d<16)break;if constexpr(!Past)if(d>op+ll)break;auto q=o.data()+op;std::memcpy(q,l.data()+lp,W);q+=ll;std::memcpy(q,q-d,16);op+=ll+ml+4;lp+=ll;cp+=3;}return k;};auto k=op>=65535?batch.template operator()<true>():batch.template operator()<false>();if(k==Batch||cp==c.size())continue;
  }
  if(c.size()-cp<3)return false;unsigned x=c[cp++],ll=x>>(8-L),ml=x&B,d=c[cp]|(unsigned(c[cp+1])<<8);cp+=2;
  if(ll<A&&ml<=M&&d>=16&&d<=op+ll&&l.size()-lp>=W&&o.size()-op>=ll+16&&o.size()-op>=W){auto q=o.data()+op;std::memcpy(q,l.data()+lp,W);q+=ll;std::memcpy(q,q-d,16);op+=ll+ml+4;lp+=ll;continue;}
  unsigned e;if(ll==A){if(!unvar(c,cp,e))return false;ll+=e;}if(ml==B){if(!unvar(c,cp,e))return false;ml+=e;}if(ll>l.size()-lp||ll>o.size()-op)return false;if(ll)std::memcpy(o.data()+op,l.data()+lp,ll);op+=ll;lp+=ll;if(!d){if(ml||cp!=c.size()||!ll)return false;break;}ml+=4;if(d>op||ml>o.size()-op)return false;copy_match(o.data()+op,ml,d);op+=ml;
 }return op==o.size()&&lp==l.size();}
static volatile unsigned sink;
int main(int argc,char**argv){std::cout<<"data,layout,input_bytes,bytes,MBps,min,max\n";for(int f=1;f<argc;++f){std::ifstream in(argv[f],std::ios::binary);bytes src(std::istreambuf_iterator<char>(in),{});src.resize(std::min<size_t>(src.size(),1048576));std::vector<bytes> comp;for(size_t p=0;p<src.size();p+=262144)comp.push_back(compress<level::balanced>(view(src).subspan(p,std::min<size_t>(262144,src.size()-p))));struct C{const char* name;std::vector<bytes> b;bool(*fn)(view,output);size_t packed=0;std::array<double,7>a{};};std::vector<C> c;auto add=[&]<unsigned L>(const char* n){C v{n,{},dec<L>};for(auto& x:comp){v.b.push_back(repack<L>(x));v.packed+=v.b.back().size();}c.push_back(std::move(v));};C b{"baseline",comp,lzpb::decompress<8>};for(auto& x:comp)b.packed+=x.size();c.push_back(std::move(b));add.template operator()<2>("2+6");add.template operator()<3>("3+5");add.template operator()<4>("4+4");add.template operator()<5>("5+3");add.template operator()<6>("6+2");bytes dst(src.size());auto run=[&](C& q){size_t p=0;for(auto& x:q.b){auto n=std::min<size_t>(262144,src.size()-p);if(!q.fn(x,output(dst).subspan(p,n)))throw 2;p+=n;}sink=dst[src.size()/2];};for(auto& q:c){run(q);if(dst!=src)throw 3;}for(unsigned k=0;k<7;++k)for(unsigned j=0;j<c.size();++j){auto& q=c[(j+k)%c.size()];auto t=clk::now();unsigned loops=0;double s;do{run(q);++loops;s=std::chrono::duration<double>(clk::now()-t).count();}while(s<0.015);q.a[k]=src.size()*double(loops)/s/1e6;}for(auto& q:c){run(q);if(dst!=src)throw 4;std::ranges::sort(q.a);std::cout<<std::filesystem::path(argv[f]).filename().string()<<','<<q.name<<','<<src.size()<<','<<q.packed<<','<<q.a[3]<<','<<q.a[0]<<','<<q.a[6]<<'\n';}}}
