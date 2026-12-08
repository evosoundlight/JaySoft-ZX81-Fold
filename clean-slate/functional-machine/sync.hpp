#pragma once
// F03.2A: functional sync/control, not a gate simulator.
// Derived from C29.2B/D and the frozen qualified F02B sync boundary.
// Resolved A0/A1 are supplied by the address owner, not assumed here.
#include "machine.hpp"
namespace f03 {
constexpr bool bit(int a){return a==0||a==1;}
constexpr int inv(int a){return bit(a)?1-a:X;}
template<class... T> constexpr int nor(T... a){return ((a==1)||...)?0:((a==0)&&...)?1:X;}
struct Pair {int q=X,b=X; bool operator==(const Pair&)const=default;};
// Functional SR state transition. Enumerate ambiguous command outcomes
// only on a changed command, never simulate cross-coupled gate propagation.
constexpr Pair latch(Pair old,int clear,int set){
 Pair result{-3,-3};
 auto merge=[&](Pair p){result.q=result.q==-3?p.q:result.q==p.q?result.q:X;
                       result.b=result.b==-3?p.b:result.b==p.b?result.b:X;};
 for(int c=0;c<2;c++)if(!bit(clear)||clear==c)
  for(int s=0;s<2;s++)if(!bit(set)||set==s){
   if(c||s)merge({1-c,1-s});
   else if((old.q==0&&old.b==1)||(old.q==1&&old.b==0))merge(old);
   else {merge({0,1});merge({1,0});}
  }
 return result;
}
struct Command{
 int ack=0,w=0,y=0,en=0,dis=0,halt=1;
 bool operator==(const Command&)const=default;
};
inline Command command(const Bus& b,int a0,int a1){
 if(b.iorq==1)return {0,0,0,0,0,b.halt};
 return {nor(b.m1,b.iorq),nor(b.wr,b.iorq),nor(b.rd,b.iorq,a0),
         nor(b.wr,b.iorq,a0),nor(b.wr,b.iorq,a1),b.halt};
}
struct Sync {
 int h=0,row=X,row_clock=X,line=0,nmi=1,wait=1;
 Pair enable{},frame{};
 Command previous{};
 bool seen=false;
 bool pending()const{return frame.q==0&&row_clock==X&&row!=X;}
 // A transition changes observable state. Ordinary held controls are
 // idempotent after settling (F02B); no 12-slot execution is required.
 void transition(bool edge,Command c){
  if(!seen||c!=previous){
   enable=latch(enable,c.dis,c.en);
   frame=latch(frame,inv(nor(c.w,enable.q)),c.y);
  }
  if(c.ack==1)h=0;
  else if(edge&&h!=X){h=(h+1)&255;if(h==207)h=0;}
  line=h==X?X:int(h>=16&&h<32);
  const int old=row_clock;row_clock=nor(line,frame.q);
  if(frame.q==1)row=0;
  else if(frame.q==X)row=X;
  else if(row!=X){
   if(old==1&&row_clock==0)row=(row+1)&7;
   else if(old!=0&&row_clock!=1&&(!bit(old)||!bit(row_clock)))row=X;
  }
  nmi=inv(nor(inv(line),enable.b));
  wait=nmi==1||c.halt==0?1:nmi==0&&c.halt==1?0:X;
  previous=c;seen=true;
 }
 // Held resolved address pads for this grid. Previous command is consumed
 // at the divided edge, BEFORE the current command (C29.2D / F02B).
 // Future fetch engine must deliver any intra-grid pad changes explicitly;
 // this API only qualifies grids with constant reduced current controls.
 void advance(Tick t,Command c){
  if(seen&&(t&3)==0)transition(true,previous);
  if(!seen||c!=previous||pending())transition(false,c);
  if(pending())transition(false,c);
 }
};
}
