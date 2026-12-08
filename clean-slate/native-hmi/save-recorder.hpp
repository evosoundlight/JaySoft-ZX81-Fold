#pragma once
// F03.7H2 native recording observer. Decoder sees only frame falling edges;
// independently observed ROM source reads are validation, never output bytes.
#include "../functional-machine/ear-transport.hpp"
namespace f037 {
struct SaveRecorder {
 enum State {Idle,Armed,Recording,Complete,Cancelled,Failed,Discarding};
 State state=Idle;
 f03::Tick arm=0,finish=0,first=0,last=0,cancel_at=0;
 size_t pulses=0;
 unsigned burst=0,bits=0,byte=0;
 std::vector<uint8_t> name,stream,reads,payload;
 static constexpr size_t limit=128+16384-9;
 bool busy()const{return state==Armed||state==Recording||state==Discarding;}
 void fail(){state=Failed;payload.clear();}
 bool try_arm(const f03::TapeMachine& m){
  if(busy())return false;
  const auto& b=m.cpu.bus;
  if(b.m1!=0||b.mreq!=0||b.rd!=0||b.address!=0x02fb||m.cpu.mem.rom[0x02fb]!=0xeb)return false;
  const int ptr=m.cpu.save_name_pointer();
  if(ptr<0x4000||ptr>=0x8000)return false;
  std::vector<uint8_t> n;
  for(int a=ptr;a<0x8000&&n.size()<128;++a){
   const int v=m.cpu.mem.read(uint16_t(a));
   if(v<0||v>255)return false;
   n.push_back(uint8_t(v));if(v&128)break;
  }
  if(n.empty()||!(n.back()&128))return false;
  *this=SaveRecorder{};
  state=Armed;arm=m.cpu.time;name=std::move(n);return true;
 }
 bool start(){if(state!=Armed)return false;state=Recording;return true;}
 // Discard partial cassette; Session holds physical SPACE until ROM REPORT-D.
 bool cancel(f03::Tick now){
  if(state!=Armed&&state!=Recording)return false;
  state=Discarding;cancel_at=now;stream.clear();reads.clear();payload.clear();return true;
 }
 bool end_bit(){
  if(burst!=4&&burst!=9)return false;
  byte=(byte<<1)|(burst==9);
  if(++bits==8){
   if(stream.size()>=limit)return false;
   stream.push_back(uint8_t(byte));bits=byte=0;
  }
  return true;
 }
 void observe(const f03::TapeMachine& m,const f03::Bus& b,const f03::View& v,int old){
  if(state!=Recording&&state!=Discarding)return;
  const auto t=m.cpu.time-1;
  const bool returned=v[11]&&b.m1==0&&b.mreq==0&&b.address==0x0207;
  if(state==Discarding){
   if(v[11]&&b.m1==0&&b.mreq==0&&b.address==0x03a6){state=Cancelled;finish=m.cpu.time;}
   else if(t-cancel_at>f03::grid_hz){fail();finish=m.cpu.time;}
   return;
  }
  if(t-arm>900*f03::grid_hz){fail();finish=m.cpu.time;return;}
  if(old==1&&m.sync.frame.q==0){
   if(!pulses){first=t;burst=1;}
   else if(t-last>8000){if(!end_bit()){fail();finish=m.cpu.time;return;}burst=1;}
   else if(++burst>9){fail();finish=m.cpu.time;return;}
   ++pulses;last=t;
  }
  if(v[11]&&b.mreq==0&&b.m1==1&&b.rd==0&&b.address>=0x4000&&v[28]==0x031f){
   const int d=m.cpu.mem.read(uint16_t(b.address));
   if(d<0||d>255||reads.size()>=limit){fail();finish=m.cpu.time;return;}
   reads.push_back(uint8_t(d));
  }
  if(!returned)return;
  finish=m.cpu.time;
  if(!pulses||!end_bit()||bits||stream!=reads||stream.size()<name.size()+13||
     !std::equal(name.begin(),name.end(),stream.begin())){fail();return;}
  std::vector<uint8_t> data(stream.begin()+name.size(),stream.end());
  if(data.size()>16384-9||0x4009+data.size()!=size_t(data[11]+256*data[12])){fail();return;}
  payload=std::move(data);state=Complete;
 }
};
}
