#include "gma2port/console.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <unistd.h>
#include <zlib.h>
using namespace gma2port;
namespace {using Bytes=std::vector<unsigned char>;
void u(Bytes& b,std::uint64_t x,unsigned n=4){for(unsigned i=0;i<n;++i)b.push_back(static_cast<unsigned char>((x>>(8*i))&255U));}
void patch(Bytes& b,std::size_t at,std::uint64_t x,unsigned n=8){for(unsigned i=0;i<n;++i)b.at(at+i)=static_cast<unsigned char>((x>>(8*i))&255U);}
void gz(const std::filesystem::path& path,const Bytes& b){auto file=gzopen(path.c_str(),"wb");assert(file);assert(gzwrite(file,b.data(),static_cast<unsigned>(b.size()))==static_cast<int>(b.size()));assert(gzclose(file)==Z_OK);}
Console::Result run(Console& c,Programmer& p,const std::string& line){const auto cmd=parse_command(line);const auto pp=c.apply_programmer(cmd,p);auto r=c.apply(cmd,p);return r.message.empty()?Console::Result{pp.ok,pp.message}:r;}}
int main(){const auto path=std::filesystem::temp_directory_path()/std::filesystem::path("stage6-empty-"+std::to_string(getpid())+".show.gz");Bytes data;for(char c:std::string("MA DATA"))data.push_back(static_cast<unsigned char>(c));data.push_back(0);u(data,0x03093f0b);u(data,91);const auto endpoint=data.size();u(data,0,8);data.resize(data.size()+24);u(data,1);u(data,92);const auto pool_end=data.size();u(data,0,8);data.resize(data.size()+32);u(data,3);u(data,0);u(data,0);u(data,0);patch(data,pool_end,data.size());patch(data,endpoint,data.size());gz(path,data);
 Console c;Programmer p;ExecutorBank bank;bank.new_show();c.set_executors(&bank);assert(run(c,p,"Fixture 1 At 50").ok&&run(c,p,"Store Cue 1").ok);
 const auto result=run(c,p,"Load "+path.string());if(!result.ok)std::cerr<<result.message<<'\n';assert(result.ok&&c.cues().empty()&&c.source_show()==path.string()&&p.selection().empty()&&!c.timer_exists(1));
 data.pop_back();gz(path,data);assert(!run(c,p,"Load "+path.string()).ok);assert(c.source_show()==path.string()&&c.cues().empty()&&c.frames_sent()==0);std::filesystem::remove(path);std::cout<<"Verified empty native sequence collection loaded without fake cue/timer; malformed input refused PASS\n";}
