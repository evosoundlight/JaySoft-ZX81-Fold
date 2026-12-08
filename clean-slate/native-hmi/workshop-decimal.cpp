// W4E.2 host-only stock-ROM decimal routine qualification.
// Pinned upstream Z80 instruction execution with a private bounded RAM
// workspace. No live Session, display, keyboard or cassette simulation.
#define z80_init workshop_z80_init
#define z80_reset workshop_z80_reset
#define z80_tick workshop_z80_tick
#define z80_prefetch workshop_z80_prefetch
#define z80_opdone workshop_z80_opdone
#define CHIPS_IMPL
#include "z80.h"
#include <vector>
#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <regex>
#include <stdexcept>
#include <string>
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::vector<uint8_t> workshop_decimal(const std::vector<uint8_t>& rom,const std::string& text){
 check(text.size()<=24&&std::regex_match(text,std::regex(R"((\d+(\.\d*)?|\.\d+)(E[+-]?\d+)?)")),"literal bounds");
 std::array<uint8_t,65536> mem{};
 check(rom.size()==8192,"ROM");std::copy(rom.begin(),rom.end(),mem.begin());
 check(mem[0x14d9]==0xcd&&mem[0x14da]==0x48&&mem[0x14db]==0x15,"DEC-TO-FP entry");
 // SKIP-CONS explicitly loads DE=0000 and invokes STK-CONST.
 // Its dummy writes go to physical read-only ROM, never writable RAM.
 check(mem[0x1a31]==0x11&&mem[0x1a32]==0&&mem[0x1a33]==0&&mem[0x1a34]==0xcd&&mem[0x1a35]==0xfe&&mem[0x1a36]==0x19&&mem[0x1a16]==0x12&&mem[0x1a1e]==0xed&&mem[0x1a1f]==0xb0&&mem[0x1a29]==0x12,"ROM SKIP-CONS / STK-CONST writes");
 constexpr uint16_t source=0x5000,entry=0x5100,result=0x6000;
 auto put=[&](uint16_t a,uint16_t v){mem[a]=uint8_t(v);mem[a+1]=uint8_t(v>>8);};
 auto get=[&](uint16_t a){return unsigned(mem[a])+256u*mem[a+1];};
 // Calculator stack and memory fields as documented by original ROM.
 mem[0x4000]=255;put(0x4002,0x7ff0);put(0x4004,0x8000);
 put(0x4016,source);put(0x401a,result);put(0x401c,result);put(0x401f,0x405d);
 for(size_t i=0;i<text.size();++i){
  const char ch=text[i];
  mem[source+i]=ch=='.'?0x1b:ch=='E'?0x2a:ch=='+'?0x15:ch=='-'?0x16:uint8_t(0x1c+ch-'0');
 }
 mem[source+text.size()]=0x76;
 // LD A,(source); CALL DEC-TO-FP; sentinel fetch. Stock ROM is read-only.
 mem[entry]=0x3a;put(entry+1,source);mem[entry+3]=0xcd;put(entry+4,0x14d9);mem[entry+6]=0x76;
 z80_t cpu{};uint64_t pins=z80_init(&cpu);cpu.sp=0x7ff0;cpu.iy=0x4000;
 pins=z80_prefetch(&cpu,entry);
 uint16_t fetch=entry;unsigned discarded=0;
 for(unsigned ticks=0;ticks<2000000;++ticks){
  pins=z80_tick(&cpu,pins);
  const auto a=Z80_GET_ADDR(pins);
  if((pins&(Z80_M1|Z80_MREQ|Z80_RD))==(Z80_M1|Z80_MREQ|Z80_RD)){
   fetch=a;
   if(a==entry+6){
    check(cpu.sp==0x7ff0&&mem[0x4000]==255&&get(0x4016)==source+text.size()&&get(0x401c)==result+5,"ROM return contract");
    return std::vector<uint8_t>(mem.begin()+result,mem.begin()+result+5);
   }
   check(a<8192||a>=entry&&a<entry+6,"unexpected opcode fetch");
   check(a!=8&&a!=0x58,"ROM error path");
  }
  if(pins&Z80_MREQ){
   if(pins&Z80_RD){Z80_SET_DATA(pins,mem[a]);}
   else if(pins&Z80_WR){
    if(a<5&&(fetch==0x1a16||fetch==0x1a1e||fetch==0x1a1f||fetch==0x1a29)){
     // Exact documented dummy-ROM destination and write instructions.
     // Deliberately ignore the bus write, just like physical ROM.
     ++discarded;
    }else{
     if(!(a>=0x4000&&a<0x8000&&!(a>=source&&a<=source+text.size())&&!(a>=entry&&a<=entry+6))){
      std::cerr<<"F037W4E3 UNEXPECTED_WRITE address="<<std::hex<<unsigned(a)<<" opcode_fetch="<<fetch<<" data="<<unsigned(Z80_GET_DATA(pins))<<" SP="<<cpu.sp<<" STKEND="<<get(0x401c)<<std::dec<<" ticks="<<ticks<<std::endl;
      throw std::runtime_error("workspace write bounds");
     }
     mem[a]=Z80_GET_DATA(pins);
    }
   }
  }else if(pins&Z80_IORQ)throw std::runtime_error("unexpected peripheral IO");
 }
 throw std::runtime_error("decimal routine tick bound");
}
