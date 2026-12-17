#include <lzpb.hpp>
#include <random>
#include <cstdlib>
#include <iostream>
using namespace lzpb;
void check(bool v){if(!v)std::abort();}
int main(){
 static_assert(compress_bound(256*1024)==256*1024+1);
 constexpr auto chunk=65536u;
 bytes src(chunk*2+37), packed, scratch(chunk+1), dst(chunk);
 std::mt19937 rng(42);
 for(std::size_t i=0;i<src.size();++i)src[i]=i<chunk?byte(i%37):byte(rng());
 auto write=[&](view b){packed.insert(packed.end(),b.begin(),b.end());return true;};
 stream_writer<level::balanced,chunk> w;
 check(w.begin(write));check(!w.begin(write));check(!w.push({},write));
 for(std::size_t i=0;i<src.size();i+=chunk)check(w.push(view(src).subspan(i,std::min<std::size_t>(chunk,src.size()-i)),write));
 check(w.finish(write));check(!w.finish(write));
 auto run=[&]<unsigned Batch>(){
  std::size_t p=0, produced=0;
  auto read=[&](output b){if(b.size()>packed.size()-p)return false;std::memcpy(b.data(),packed.data()+p,b.size());p+=b.size();return true;};
  stream_reader<Batch> reader;check(reader.begin(read)==stream_status::ok);
  auto r=reader.next(read,{},{});check(r.status==stream_status::need_output_buffer&&r.size==chunk);
  auto saved=p;r=reader.next(read,{},dst);check(r.status==stream_status::need_input_buffer&&p==saved);
  r=reader.next(read,scratch,dst);check(bool(r)&&r.size==chunk);check(std::equal(dst.begin(),dst.end(),src.begin()));produced+=r.size;
  for(;;){r=reader.next(read,scratch,dst);if(r.status==stream_status::end)break;check(bool(r));check(std::equal(dst.begin(),dst.begin()+r.size,src.begin()+produced));produced+=r.size;}
  check(produced==src.size()&&p==packed.size());check(reader.next(read,scratch,dst).status==stream_status::end);
 };run.template operator()<0>();run.template operator()<8>();run.template operator()<16>();run.template operator()<32>();
 {bytes raw{1,9,37,42},f;auto wr=[&](view b){f.insert(f.end(),b.begin(),b.end());return true;};stream_writer<level::ultra_fast,4> sw;check(sw.begin(wr)&&sw.push(raw,wr)&&sw.push(view(raw).first(1),wr)&&sw.finish(wr));std::size_t p=0;auto rd=[&](output b){if(b.size()>f.size()-p)return false;std::memcpy(b.data(),f.data()+p,b.size());p+=b.size();return true;};stream_reader<> sr;check(sr.begin(rd)==stream_status::ok);check(bool(sr.next(rd,{},dst)));check(std::equal(raw.begin(),raw.end(),dst.begin()));auto last=sr.next(rd,{},dst);check(bool(last)&&last.size==1&&dst[0]==raw[0]);check(sr.next(rd,{},dst).status==stream_status::end);}
 auto a=pack(src,chunk);auto idx=archive_index::open(view(a).first(16+3*16),a.size());check(bool(idx)&&idx->count()==3&&idx->raw_size()==src.size());
 auto read_at=[&](std::uint64_t at,output b){if(at>a.size()||b.size()>a.size()-at)return false;std::memcpy(b.data(),a.data()+at,b.size());return true;};
 for(auto i:{2u,0u,1u}){auto r=idx->decode(i,read_at,scratch,dst);check(bool(r));check(std::equal(dst.begin(),dst.begin()+r.size,src.begin()+i*chunk));}
 check(!archive_index::open(view(a).first(16+3*16),a.size()-1));
 check(!archive_index::open(view(a).first(16+2*16),a.size()));
 auto av=archive_view::open(a);check(bool(av));archive_cursor<> cursor(*av);check(cursor.next({}).status==stream_status::need_output_buffer);
 for(std::size_t i=0;i<3;++i){auto r=cursor.next(dst);check(bool(r));check(std::equal(dst.begin(),dst.begin()+r.size,src.begin()+i*chunk));}check(cursor.next(dst).status==stream_status::end);
 bytes small;auto wr=[&](view b){small.insert(small.end(),b.begin(),b.end());return true;};stream_writer<level::fast,64> sw;check(sw.begin(wr)&&sw.push(view(src).first(64),wr)&&sw.finish(wr));
 for(std::size_t limit=0;limit<small.size();++limit){std::size_t p=0;auto rd=[&](output b){if(b.size()>limit-p)return false;std::memcpy(b.data(),small.data()+p,b.size());p+=b.size();return true;};stream_reader<> sr;if(sr.begin(rd)!=stream_status::ok)continue;for(;;){auto r=sr.next(rd,scratch,dst);check(r.status!=stream_status::end);if(!r)break;}}
 auto v=view(src).first(4096);
 check(compress<level::ultra_fast>(v)==compress(v,level::ultra_fast));check(compress<level::fast>(v)==compress(v,level::fast));check(compress<level::balanced>(v)==compress(v,level::balanced));check(compress<level::dense>(v)==compress(v,level::dense));check(compress<level::ultra_dense>(v)==compress(v,level::ultra_dense));
 std::cout<<"linear stream, buffer retry, RAW, truncated stream, mapped cursor, indexed I/O, compile-time levels: PASS\n";
}
