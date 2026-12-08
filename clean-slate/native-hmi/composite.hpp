#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <span>
#include <optional>
#include <algorithm>
namespace f037 {
// Streaming decoder of native video/sync/LINE samples. FRAME is ignored.
// Limits are provisional acquisition bounds, not a ZX81 timing correction.
struct Picture {
 uint64_t first=0,end=0,sequence=0;
 size_t width=0,height=0;
 std::vector<uint8_t> raw;
};
class Composite {
public:
 void reset(){*this=Composite{};}
 void ingest(std::span<const uint8_t> bytes){for(auto v:bytes)sample(v);}
 const std::optional<Picture>& latest()const{return latest_;}
 uint64_t pictures()const{return sequence_;}
 uint64_t rejected()const{return rejected_;}
private:
 static constexpr size_t minLong=256,maxLong=8192,minWidth=256,maxWidth=1024,minHeight=192,maxHeight=512,maxSamples=maxWidth*maxHeight;
 uint64_t n_=0,sequence_=0,rejected_=0,first_=0,lastLine_=0;
 unsigned prevSync_=2,prevLine_=2;
 size_t high_=0;
 bool knownRise_=false,pending_=false,active_=false;
 std::vector<uint8_t> pixels_;
 std::vector<size_t> lines_;
 std::optional<Picture> latest_;
 void loss(){if(active_)++rejected_;active_=pending_=false;pixels_.clear();lines_.clear();latest_.reset();}
 void finish(uint64_t end){
  if(!active_)return;
  size_t height=lines_.size(),width=0;
  bool valid=height>=minHeight&&height<=maxHeight;
  for(size_t i=0;i<height;i++){
   auto len=(i+1<height?lines_[i+1]:pixels_.size())-lines_[i];
   valid&=len>=minWidth&&len<=maxWidth;width=std::max(width,len);
  }
  if(!valid){++rejected_;latest_.reset();return;}
  Picture p; p.first=first_;p.end=end;p.sequence=++sequence_;p.width=width;p.height=height;p.raw.assign(width*height,127);
  for(size_t i=0;i<height;i++){
   auto len=(i+1<height?lines_[i+1]:pixels_.size())-lines_[i];
   std::copy_n(pixels_.begin()+lines_[i],len,p.raw.begin()+i*width);
  }
  latest_=std::move(p);
 }
 void sample(uint8_t v){
  uint64_t t=n_++;unsigned video=v&3,sync=(v>>2)&3,line=(v>>4)&3;
  if(video>1||sync>1||line>1){loss();prevSync_=prevLine_=2;high_=0;knownRise_=false;return;}
  if(sync){if(prevSync_!=1){high_=0;knownRise_=prevSync_==0;}if(high_<=maxLong)++high_;}
  else if(prevSync_==1){if(knownRise_&&high_>=minLong&&high_<=maxLong)pending_=true;else if(high_>=minLong)loss();high_=0;knownRise_=false;}
  bool rise=prevLine_==0&&line==1;
  if(rise){
   if(pending_){finish(t);active_=true;pending_=false;first_=t;pixels_.clear();lines_.assign(1,0);}
   else if(active_){if(t-lastLine_<minWidth||t-lastLine_>maxWidth)loss();else lines_.push_back(pixels_.size());}
   lastLine_=t;
  }
  if(active_&&(t-lastLine_>=maxWidth||pixels_.size()>=maxSamples||lines_.size()>maxHeight))loss();
  if(pending_&&high_>maxLong)loss();
  if(active_)pixels_.push_back(video?255:0);
  prevSync_=sync;prevLine_=line;
 }
};
}
