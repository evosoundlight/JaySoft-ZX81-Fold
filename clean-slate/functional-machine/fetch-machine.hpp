#pragma once
#include "character.hpp"
namespace f03 {
// Bounded connection for ordinary memory and high RAM M1 only. ROM-side
// refresh mux, Q20 selection and changing intra-grid sources remain F03.3.
// Caller must not treat this synthetic pad policy as a general ZX81 engine.
struct FetchMachine {
 Machine cpu;
 Sync sync;
 Character character;
 bool connected=false;
 explicit FetchMachine(Rom r):cpu(std::move(r)){}
 const View& fixture_step(unsigned reset=1){
  const Bus& b=cpu.bus;
  const int a=b.address,a0=a<0?X:a&1,a1=a<0?X:(a>>1)&1;
  sync.advance(cpu.time,command(b,a0,a1));
  if(!connected&&sync.nmi==1&&sync.wait==1)connected=true;
  int n=connected?sync.nmi:1,w=connected?sync.wait:1;
  if(!bit(n)||!bit(w)){cpu.faulted=true;throw std::runtime_error("unresolved ULA control");}
  int raw=Z;
  const bool read=b.mreq==0&&b.rd==0&&b.wr==1&&b.iorq==1&&a>=0;
  const bool high_m1=read&&b.m1==0&&(a&0x8000);
  if(reset){
   if(high_m1){
    if(!(a&0x4000)){cpu.faulted=true;throw std::runtime_error("high ROM M1 not qualified");}
    if(b.drive!=Z){cpu.faulted=true;throw std::runtime_error("M1 ownership conflict");}
    raw=cpu.mem.read(static_cast<uint16_t>(a));
   }else if(b.iorq==0){
    if(b.mreq!=1){cpu.faulted=true;throw std::runtime_error("I/O ownership conflict");}
    if(b.wr==0&&b.rd==1&&b.m1==1&&bit(a0)&&bit(a1))raw=b.drive;
    else if(b.m1==0&&b.rd==1&&b.wr==1)raw=Z;
    else if(b.rd==0||b.wr==0||b.m1==0){cpu.faulted=true;throw std::runtime_error("unimplemented I/O input");}
   }else raw=cpu.ordinary_data();
  }
  // Reference fixture pull-up: no memory or CPU drive means high pad,
  // but never use a floating/default byte to satisfy a required CPU read.
  character.advance(cpu.time,b,raw==Z?255:raw);
  const int data=high_m1?character.cpu_byte:raw;
  return cpu.step_with<true>({reset,unsigned(n),a<0?1u:unsigned((a>>6)&1),unsigned(w)},[&]{return data;});
 }
};
}
