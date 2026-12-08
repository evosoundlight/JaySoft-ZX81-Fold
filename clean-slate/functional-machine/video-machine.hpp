#pragma once
#include "glyph-machine.hpp"
#include "../compiled/packed-serializer.hpp" // frozen U15.15 primitive, unchanged
namespace f03 {
struct Pixel {
 bool valid=false;
 int video=X,sync=X,line=X,frame=X;
};
struct Serializer {
 zx81::Packed8 stages{}; // settled prior output = internal, unknown initially
 int inverse=X;
 Pixel pixel{};
 // F01 settled schedule: shift falls at phase3 on even grids; rises at
 // phase3 on odd grids. S/L only falls on mod4=0, at phase4 if old MREQ
 // high, otherwise phase5 if current MREQ high. It rises no later than9.
 // No clear/shift overlap: resets arrive one phase after the S/L pulse.
 // At the next grid all output/reset delays have settled. No slot loop.
 static zx81::Packed8 packed(int byte){
  return byte>=0?zx81::Packed8{uint8_t(byte),0}:zx81::Packed8::broadcast(byte);
 }
 static int video(int q,int i){return bit(q)&&bit(i)?int(q==i):X;}
 int level()const{return video(stages[7],inverse);}
 void clear(int byte,int qualification){
  const auto resets=zx81::nor8(zx81::invert8(packed(byte)),zx81::Packed8::broadcast(0),
                               zx81::Packed8::broadcast(inv(qualification)));
  // Reuse U15.15 packed hold/reset semantics. No falling shift here.
  const auto hi=zx81::Packed8::broadcast(1),lo=zx81::Packed8::broadcast(0);
  stages=zx81::ff8(stages,stages,hi,hi,resets,lo);
 }
 void advance(Tick t,const Bus& b,const RomPath& path,const Character& c,const Sync& s,int previous_mreq){
  pixel.valid=false;
  if(t&1){
   // Post-transition rising shift sample; nothing loads on this grid.
   pixel={true,level(),inv(nor(s.line,s.frame.q)),s.line,s.frame.q};
   return;
  }
  // Falling shift, old vector shifted with serial one entering Q1.
  stages={uint8_t((unsigned(stages.lo)<<1)|1u),uint8_t(unsigned(stages.hi)<<1)};
  if((t&3)!=0||(!previous_mreq&&!b.mreq))return;
  // S/L fall captures inverse; character state cannot change on mod4=0.
  inverse=nor(inv(c.qualified),inv(c.inverse));
  if(c.qualified==0)return; // all resets inhibited
  // Clear mask from actual pad byte two phases before reset arrival:
  // old MREQ contributes phase4 S/L => phase3 source;
  // current MREQ contributes phase5..8 => phases4..7 source (held).
  // With current MREQ high clamp is already released by phase3.
  if(previous_mreq){
   int byte=path.raw[3];
   if(!b.mreq&&b.m1==0&&b.address>=0&&(b.address&0x8000)&&b.halt==1){
    Character prefix=c; // only the exceptional falling-MREQ aperture
    prefix.one(false,true,path.raw[0],false);
    prefix.one(false,true,path.raw[1],false);
    prefix.one(false,true,path.raw[2],false);
    prefix.one(false,true,path.raw[3],false);
    byte=prefix.cpu_byte;
   }
   clear(byte,c.qualified);
  }
  if(b.mreq)clear(path.raw[4],c.qualified);
 }
};
struct VideoMachine: GlyphMachine{
 Serializer serializer;
 explicit VideoMachine(Rom r):GlyphMachine(std::move(r)){}
 const View& step(unsigned reset=1){
  return step_observed(reset,[&](Tick t,const Bus& b,const RomPath& p,const Character& c,const Sync& s,int old){
   serializer.advance(t,b,p,c,s,old);
  });
 }
};
}
