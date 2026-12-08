// U15.15: eight parallel lanes of the existing four-state serializer only.
// Encoding per lane: 00=0, 01=1, 10=X, 11=Z. NA is not electrical data.
#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
namespace zx81 {
struct Packed8 {
 uint8_t lo=0,hi=255; // cold serializer state is X, not zero
 bool operator==(const Packed8&)const=default;
 static unsigned code(int v){
  if(v==0||v==1)return unsigned(v);
  if(v==-1)return 2;
  if(v==-2)return 3;
  throw std::runtime_error("non-electrical packed lane");
 }
 static Packed8 broadcast(int v){unsigned c=code(v);return {uint8_t((c&1)?255:0),uint8_t((c&2)?255:0)};}
 int operator[](unsigned i)const{unsigned c=((lo>>i)&1)|(((hi>>i)&1)<<1);return c<2?int(c):1-int(c);}
 void set(unsigned i,int v){unsigned c=code(v),m=1u<<i;lo=uint8_t((lo&~m)|((c&1)<<i));hi=uint8_t((hi&~m)|(((c>>1)&1)<<i));}
 static Packed8 pack(const std::array<int,8>& a){Packed8 r{0,0};for(unsigned i=0;i<8;i++)r.set(i,a[i]);return r;}
 std::array<int,8> unpack()const{std::array<int,8> a;for(unsigned i=0;i<8;i++)a[i]=(*this)[i];return a;}
};
inline Packed8 invert8(Packed8 a){return {uint8_t(~(a.lo|a.hi)),a.hi};}
inline Packed8 nor8(Packed8 a,Packed8 b,Packed8 c){
 const unsigned ones=(a.lo&~a.hi)|(b.lo&~b.hi)|(c.lo&~c.hi);
 const unsigned zeros=~(a.lo|a.hi|b.lo|b.hi|c.lo|c.hi)&255u;
 return {uint8_t(zeros),uint8_t(~(ones|zeros))};
}
inline Packed8 ff8(Packed8 old,Packed8 input,Packed8 p,Packed8 c,Packed8 r,Packed8 pr){
 // Exact possible hold/load/reset outcomes of Tables::init(), including
 // the old-reset contribution on a possible falling clock. Merge unequal
 // symbols to X; an unambiguous old/input Z remains Z.
 const unsigned H=(~(unsigned(r.lo)&~unsigned(r.hi))&~((unsigned(p.lo)&~unsigned(p.hi))&~(unsigned(c.lo)|c.hi)))&255u;
 const unsigned L=(~(unsigned(r.lo)&~unsigned(r.hi))&(unsigned(p.lo)|p.hi)&(unsigned(c.hi)|~unsigned(c.lo)))&255u;
 const unsigned R=((unsigned(r.lo)|r.hi)|(L&(unsigned(pr.lo)|pr.hi)))&255u;
 const unsigned lo=(H&old.lo)|(L&input.lo),hi=(H&old.hi)|(L&input.hi);
 const unsigned allLo=(~H|old.lo)&(~L|input.lo)&~R&255u;
 const unsigned allHi=(~H|old.hi)&(~L|input.hi)&~R&255u;
 const unsigned diff=(lo^allLo)|(hi^allHi);
 return {uint8_t(lo&~diff),uint8_t(hi|diff)};
}
struct PackedDelay8 {
 Packed8 values{0,0};uint8_t filled=0; // scalar Delay<1>: values zero, len zero
 bool operator==(const PackedDelay8&)const=default;
 Packed8 step(Packed8 x){
  const Packed8 result{uint8_t(values.lo&filled),uint8_t((values.hi&filled)|uint8_t(~filled))};
  values=x;filled=255;return result;
 }
};
}
