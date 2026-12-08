#pragma once
#include "sync.hpp"
namespace f03 {
// F03.2B: settled clock phase and held un-clamped memory source contract.
// The bounded reference has a one-phase clamp response and a three-phase
// capture aperture. These are model coordinates, not physical delay claims.
// No propagation-slot loop; two-step recurrence is closed over held inputs.
struct Character {
 int prior_d6=1,clamp_next=0,clamp=0;
 bool prior_capture=false;
 int code=0,inverse=0,qualified=0; // six character bits, D7, Q17
 int cpu_byte=255;
 int capture_phase=-1; // last grid only; useful for next video boundary
 static int data6(int raw){return raw<0?X:(raw>>6)&1;}
 static int resolved(int raw,int c){return raw<0||!bit(c)?X:c?0:raw;}
 void one(bool c,bool eligible,int raw,bool capture){
  const int v=eligible?inv(prior_d6):0;
  clamp=clamp_next;
  cpu_byte=resolved(raw,clamp);
  if(capture){
   code=cpu_byte<0?X:cpu_byte&63;
   inverse=cpu_byte<0?X:(cpu_byte>>7)&1;
   qualified=v;
  }
  prior_d6=data6(cpu_byte);
  clamp_next=c?0:v;
 }
 // For a constant capture/qualification window, pair evolution reaches
 // a fixed two-phase cycle after at most two applications. Preserve both
 // parities (a D6-high source after an asserted clamp need not settle).
 void held(int n,bool c,bool eligible,int raw){
  if(n<=0)return;
  one(c,eligible,raw,false);
  if(n==1)return;
  one(c,eligible,raw,false);
  // The third phase may be needed to project the last clamp / CPU byte
  // even when the feedback pair itself is already periodic.
  if(n>=3){
   one(c,eligible,raw,false);
   if((n&1)==0)one(c,eligible,raw,false);
  }
 }
 void advance(Tick t,const Bus& b,int raw){
  const bool m1=b.m1==0;
  const bool eligible=m1&&b.mreq==0&&b.address>=0&&(b.address&0x8000)&&b.halt==1;
  // From F01 settled schedule: with /M1 low, C rises at t%4==2
  // phase 5 and falls at t%4==3 phase 3. If M1 asserts during
  // the latter grid the rise is phase 0. Capture is rise + 3.
  const unsigned phase=unsigned(t&3);
  capture_phase=-1;
  if(!m1){
   // Clamp can survive one phase at entry; final state is direct.
   clamp=clamp_next=0;cpu_byte=raw;prior_d6=data6(raw);
   prior_capture=false;return;
  }
  if(!eligible){
   // No NOP contribution. At either capture aperture the earlier
   // one-phase clamp is released, so capture sees the held source.
   if((phase==2&&!prior_capture)||(phase==3&&!prior_capture)){
    capture_phase=phase==2?8:3;
    code=raw<0?X:raw&63;inverse=raw<0?X:(raw>>7)&1;qualified=0;
   }
   clamp=clamp_next=0;cpu_byte=raw;prior_d6=data6(raw);
   prior_capture=phase==2;return;
  }
  if(phase==2){
   held(5,false,eligible,raw);
   if(!prior_capture){
    held(3,true,eligible,raw);capture_phase=8;one(true,eligible,raw,true);
    held(3,true,eligible,raw);
   }else held(7,true,eligible,raw);
  }else if(phase==3){
   held(3,true,eligible,raw);
   if(!prior_capture){capture_phase=3;one(false,eligible,raw,true);held(8,false,eligible,raw);}
   else held(9,false,eligible,raw);
  }else held(12,false,eligible,raw);
  prior_capture=phase==2;
 }
};
}
