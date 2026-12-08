#pragma once
// F03 standalone native CPU/memory backbone; external resolved bus policy.
#include <array>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>

extern "C" {
void* zx_create(void);
void zx_close(void*);
#ifdef F037_DIRECT_J1
int zx_direct_load(void*,uint64_t,unsigned,unsigned,unsigned);
#endif
#ifdef F037_SAVE_H2
int zx_save_name_pointer(void*,uint64_t);
#endif
const char* zx_tick(void*,uint64_t,unsigned,unsigned,unsigned,unsigned,int,int64_t*);
}
namespace f03 {
using Tick=uint64_t;
constexpr Tick grid_hz=13000000, grids_per_t=4;
constexpr int X=-1,Z=-2;
using Rom=std::array<uint8_t,8192>;
// This is the ORDINARY CPU address decode, not the ULA's glyph/refresh mux.
// A14 selects RAM, A13 and A15 do not select an additional ROM.
struct Memory {
 const Rom rom;
 std::array<int16_t,16384> ram;
 explicit Memory(Rom image):rom(std::move(image)){ram.fill(X);}
 static constexpr bool ram_selected(uint16_t a){return (a&0x4000)!=0;}
 int read(uint16_t a) const {return ram_selected(a)?ram[a&0x3fff]:rom[a&0x1fff];}
 bool commit(uint16_t a,uint8_t d){
  if(!ram_selected(a))return false;
  ram[a&0x3fff]=d;return true;
 }
};
struct Bus {
 // active low. Previous CPU output is held until the next tick.
 int m1=1,mreq=1,rd=1,wr=1,iorq=1,rfsh=1,halt=1,address=Z,drive=Z;
};
struct Controls {
 // Explicit external inputs. F03.1 supplies fixture levels, not simulated ULA.
 unsigned reset=1,nmi=1,intr=1,wait=1;
};
struct Counts {
 uint64_t grids=0,reads=0,discards=0,vectors=0,ram_writes=0,rom_rejects=0,
          refreshes=0,restarts=0,max_waits=0,io_writes=0;
};
using View=std::array<int64_t,32>;
struct Machine {
 Memory mem;
 Bus bus;
 Counts counts;
 View view{};
 Tick time=0;
 bool faulted=false;
 explicit Machine(Rom rom):mem(std::move(rom)),cpu_(zx_create()){
  if(!cpu_)throw std::runtime_error("CPU allocation failed");
 }
 ~Machine(){zx_close(cpu_);}
 Machine(const Machine&)=delete;
 Machine& operator=(const Machine&)=delete;
 // Future ULA and I/O must provide resolved inputs at this boundary, not
 // modify CPU state or memory after the fact. Unsupported transactions
 // are refused; no floating bus guess, glyph fetch, NOP or fake port byte.
 int ordinary_data() const {
  if(bus.iorq==0&&(bus.rd==0||bus.wr==0||bus.m1==0))
   throw std::runtime_error("I/O or interrupt acknowledge not implemented");
  if(bus.mreq==0&&(bus.rd==0||bus.wr==0)){
   if(bus.address<0||bus.address>65535)return X;
   if(bus.rd==0&&bus.wr==0)throw std::runtime_error("conflicting strobes");
   if(bus.wr==0)return bus.drive;
   if(bus.drive!=Z)throw std::runtime_error("read bus ownership conflict");
   if(bus.m1==0&&(bus.address&0x8000))
    throw std::runtime_error("ULA-dependent high-address M1 not implemented");
   return mem.read(static_cast<uint16_t>(bus.address));
  }
  return bus.drive;
 }
 const View& step(Controls in){return step_with<false>(in,[&]{return ordinary_data();});}
 template<bool AllowIo,class Resolver> const View& step_with(Controls in,Resolver&& resolve){
  if(faulted)throw std::runtime_error("machine fault latched");
  // v[0] and v[19] are signed int64_t in the inherited ABI.
  // Do not narrow time to 32 bits; refuse beyond representable ABI range.
  if(time>static_cast<Tick>(std::numeric_limits<int64_t>::max()))
   throw std::runtime_error("CPU ABI time limit");
  try {
   const int data=in.reset?resolve():Z;
   if(const char* e=zx_tick(cpu_,time,in.reset,in.nmi,in.intr,in.wait,data,view.data()))
    throw std::runtime_error(e);
   if(view[0]!=static_cast<int64_t>(time))throw std::runtime_error("time mismatch");
   if(view[11]||view[12]||view[13]){
    if(bus.address<0||view[15]!=bus.address)throw std::runtime_error("sample address mismatch");
   }
   if(view[14]){
    if(bus.wr!=0||bus.address<0||view[16]!=bus.address||view[17]!=data||data<0||data>255)
     throw std::runtime_error("write ownership mismatch");
    if(bus.mreq==0&&bus.iorq==1){
     if(mem.commit(static_cast<uint16_t>(bus.address),static_cast<uint8_t>(data)))++counts.ram_writes;
     else ++counts.rom_rejects;
    }else if constexpr(AllowIo){
     if(bus.mreq!=1||bus.iorq!=0)throw std::runtime_error("I/O write ownership mismatch");
     ++counts.io_writes;
    }else throw std::runtime_error("write ownership mismatch");
   }
   counts.reads+=view[11]!=0;counts.discards+=view[12]!=0;
   counts.vectors+=view[13]!=0;counts.refreshes+=view[22]!=0;counts.restarts+=view[26]!=0;
   if(view[27]<0)throw std::runtime_error("negative wait count");
   if(static_cast<uint64_t>(view[27])>counts.max_waits)counts.max_waits=static_cast<uint64_t>(view[27]);
   // New pins and drive are not used until the following grid.
   bus={int(view[1]),int(view[2]),int(view[3]),int(view[4]),int(view[5]),int(view[6]),
        int(view[7]),int(view[8]),int(view[9])};
   ++time;++counts.grids;return view;
  }catch(...){faulted=true;throw;}
 }
#ifdef F037_DIRECT_J1
 bool direct_load(unsigned first,unsigned last,unsigned value){
  return zx_direct_load(cpu_,time,first,last,value)!=0;
 }
#endif
#ifdef F037_SAVE_H2
 int save_name_pointer()const{return zx_save_name_pointer(cpu_,time);}
#endif
private:
 void* cpu_;
};
}
