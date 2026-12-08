#pragma once
#include "sync.hpp"
namespace f03 {
// F03.2A bounded connected machine: ordinary CPU cycles, explicit resolved
// pads and ULA OUT controls. Character mux and keyboard/tape reads are not
// yet implemented. No fallback byte for any unsupported read.
struct SyncMachine {
 Machine cpu;
 Sync sync;
 bool connected=false;
 explicit SyncMachine(Rom r):cpu(std::move(r)){}
 const View& step(unsigned reset,int a0,int a1){
  const Bus& b=cpu.bus;
  sync.advance(cpu.time,command(b,a0,a1));
  if(!connected&&sync.nmi==1&&sync.wait==1)connected=true;
  const int n=connected?sync.nmi:1,w=connected?sync.wait:1;
  if(!bit(n)||!bit(w)){cpu.faulted=true;throw std::runtime_error("unresolved ULA control");}
  const unsigned intr=b.address>=0?unsigned((b.address>>6)&1):1;
  return cpu.step_with<true>({reset,unsigned(n),intr,unsigned(w)},[&](){
   if(b.iorq==0){
    if(b.mreq!=1)throw std::runtime_error("I/O bus ownership conflict");
    if(b.wr==0&&b.rd==1&&b.m1==1&&bit(a0)&&bit(a1))return b.drive;
    if(b.m1==0&&b.rd==1&&b.wr==1)return Z; // IM1 has no vector sample; others refuse unknown.
    if(b.rd==0||b.wr==0||b.m1==0)throw std::runtime_error("unimplemented I/O input or unresolved port");
   }
   return cpu.ordinary_data();
  });
 }
 // Explicitly bounded fixture only: no high-address M1 character capture,
 // hence transparent low address pads during its OUT cycles. Not a general
 // ZX81 pad policy; do not call this convenience function for real software.
 const View& fixture_step(unsigned reset=1){
  int a=cpu.bus.address;
  return step(reset,a<0?X:a&1,a<0?X:(a>>1)&1);
 }
};
}
