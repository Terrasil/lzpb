#pragma once
#include <lzpb/block.hpp>
namespace tune {using namespace lzpb; using namespace lzpb::detail;
template<bool compact,unsigned Batch,bool Wide,unsigned M=12,unsigned W=16,unsigned D=16,bool Tight=false> inline bool decode_bulk(view s,output out) noexcept {
 if(s.size()<4)return false;std::size_t cs=get32(s.data());if(cs>s.size()-4)return false;auto c=s.subspan(4,cs);auto l=s.subspan(4+cs);std::size_t cp=0,lp=0,op=0;constexpr unsigned lim=compact?15:255;
 while(cp<c.size()){
  constexpr unsigned stride=compact?3:4;
  if constexpr(Batch != 0) if(c.size()-cp>=Batch*stride+(compact?1:0)&&l.size()-lp>=Batch*16&&out.size()-op>=Batch*(14+W)){
   auto batch=[&]<bool Past>(){unsigned k=0;for(;k<Batch;++k){auto x=get32(c.data()+cp);unsigned ll,ml,d;if constexpr(compact){ll=(x>>4)&15;ml=x&15;d=(x>>8)&65535;}else{ll=x&255;ml=(x>>8)&255;d=x>>16;}
    if(ll>14||ml>M||d<D)break;
    if constexpr(!Past)if(d>op+ll)break;
    auto q=out.data()+op;std::memcpy(q,l.data()+lp,16);q+=ll;if constexpr(D==8){if(d<16){std::memcpy(q,q-d,8);std::memcpy(q+8,q+8-d,8);if constexpr(W>=24)std::memcpy(q+16,q+16-d,8);if constexpr(W>=32)std::memcpy(q+24,q+24-d,8);}else{std::memcpy(q,q-d,16);if constexpr(W==24)std::memcpy(q+16,q+16-d,8);if constexpr(W==32)std::memcpy(q+16,q+16-d,16);}}else{std::memcpy(q,q-d,16);if constexpr(W==24)std::memcpy(q+16,q+16-d,8);if constexpr(W==32)std::memcpy(q+16,q+16-d,16);}op+=ll+ml+4;lp+=ll;cp+=stride;
   }return k;};
   auto count=op>=65535?batch.template operator()<true>():batch.template operator()<false>();if(count==Batch||cp==c.size())continue;
  }
if(c.size()-cp<(compact?3:4))return false;unsigned ll,ml,d;
 if constexpr(compact){unsigned x=c[cp++];ll=x>>4;ml=x&15;d=unsigned(c[cp])|(unsigned(c[cp+1])<<8);cp+=2;}else{auto x=get32(c.data()+cp);cp+=4;ll=x&255;ml=(x>>8)&255;d=x>>16;}
  // Bounded speculative copies for frequent short phrases. No external padding needed.
  if constexpr(Tight){if(ll<=14&&ml<=M&&d>=D&&d<=op+ll&&l.size()-lp>=16&&out.size()-op>=ll+W){auto* q=out.data()+op;std::memcpy(q,l.data()+lp,16);q+=ll;if constexpr(D==8){if(d<16){std::memcpy(q,q-d,8);std::memcpy(q+8,q+8-d,8);if constexpr(W>=24)std::memcpy(q+16,q+16-d,8);if constexpr(W>=32)std::memcpy(q+24,q+24-d,8);}else{std::memcpy(q,q-d,16);if constexpr(W==24)std::memcpy(q+16,q+16-d,8);if constexpr(W==32)std::memcpy(q+16,q+16-d,16);}}else{std::memcpy(q,q-d,16);if constexpr(W==24)std::memcpy(q+16,q+16-d,8);if constexpr(W==32)std::memcpy(q+16,q+16-d,16);}op+=ll+ml+4;lp+=ll;continue;}}
  if(ll<lim&&ml<lim&&ll<=8&&ml<=12&&d>=8&&d<=op+ll&&l.size()-lp>=8&&out.size()-op>=ll+16){
   auto* q=out.data()+op;std::memcpy(q,l.data()+lp,8);q+=ll;if(d>=16)std::memcpy(q,q-d,16);else{std::memcpy(q,q-d,8);std::memcpy(q+8,q+8-d,8);}op+=ll+ml+4;lp+=ll;continue;
  }
  unsigned e;if(ll==lim){if(!unvar(c,cp,e))return false;ll+=e;}if(ml==lim){if(!unvar(c,cp,e))return false;ml+=e;}
  if(ll>l.size()-lp||ll>out.size()-op)return false;if(ll){if(ll<=8&&l.size()-lp>=8&&out.size()-op>=8)std::memcpy(out.data()+op,l.data()+lp,8);else std::memcpy(out.data()+op,l.data()+lp,ll);op+=ll;lp+=ll;}
  if(!d){if(ml||cp!=c.size()||!ll)return false;break;}ml+=4;if(d>op||ml>out.size()-op)return false;
  if(d>=8&&ml<=16&&out.size()-op>=16){auto* q=out.data()+op;if(d>=16)std::memcpy(q,q-d,16);else{std::memcpy(q,q-d,8);std::memcpy(q+8,q+8-d,8);}}else copy_match(out.data()+op,ml,d);op+=ml;
 }
 return op==out.size()&&lp==l.size();
}
template<unsigned B,unsigned M=12,unsigned W=16,unsigned D=16,bool T=false> bool dec(view s,output o) noexcept {if(s.empty()||o.size()>max_chunk_size)return false;if(s[0]==byte(mode::compact_lz))return tune::decode_bulk<true,B,true,M,W,D,T>(s.subspan(1),o);if(s[0]==byte(mode::fixed_lz))return tune::decode_bulk<false,B,true,M,W,D,T>(s.subspan(1),o);return lzpb::decompress<B>(s,o);}
}
