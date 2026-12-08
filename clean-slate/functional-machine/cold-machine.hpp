#pragma once
#include "video-machine.hpp"
namespace f03 {
// Fresh machine, conditional clock-first H0 initial condition from U15.8.
// No checkpoint or RAM initialization from reference cuts.
struct ColdMachine:VideoMachine{
 int key_row=-1,key_col=-1;
 explicit ColdMachine(Rom r):VideoMachine(std::move(r)){
  character.prior_d6=character.clamp=character.clamp_next=X;
  character.code=character.inverse=character.qualified=character.cpu_byte=X;
  path.q20=path.previous_reset=path.pending0=path.pending1=X;
 }
 static int input(const Bus& b,int row=-1,int col=-1){
  if(b.iorq!=0||b.rd!=0||b.address<0||(b.address&1))return Z;
  int v=0x7f; // frozen no-key, idle EAR, region adapter; not arbitrary port data
  if(row>=0&&col>=0&&(b.address&(1<<row))==0)v&=~(1<<col);
  return v;
 }
 const View& step(){return step_port(input(cpu.bus,key_row,key_col));}
 // The peripheral owner supplies a byte or Z on the current held bus only.
 const View& step_port(int io){
  if(cpu.faulted)throw std::runtime_error("machine fault latched");
  try{
   const auto& b=cpu.bus;
   const auto t=cpu.time;const int a=b.address,old=path.previous_mreq;
   if(b.m1==0&&b.drive!=Z)throw std::runtime_error("unqualified M1 drive");
   path.advance(t,b,cpu.mem,sync,character,io);
   serializer.advance(t,b,path,character,sync,old);
   path.capture(t,b,character);
   if(!connected&&sync.nmi==1&&sync.wait==1)connected=true;
   int n=connected?sync.nmi:1,w=connected?sync.wait:1;
   if(!bit(n)||!bit(w))throw std::runtime_error("unresolved ULA control");
   return cpu.step_with<true>({t>=16?1u:0u,unsigned(n),a<0?1u:unsigned((a>>6)&1),unsigned(w)},
      [&]{return character.cpu_byte;});
  }catch(...){cpu.faulted=true;throw;}
 }
};
}
