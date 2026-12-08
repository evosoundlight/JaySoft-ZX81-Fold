#pragma once
// F03.7A: native HMI ownership boundary. The qualified machine is unchanged.
// All calls belong to one serialized host worker. No host wall clock here.
#include "../functional-machine/ear-transport.hpp"
#include "composite.hpp"
#ifdef F037_SAVE_H2
#include "save-recorder.hpp"
#endif
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>
#include <array>
#include <chrono>
#include <cstdint>
#include <time.h>
#if defined(__linux__)
#include <sched.h>
#endif

namespace f037 {
using f03::Tick;
class Session final {
public:
 static constexpr Tick max_batch_grids = f03::grid_hz / 50; // one nominal 20 ms
 explicit Session(f03::Rom rom):rom_(std::move(rom)){cold_reset();}
 Session(const Session&)=delete;
 Session& operator=(const Session&)=delete;
 // This is a cold power-cycle, NOT a qualification of physical RESET retention.
 // Destroy the old machine first; there is never a second live CPU.
 void cold_reset(){
#ifdef F037_SAVE_H2
  save_=SaveRecorder{};mic_.clear();mic_index_=0;mic_enabled_=false;
#endif
#ifdef F037_DIRECT_J1
  direct_enabled_=false;direct_bytes_=0;direct_tick_=0;direct_verified_=false;
#endif
  tape_.reset(); tape_state_=0; tape_writes_=0; tape_data_.clear(); tape_start_=tape_finish_=0; machine_.reset(); raw_size_=0; paused_=false; composite_.reset();
  machine_=std::make_unique<f03::TapeMachine>(rom_);
 }
 Tick time()const{return machine().cpu.time;}
 bool paused()const{return paused_;}
 void set_paused(bool value){healthy();paused_=value;raw_size_=0;}
 void set_key(unsigned row,unsigned col,bool down){healthy().ports.keyboard.set(row,col,down);}
 void clear_keys(){healthy().ports.keyboard.clear();}
 // Name must already be a valid ZX81 encoded name; P image validated by frozen transport.
 // This only starts EAR at the current machine time. It does not type LOAD,
 // inject bytes or claim the ROM has completed LOAD.
 void start_tape(const std::vector<uint8_t>& data,const std::vector<uint8_t>& name,bool workshop_short=false){
  healthy();
#ifdef F037_SAVE_H2
  if(save_.busy())throw std::logic_error("SAVE active");
#endif
  if(tape_state_==1)
   throw std::logic_error("tape already active");
  // NORMAL keeps the qualified 5-second leader. TURBO starts the same
  // real ROM decoder after a 2.5-second quiet leader; no skipped ROM state.
#ifdef F037_DIRECT_J1
  if(workshop_short&&(!direct_enabled_||!load_ready()))throw std::logic_error("Workshop LOAD readiness");
  tape_.emplace(data,name,time(),workshop_short?65000*f03::grids_per_t:(direct_enabled_?5*f03::grid_hz/2:5*f03::grid_hz));
#else
  tape_.emplace(data,name,time());
#endif
#ifdef F037_DIRECT_J1
  direct_bytes_=0;direct_tick_=0;direct_verified_=false;
#endif
  profile_loop_ns_=profile_composite_ns_=profile_grids_=0;
  tape_data_=data; tape_writes_=0; tape_start_=time(); tape_finish_=0; tape_state_=1;
 }
 void stop_tape(){healthy();if(tape_state_==1){tape_state_=3;tape_finish_=time();}tape_.reset();}
 // Observational ROM LOAD witnesses, not hooks or fabricated CPU state.
 bool load_ready()const{auto pc=machine().cpu.view[28];return pc>=0x0340&&pc<0x03a8;}
 // Read-only ROM command editor witness: SLOW-DISP key wait, not INPUT,
 // empty edit line, normal keyword mode and no error. No PC/RAM mutation.
 bool command_ready()const{
  const auto& m=machine();const auto pc=m.cpu.view[28];
  if(pc<0x04cf||pc>0x04d2)return false;
  auto read=[&](unsigned a){return m.cpu.mem.read(uint16_t(a));};
  const int l=read(0x4014),h=read(0x4015),flags=read(0x4001),flagx=read(0x402d);
  if(l<0||h<0||flags<0||flagx<0||read(0x4000)!=255||read(0x4006)!=0||
     (flags&4)||(flagx&32))return false;
  unsigned e=unsigned(l+256*h);
  return e>=0x407d&&e<0x7fff&&read(e)==0x7f&&read(e+1)==0x76;
 }
 int tape_state()const{return tape_state_;} // idle, playing, complete, stopped, failed
 Tick tape_start()const{return tape_start_;}
 Tick tape_finish()const{return tape_finish_;}
 size_t tape_writes()const{return tape_writes_;}
 std::array<uint64_t,3> tape_profile()const{return {profile_loop_ns_,profile_composite_ns_,profile_grids_};}
#ifdef F037_DIRECT_J1
 void enable_direct(bool value){if(tape_active())throw std::logic_error("active tape");direct_enabled_=value;}
 size_t direct_bytes()const{return direct_bytes_;}
 Tick direct_tick()const{return direct_tick_;}
 bool direct_verified()const{return direct_verified_;}
#endif
 bool tape_active()const{return tape_state_==1;}
#ifdef F037_SAVE_H2
 const SaveRecorder& recording()const{return save_;}
 bool begin_recording(bool monitor=true){healthy();if(!save_.start())return false;mic_enabled_=monitor;mic_index_=0;mic_.clear();return true;}
 std::span<const uint8_t> mic_audio()const{return mic_;}
 bool cancel_recording(){healthy();mic_.clear();mic_enabled_=false;return save_.cancel(time());}
#endif
 Tick tape_end()const{return tape_?tape_->end:0;}
 // Read-only monitor of the same transport intervals, never the mutable CPU
 // sampling cursor. 24kHz unsigned logic samples indexed from tape_start_.
 // A batch is at most 20ms; only NORMAL (not direct/Turbo) is monitored.
 std::vector<uint8_t> ear_audio(Tick begin)const{
  if(!tape_||paused_||begin<tape_start_||begin>time()||time()-begin>max_batch_grids)return {};
#ifdef F037_DIRECT_J1
  if(direct_enabled_)return {};
#endif
  const Tick end=tape_state_==1?time():std::min(time(),tape_finish_);
  if(end<=begin)return {};
  constexpr Tick rate=24000;
  // Divide before multiplying to preserve the full 64-bit grid range.
  auto sample_index=[](Tick t){return (t/f03::grid_hz)*rate+((t%f03::grid_hz)*rate+f03::grid_hz-1)/f03::grid_hz;};
  auto sample_grid=[](Tick n){return (n/rate)*f03::grid_hz+(n%rate)*f03::grid_hz/rate;};
  const Tick first=sample_index(begin-tape_start_),last=sample_index(end-tape_start_);
  std::vector<uint8_t> pcm;pcm.reserve(size_t(last-first));
  const auto& t=*tape_;
  // This cursor is local to the monitor and cannot affect EarTransport::cursor.
  size_t i=0;
  if(begin>=t.starts.front())i=size_t(std::upper_bound(t.starts.begin(),t.starts.end(),begin)-t.starts.begin()-1);
  for(Tick n=first;n<last;++n){
   const Tick g=tape_start_+sample_grid(n);
   while(i+1<t.starts.size()&&t.starts[i+1]<=g)++i;
   bool high=false;
   if(!t.stopped&&g>=t.starts[i]&&g<t.end){
    const Tick d=g-t.starts[i];
    high=d<t.lengths[i]&&d%f03::EarTransport::wave<f03::EarTransport::high;
   }
   pcm.push_back(high?255:0);
  }
  return pcm;
 }
 // No per-grid host callbacks. Raw sample batch is a temporary internal seam
 // for the next native streaming composite assembler, NOT a second renderer.
 // Batch survives only until the next advance/reset/pause.
 std::span<const uint8_t> raw_samples()const{return {raw_.data(),raw_size_};}
 const std::optional<Picture>& latest_picture()const{return composite_.latest();}
#ifdef F037_WORKSHOP_W1
 // Host witness only. Observe resolved RAM at a serialized Session boundary;
 // never write, advance, or expose the mutable machine to the caller.
 std::vector<uint8_t> workshop_read(unsigned start,unsigned end)const{
  if(start<0x4000||end<start||end>0x8000)throw std::invalid_argument("workshop RAM range");
  std::vector<uint8_t> bytes;bytes.reserve(end-start);
  for(unsigned a=start;a<end;++a){
   const int v=machine().cpu.mem.read(uint16_t(a));
   if(v<0||v>255)throw std::logic_error("unresolved workshop RAM");
   bytes.push_back(uint8_t(v));
  }
  return bytes;
 }
 // Return only the numbered BASIC region, with bounds and record structure
 // checked at a single owner-thread boundary. Never expose mutable memory.
 std::vector<uint8_t> workshop_listing()const{
  const auto d=workshop_read(0x400c,0x400e);
  const unsigned end=d[0]+256u*d[1];
  if(end<0x407d||end>0x8000)throw std::logic_error("BASIC D_FILE unavailable");
  auto data=workshop_read(0x407d,end);
  int prior=-1;
  for(size_t p=0;p<data.size();){
   if(data.size()-p<4)throw std::logic_error("BASIC line header");
   const int line=256*data[p]+data[p+1];const size_t len=data[p+2]+256u*data[p+3];
   if(line<=prior||line>9999||!len||len>data.size()-p-4||data[p+3+len]!=0x76)throw std::logic_error("BASIC line structure");
   prior=line;p+=4+len;
  }
  return data;
 }
#endif
 // BC02.3 diagnostic-only observation; never feeds a machine decision.
 // CPU ns: machine step/packing loop, composite ingest; core endpoints; grids.
 const std::array<int64_t,5>& last_advance_profile()const{return last_advance_profile_;}
 Tick advance(Tick grids){
  auto& m=healthy();
  if(grids>max_batch_grids)throw std::invalid_argument("advance exceeds batch bound");
  raw_size_=0;
  last_advance_profile_={-1,-1,-1,-1,0};
  if(paused_)return 0;
#ifdef F037_SAVE_H2
  mic_.clear();
  if(save_.state==SaveRecorder::Armed)return 0;
  // Physical SPACE/BREAK: row A15, D0. Reassert after lifecycle key release.
  if(save_.state==SaveRecorder::Discarding)m.ports.keyboard.set(7,0,true);
#endif
  Tick advanced=0;
  const bool profiling=tape_state_==1;
  using Clock=std::chrono::steady_clock;
  const auto begin=profiling?Clock::now():Clock::time_point{};
  const int core_begin=profiling?-1:host_core();
  const int64_t cpu_begin=profiling?-1:thread_cpu_ns();
  try{
   for(Tick n=0;n<grids;++n){
    const auto b=m.cpu.bus;
#ifdef F037_SAVE_H2
    if(!tape_active()&&save_.try_arm(m)){m.ports.keyboard.clear();break;}
    const int old_frame=m.sync.frame.q;
#endif
#ifdef F037_DIRECT_J1
    if(direct_enabled_&&tape_state_==1&&direct_bytes_==0&&tape_writes_==0&&
       b.m1==0&&b.mreq==0&&b.rd==0&&b.address==0x037f&&m.cpu.mem.rom[0x037f]==0x71){
     // The first actual ROM write is not yet sampled. Validate all bounds
     // and first decoded byte before touching registers or RAM.
     const int lo=m.cpu.mem.read(0x4004),hi=m.cpu.mem.read(0x4005);
     const unsigned end=0x4009+unsigned(tape_data_.size());
     if(lo>=0&&hi>=0&&end<=0x8000&&end<=unsigned(lo+256*hi)&&
        m.cpu.direct_load(tape_data_.front(),end-1,tape_data_.back())){
      for(size_t i=0;i+1<tape_data_.size();++i)
       if(!m.cpu.mem.commit(uint16_t(0x4009+i),tape_data_[i]))throw std::logic_error("direct RAM ownership");
      direct_bytes_=tape_data_.size()-1;direct_tick_=time();
     }
    }
    const auto& v=m.step(tape_&&tape_state_==1&&!direct_bytes_?&*tape_:nullptr);
#else
    const auto& v=m.step(tape_&&tape_state_==1?&*tape_:nullptr);
#endif
    ++advanced;
#ifdef F037_SAVE_H2
    if(mic_enabled_&&save_.state==SaveRecorder::Recording){
     const Tick offset=m.cpu.time-1-save_.arm;
     if(offset==(mic_index_*f03::grid_hz)/24000){
      mic_.push_back(m.sync.frame.q==1?255:0);++mic_index_;
     }
    }
    const bool breaking=save_.state==SaveRecorder::Discarding;
    save_.observe(m,b,v,old_frame);
    if(breaking&&save_.state!=SaveRecorder::Discarding)m.ports.keyboard.set(7,0,false);
#endif
    if(tape_state_==1){
     if(v[14]&&b.mreq==0&&v[28]==0x0380){
      size_t index=tape_writes_;
#ifdef F037_DIRECT_J1
      index+=direct_bytes_;
#endif
      if(index>=tape_data_.size()||v[16]!=int64_t(0x4009+index)||v[17]!=tape_data_[index])tape_state_=4;
      else ++tape_writes_;
     }
     if(v[11]&&b.m1==0&&b.mreq==0&&b.address==0x0207){
#ifdef F037_DIRECT_J1
      bool exact=tape_writes_+direct_bytes_==tape_data_.size();
      for(size_t i=0;exact&&i<tape_data_.size();++i)
       exact=m.cpu.mem.read(uint16_t(0x4009+i))==tape_data_[i];
      direct_verified_=exact;
      tape_state_=exact?2:4;
#else
      tape_state_=tape_writes_==tape_data_.size()?2:4;
#endif
     }
     if(tape_state_==1&&time()>=tape_->end+2*f03::grid_hz)tape_state_=4;
     if(tape_state_!=1)tape_finish_=time();
    }
    const auto& p=m.serializer.pixel;
    if(p.valid){
     if(raw_size_==raw_.size())throw std::logic_error("raw sample capacity");
     raw_[raw_size_++]=uint8_t(code(p.video)|(code(p.sync)<<2)|(code(p.line)<<4)|(code(p.frame)<<6));
    }
   }
   const auto split=profiling?Clock::now():Clock::time_point{};
   const int64_t cpu_split=profiling?-1:thread_cpu_ns();
   composite_.ingest(raw_samples());
   if(!profiling){
    const int64_t cpu_end=thread_cpu_ns();
    last_advance_profile_={elapsed_cpu(cpu_begin,cpu_split),elapsed_cpu(cpu_split,cpu_end),
                           core_begin,host_core(),static_cast<int64_t>(advanced)};
   }
   if(profiling){
    const auto end=Clock::now();
    profile_loop_ns_+=std::chrono::duration_cast<std::chrono::nanoseconds>(split-begin).count();
    profile_composite_ns_+=std::chrono::duration_cast<std::chrono::nanoseconds>(end-split).count();
    profile_grids_+=advanced;
   }
  }catch(...){raw_size_=0; composite_.reset(); m.cpu.faulted=true; throw;}
  return advanced;
 }
private:
#ifdef F037_SAVE_H2
 SaveRecorder save_;
 std::vector<uint8_t> mic_;
 Tick mic_index_=0;
 bool mic_enabled_=false;
#endif
#ifdef F037_DIRECT_J1
 bool direct_enabled_=false,direct_verified_=false;
 size_t direct_bytes_=0;
 Tick direct_tick_=0;
#endif
 const f03::Rom rom_;
 std::unique_ptr<f03::TapeMachine> machine_;
 std::optional<f03::EarTransport> tape_;
 std::vector<uint8_t> tape_data_;
 size_t tape_writes_=0;
 Tick tape_start_=0,tape_finish_=0;
 int tape_state_=0;
 uint64_t profile_loop_ns_=0,profile_composite_ns_=0,profile_grids_=0;
 std::array<int64_t,5> last_advance_profile_{-1,-1,-1,-1,0};
 static int64_t thread_cpu_ns(){
  struct timespec t{};
  if(::clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t)!=0)return -1;
  return int64_t(t.tv_sec)*1000000000LL+int64_t(t.tv_nsec);
 }
 static int64_t elapsed_cpu(int64_t a,int64_t b){return a>=0&&b>=a?b-a:-1;}
 static int host_core(){
#if defined(__linux__)
  return ::sched_getcpu();
#else
  return -1;
#endif
 }
 Composite composite_;
 bool paused_=false;
 std::array<uint8_t,max_batch_grids/2> raw_{};
 size_t raw_size_=0;
 const f03::TapeMachine& machine()const{
  if(!machine_)throw std::logic_error("machine unavailable");
  return *machine_;
 }
 f03::TapeMachine& healthy(){
  if(!machine_||machine_->cpu.faulted)throw std::logic_error("machine unavailable or faulted");
  return *machine_;
 }
 static unsigned code(int v){
  if(v==0||v==1)return unsigned(v);
  if(v==f03::X)return 2;
  if(v==f03::Z)return 3; // preserve, never coerce to black/white
  throw std::logic_error("invalid signal");
 }
};
}
