#include "session.hpp"
#include <fstream>
#include <iostream>
#include <algorithm>
#include <chrono>
using f037::Session;using f037::SaveRecorder;using f03::Tick;
static void require(bool b,const char* why){if(!b)throw std::runtime_error(why);}
static constexpr Tick scan=256680;
static uint64_t k(unsigned i){return 1ULL<<i;}
static void file(const std::string& path,const std::vector<uint8_t>& bytes){std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());require(bool(f),"evidence");}
static unsigned get(const std::vector<uint8_t>& p,unsigned addr){size_t i=addr-0x4009;return unsigned(p.at(i))+256u*p.at(i+1);}
static void put(std::vector<uint8_t>& p,unsigned addr,unsigned v){size_t i=addr-0x4009;p.at(i)=uint8_t(v);p.at(i+1)=uint8_t(v>>8);}
int main(int argc,char**argv){
 require(argc==3,"ROM evidence-dir");
 f03::Rom rom{};std::ifstream rf(argv[1],std::ios::binary);require(bool(rf.read(reinterpret_cast<char*>(rom.data()),rom.size())),"ROM");
 Session s(rom);const std::string dir=argv[2];
 auto run=[&](Tick until){while(s.time()<until){auto n=std::min(Session::max_batch_grids,until-s.time());if(s.advance(n)!=n){require(s.recording().state==SaveRecorder::Armed,"partial advance");return false;}}return true;};
 auto mask=[&](uint64_t b){for(unsigned i=0;i<40;++i)s.set_key(i/5,i%5,(b>>i)&1);};
 auto key=[&](uint64_t b){mask(b);bool ok=run(s.time()+9*scan);mask(0);if(ok)run(s.time()+10*scan);};
 auto word=[&](unsigned addr){auto x=s.workshop_read(addr,addr+2);return unsigned(x[0])+256u*x[1];};
 require(run(38163414),"boot");for(auto b:{k(15),k(20),k(25),k(16),k(30)})key(b);
 require(run(s.time()+120*scan),"program settle");
 const std::vector<uint8_t> original={0,10,9,0,245,30,126,130,0,0,0,0,118};
 require(s.workshop_listing()==original,"reference PRINT 2");
 // Exact W1 pre-pulse preparation on its previously qualified fixture.
 key(k(6));key(k(0)|k(25));for(auto i:{14u,12u,6u,14u})key(k(i));key(k(0)|k(25));key(k(30));
 if(s.recording().state!=SaveRecorder::Armed)run(s.time()+120*scan);
 const auto arm=s.time();require(arm==133601495&&s.begin_recording(false),"W1 SAVE arm");
 while(s.workshop_read(0x4027,0x4028)[0]!=255){require(s.advance(1)==1&&s.time()-arm<260000,"prepare");}
 require(s.time()-arm==380&&s.recording().pulses==0,"W1 aperture");
 auto base=s.workshop_read(0x4009,word(0x4014));require(base.size()==923,"W1 image size");
 file(dir+"/reference.p",base);
 const unsigned d=get(base,0x400c),e=get(base,0x4014);
 require(d==0x407d+original.size()&&e==0x4009+base.size(),"template bounds");
 require(std::equal(original.begin(),original.end(),base.begin()+(0x407d-0x4009)),"template line");

 std::cout<<"F037W4H TEMPLATE PASS"<<std::endl;
}
