#include <te/compression_archive.hpp>
#include <thread>
#include <cstdlib>
#include <iostream>
using namespace te::compression;
int main(){bytes a(300001);for(size_t i=0;i<a.size();++i)a[i]=byte(i%51);auto p=pack(a,65536);auto ar=archive_view::open(p);if(!ar||ar->count()!=5||ar->raw_size()!=a.size())return 1;bytes out(a.size());{std::vector<std::jthread> t;for(size_t i=0;i<ar->count();++i)t.emplace_back([&,i]{auto inf=ar->info(i);if(!ar->decode(i,output(out).subspan(i*65536,inf->raw_size)))std::abort();});}if(out!=a||archive_view::open(view(p).first(p.size()-1)))return 2;auto empty=pack({});if(!archive_view::open(empty))return 3;std::cout<<"archive random access, parallel decoding, truncation and empty archive: PASS\n";}
