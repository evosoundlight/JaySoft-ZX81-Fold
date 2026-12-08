#pragma once
#include "peripherals.hpp"
#include <algorithm>
#include <vector>
namespace f03 {
// CH24 cassette timing, represented in the native 13 MHz grid.
// Host playback speed never changes a single interval in this transport.
struct EarTransport{
 static constexpr Tick wave=975*grids_per_t,high=488*grids_per_t,gap=4225*grids_per_t;
 std::vector<Tick> starts;
 std::vector<Tick> lengths;
 Tick end=0;
 bool stopped=false;
 size_t cursor=0;
 EarTransport(const std::vector<uint8_t>& data,const std::vector<uint8_t>& name,Tick start,Tick leader=5*grid_hz){
  if(name.empty()||name.size()>128||!(name.back()&128))throw std::invalid_argument("invalid tape name");
  for(size_t i=0;i+1<name.size();i++)if(name[i]&128)throw std::invalid_argument("early tape name terminator");
  if(data.size()<13||data.size()>16384-9||0x4009+data.size()!=size_t(data[11]+256*data[12]))throw std::invalid_argument("invalid P image E_LINE");
  if(leader<65000*grids_per_t)throw std::invalid_argument("short leader");
  auto add=[](Tick a,Tick b){if(a>std::numeric_limits<Tick>::max()-b)throw std::overflow_error("tape time overflow");return a+b;};
  Tick t=add(start,leader);
  starts.reserve(8*(data.size()+name.size()));lengths.reserve(starts.capacity());
  for(auto part:{&name,&data})for(auto byte:*part)for(unsigned mask=128;mask;mask>>=1){
   Tick burst=(byte&mask?9:4)*wave;
   starts.push_back(t);lengths.push_back(burst);t=add(t,burst+gap);
  }
  end=t;
 }
 bool level(Tick t){
  if(stopped||t<starts.front()||t>=end)return false;
  if(t<starts[cursor]||t>=starts[cursor]+lengths[cursor]+gap)
   cursor=size_t(std::upper_bound(starts.begin(),starts.end(),t)-starts.begin()-1);
  Tick d=t-starts[cursor];return d<lengths[cursor]&&d%wave<high;
 }
 void stop(){stopped=true;}
};
struct TapeMachine:PeripheralMachine{
 explicit TapeMachine(Rom r):PeripheralMachine(std::move(r)){}
 const View& step(EarTransport* tape=nullptr){
  const auto& b=cpu.bus;
  // EAR is observable only during selected reads. Sampling at absolute
  // machine time preserves every edge even when no CPU read occurs.
  ports.ear=tape&&b.iorq==0&&b.rd==0&&b.address>=0&&!(b.address&1)&&tape->level(cpu.time);
  return PeripheralMachine::step();
 }
};
}
