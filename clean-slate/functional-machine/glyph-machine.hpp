#pragma once
#include "character.hpp"
namespace f03 {
// Functional ROM select/refresh boundary. Two pending ROM responses preserve
// the qualified reference's modeled address-to-byte ordering. No gate loop.
struct AddressView{
 int address=X,a0=X,a1=X;
};
struct RomPath {
 int q20=0,previous_mreq=1,previous_reset=0;
 int pending0=Z,pending1=Z;
 int rom_cs=1,ram_cs=1,enable=0;
 // First three wanted values and first four arrived values; last holds
 // from phase 4 through end of grid. Capture cannot change ROM address
 // during M1: pad drivers are disabled by that same M1.
 std::array<int,3> addresses{},wanted{};
 std::array<int,5> arrived{},raw{};
 void select(const Bus& b,int qualified){
  const int reset=inv(b.m1);
  enable=nor(inv(qualified),reset);
  if(reset==1)q20=0;
  else if(reset==0&&previous_mreq==1&&b.mreq==0){
   q20=previous_reset==1?(enable==0?0:X):enable;
  }else if(reset!=0)q20=X;
  previous_mreq=b.mreq;previous_reset=reset;
  const int a14=b.address<0?X:(b.address>>14)&1;
  const int ram=nor(b.mreq,inv(a14)),ordinary=nor(b.mreq,a14);
  ram_cs=inv(ram);rom_cs=inv(nor(ram,nor(q20,ordinary)));
 }
 AddressView address(const Bus& b,int code,int row)const{
  if(b.address<0)return {};
  if(enable==0)return {b.address&0x1fff,b.address&1,(b.address>>1)&1};
  if(enable!=1)return {};
  const int a0=row<0?X:row&1,a1=row<0?X:(row>>1)&1;
  return {code<0||row<0?X:(b.address&0x1e00)|(code<<3)|row,a0,a1};
 }
 int wanted_byte(const Memory& m,int a)const{
  return rom_cs==1?Z:rom_cs!=0||a<0?X:m.rom[a];
 }
 static int source(int rom,int ram,int drive){
  const int mem=rom==Z?ram:ram==Z?rom:X;
  if(mem==X||drive==X)return X;
  if(drive>=0)return drive;
  return mem==Z?255:mem; // qualified conditional fixture pullup
 }
 void advance(Tick t,const Bus& b,const Memory& mem,Sync& s,const Character& c,int io=Z){
  select(b,c.qualified);
  if(s.seen&&(t&3)==0)s.transition(true,s.previous);
  const auto a=address(b,c.code,s.row);
  addresses[0]=a.address;wanted[0]=wanted_byte(mem,a.address);
  auto cmd=command(b,a.a0,a.a1);
#ifdef BC024B_ROM_REUSE
  // The divided edge above has already executed. If the first command
  // needs no transition, no input to address/wanted/command can change
  // during the remaining two evaluations. Preserve every phase slot.
  if(s.seen&&cmd==s.previous&&!s.pending()){
   addresses[1]=addresses[2]=addresses[0];
   wanted[1]=wanted[2]=wanted[0];
  }else{
#endif
  if(!s.seen||cmd!=s.previous||s.pending())s.transition(false,cmd);
  const auto a1=address(b,c.code,s.row);
  addresses[1]=a1.address;wanted[1]=wanted_byte(mem,a1.address);
  cmd=command(b,a1.a0,a1.a1);
  if(cmd!=s.previous||s.pending())s.transition(false,cmd);
  const auto a2=address(b,c.code,s.row);
  addresses[2]=a2.address;wanted[2]=wanted_byte(mem,a2.address);
  if(command(b,a2.a0,a2.a1)!=s.previous||s.pending())
   throw std::runtime_error("unqualified changing pad command");
#ifdef BC024B_ROM_REUSE
  }
#endif
  arrived={pending0,pending1,wanted[0],wanted[1],wanted[2]};
  pending0=pending1=wanted[2];
  const int ram=b.rd==0&&ram_cs!=1?(ram_cs==0&&b.address>=0?mem.ram[b.address&0x3fff]:X):Z;
  for(unsigned i=0;i<5;i++)raw[i]=source(arrived[i],ram,b.drive==Z?io:b.drive);
 }
 // This is the raw resolved source before the NOP clamp. M1 may
 // not be CPU-driven. The first four modeled source phases are explicit;
 // the rest use the previously qualified held-source recurrence.
 void capture(Tick t,const Bus& b,Character& c)const{
  if(b.m1!=0|| (raw[0]==raw[4]&&raw[1]==raw[4]&&raw[2]==raw[4]&&raw[3]==raw[4])){
   c.advance(t,b,raw[4]);return;
  }
  const bool eligible=b.mreq==0&&b.address>=0&&(b.address&0x8000)&&b.halt==1;
  const unsigned p=unsigned(t&3);const bool was=c.prior_capture;
  c.capture_phase=-1;
  // M1 is held low; at phases 0..2 C is high only in grid mod4=3.
  for(int i=0;i<3;i++)c.one(p==3,eligible,raw[i],false);
  const bool cap3=p==3&&!was;
  c.one(false,eligible,raw[3],cap3);
  if(cap3)c.capture_phase=3;
  if(p==2){
   c.held(1,false,eligible,raw[4]);
   c.held(3,true,eligible,raw[4]);
   c.one(true,eligible,raw[4],!was);
   if(!was)c.capture_phase=8;
   c.held(3,true,eligible,raw[4]);
  }else c.held(8,false,eligible,raw[4]);
  c.prior_capture=p==2;
 }
};
struct GlyphMachine {
 Machine cpu;Sync sync;Character character;RomPath path;
 bool connected=false;
 explicit GlyphMachine(Rom r):cpu(std::move(r)){}
 const View& step(unsigned reset=1){return step_observed(reset,[](Tick,const Bus&,const RomPath&,const Character&,const Sync&,int){});}
 template<class Observer> const View& step_observed(unsigned reset,Observer&& observe){
  if(cpu.faulted)throw std::runtime_error("machine fault latched");
  try{
   const Bus& b=cpu.bus;
   if(b.m1==0&&b.drive!=Z)throw std::runtime_error("unqualified M1 drive");
   if(b.iorq==0&&b.rd==0)throw std::runtime_error("unimplemented I/O input");
   const int previous_mreq=path.previous_mreq;
   path.advance(cpu.time,b,cpu.mem,sync,character);
   observe(cpu.time,b,path,character,sync,previous_mreq);
   path.capture(cpu.time,b,character);
   if(!connected&&sync.nmi==1&&sync.wait==1)connected=true;
   int n=connected?sync.nmi:1,w=connected?sync.wait:1;
   if(!bit(n)||!bit(w))throw std::runtime_error("unresolved ULA control");
   int a=b.address;
   int data=character.cpu_byte;
   // An ACK with no supplied vector must not consume a pullup as a vector.
   if(b.iorq==0&&b.m1==0)data=Z;
   return cpu.step_with<true>({reset,unsigned(n),a<0?1u:unsigned((a>>6)&1),unsigned(w)},[&]{return data;});
  }catch(...){cpu.faulted=true;throw;}
 }
};
}
