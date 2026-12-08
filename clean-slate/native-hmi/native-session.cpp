// F03.7A: private JNI entry points, called only by the serialized Java owner.
#include "session.hpp"
#include <jni.h>
#include <algorithm>
#include <cstdint>
#include <exception>

std::vector<uint8_t> workshop_decimal(const std::vector<uint8_t>& rom,const std::string& text);
namespace {
using f037::Session;
Session& session(jlong handle){
 if(!handle)throw std::logic_error("closed native session");
 return *reinterpret_cast<Session*>(static_cast<intptr_t>(handle));
}
void fail(JNIEnv* e,const char* message){
 if(e->ExceptionCheck())return;
 if(auto c=e->FindClass("java/lang/IllegalStateException"))e->ThrowNew(c,message);
}
template<class R,class F> R checked(JNIEnv* e,R fallback,F&& f){
 try{return f();}
 catch(const std::exception& x){fail(e,x.what());}
 catch(...){fail(e,"unknown native session failure");}
 return fallback;
}
template<class F> void checked_void(JNIEnv* e,F&& f){
 checked<int>(e,0,[&]{f();return 1;});
}
std::vector<uint8_t> bytes(JNIEnv* e,jbyteArray a,jsize max){
 if(!a)throw std::invalid_argument("missing byte array");
 const auto n=e->GetArrayLength(a);
 if(n>max)throw std::invalid_argument("oversize byte array");
 std::vector<uint8_t> v(static_cast<size_t>(n));
 if(n)e->GetByteArrayRegion(a,0,n,reinterpret_cast<jbyte*>(v.data()));
 if(e->ExceptionCheck())throw std::runtime_error("array transfer failed");
 return v;
}
}

extern "C" {
JNIEXPORT jlong JNICALL Java_com_zx81fold_emulator_NativeMachine_createNative(JNIEnv* e,jclass,jbyteArray rom){
 return checked<jlong>(e,0,[&]{
  const auto v=bytes(e,rom,8192);
  if(v.size()!=8192)throw std::invalid_argument("ROM must be 8192 bytes");
  f03::Rom image;std::copy(v.begin(),v.end(),image.begin());
  return static_cast<jlong>(reinterpret_cast<intptr_t>(new Session(image)));
 });
}
JNIEXPORT void JNICALL Java_com_zx81fold_emulator_NativeMachine_destroyNative(JNIEnv*,jclass,jlong h){
 delete reinterpret_cast<Session*>(static_cast<intptr_t>(h));
}
JNIEXPORT jlong JNICALL Java_com_zx81fold_emulator_NativeMachine_timeNative(JNIEnv* e,jclass,jlong h){
 return checked<jlong>(e,0,[&]{return static_cast<jlong>(session(h).time());});
}
JNIEXPORT jlong JNICALL Java_com_zx81fold_emulator_NativeMachine_advanceNative(JNIEnv* e,jclass,jlong h,jlong grids){
 return checked<jlong>(e,0,[&]{
  if(grids<0)throw std::invalid_argument("negative advance");
  return static_cast<jlong>(session(h).advance(static_cast<f03::Tick>(grids)));
 });
}
JNIEXPORT jlongArray JNICALL Java_com_zx81fold_emulator_NativeMachine_advanceProfileNative(JNIEnv* e,jclass,jlong h){
 return checked<jlongArray>(e,nullptr,[&]()->jlongArray{
  const auto& p=session(h).last_advance_profile();
  jlong v[5];for(unsigned i=0;i<5;++i)v[i]=static_cast<jlong>(p[i]);
  auto a=e->NewLongArray(5);if(!a)throw std::runtime_error("advance profile allocation");
  e->SetLongArrayRegion(a,0,5,v);return a;
 });
}
// Snapshot one complete picture, not individual samples or a second renderer.
// Little-endian packet: sequence, first/end sample indexes, width, height, raw pixels.
JNIEXPORT jbyteArray JNICALL Java_com_zx81fold_emulator_NativeMachine_pictureNative(JNIEnv* e,jclass,jlong h,jlong after){
 return checked<jbyteArray>(e,nullptr,[&]()->jbyteArray{
  if(after<0)throw std::invalid_argument("negative sequence");
  const auto& p=session(h).latest_picture();
  if(!p)return e->NewByteArray(0); // signal unavailable, distinct from unchanged
  if(p->sequence<=static_cast<uint64_t>(after))return nullptr;
  std::vector<uint8_t> packet;packet.reserve(32+p->raw.size());
  auto put=[&](uint64_t x,unsigned n){for(unsigned i=0;i<n;++i)packet.push_back(uint8_t(x>>(8*i)));};
  put(p->sequence,8);put(p->first,8);put(p->end,8);put(p->width,4);put(p->height,4);
  packet.insert(packet.end(),p->raw.begin(),p->raw.end());
  auto a=e->NewByteArray(static_cast<jsize>(packet.size()));
  if(!a)throw std::runtime_error("picture allocation failed");
  e->SetByteArrayRegion(a,0,static_cast<jsize>(packet.size()),reinterpret_cast<const jbyte*>(packet.data()));
  if(e->ExceptionCheck())throw std::runtime_error("picture transfer failed");
  return a;
 });
}
JNIEXPORT void JNICALL Java_com_zx81fold_emulator_NativeMachine_coldResetNative(JNIEnv* e,jclass,jlong h){
 checked_void(e,[&]{session(h).cold_reset();});
}
JNIEXPORT void JNICALL Java_com_zx81fold_emulator_NativeMachine_pauseNative(JNIEnv* e,jclass,jlong h,jboolean p){
 checked_void(e,[&]{session(h).set_paused(p==JNI_TRUE);});
}
JNIEXPORT void JNICALL Java_com_zx81fold_emulator_NativeMachine_keyNative(JNIEnv* e,jclass,jlong h,jint row,jint col,jboolean down){
 checked_void(e,[&]{session(h).set_key(static_cast<unsigned>(row),static_cast<unsigned>(col),down==JNI_TRUE);});
}
JNIEXPORT void JNICALL Java_com_zx81fold_emulator_NativeMachine_clearKeysNative(JNIEnv* e,jclass,jlong h){
 checked_void(e,[&]{session(h).clear_keys();});
}
JNIEXPORT void JNICALL Java_com_zx81fold_emulator_NativeMachine_startTapeNative(JNIEnv* e,jclass,jlong h,jbyteArray data,jbyteArray name,jboolean turbo){
 checked_void(e,[&]{auto& s=session(h);auto d=bytes(e,data,16384-9),n=bytes(e,name,128);s.enable_direct(turbo==JNI_TRUE);s.start_tape(d,n);});
}
JNIEXPORT jbyteArray JNICALL Java_com_zx81fold_emulator_NativeMachine_workshopDecimalNative(JNIEnv* e,jclass,jbyteArray rom,jstring text){
 return checked<jbyteArray>(e,nullptr,[&](){
  if(!text||e->GetStringUTFLength(text)>24)throw std::invalid_argument("number bounds");
  const char* c=e->GetStringUTFChars(text,nullptr);if(!c)throw std::runtime_error("number string");
  std::string literal(c);e->ReleaseStringUTFChars(text,c);
  auto out=workshop_decimal(bytes(e,rom,8192),literal);
  auto a=e->NewByteArray(5);if(!a||out.size()!=5)throw std::runtime_error("number result");
  e->SetByteArrayRegion(a,0,5,reinterpret_cast<const jbyte*>(out.data()));return a;
 });
}
JNIEXPORT void JNICALL Java_com_zx81fold_emulator_NativeMachine_startWorkshopTapeNative(JNIEnv* e,jclass,jlong h,jbyteArray data){
 checked_void(e,[&]{auto& s=session(h);s.enable_direct(true);s.start_tape(bytes(e,data,16375),{57,42,56,185},true);});
}
JNIEXPORT void JNICALL Java_com_zx81fold_emulator_NativeMachine_stopTapeNative(JNIEnv* e,jclass,jlong h){
 checked_void(e,[&]{session(h).stop_tape();});
}
JNIEXPORT jlong JNICALL Java_com_zx81fold_emulator_NativeMachine_tapeEndNative(JNIEnv* e,jclass,jlong h){
 return checked<jlong>(e,0,[&]{return static_cast<jlong>(session(h).tape_end());});
}
JNIEXPORT jboolean JNICALL Java_com_zx81fold_emulator_NativeMachine_tapeActiveNative(JNIEnv* e,jclass,jlong h){
 return checked<jboolean>(e,JNI_FALSE,[&]{return session(h).tape_active()?JNI_TRUE:JNI_FALSE;});
}
JNIEXPORT jboolean JNICALL Java_com_zx81fold_emulator_NativeMachine_loadReadyNative(JNIEnv* e,jclass,jlong h){
 return checked<jboolean>(e,JNI_FALSE,[&]{return session(h).load_ready()?JNI_TRUE:JNI_FALSE;});
}
JNIEXPORT jboolean JNICALL Java_com_zx81fold_emulator_NativeMachine_commandReadyNative(JNIEnv* e,jclass,jlong h){
 return checked<jboolean>(e,JNI_FALSE,[&]{return session(h).command_ready()?JNI_TRUE:JNI_FALSE;});
}
JNIEXPORT jlongArray JNICALL Java_com_zx81fold_emulator_NativeMachine_tapeStatusNative(JNIEnv* e,jclass,jlong h){
 return checked<jlongArray>(e,nullptr,[&]()->jlongArray{
  const auto& s=session(h);
  jlong values[]={s.tape_state(),static_cast<jlong>(s.tape_start()),static_cast<jlong>(s.tape_end()),static_cast<jlong>(s.time()),static_cast<jlong>(s.tape_finish()),static_cast<jlong>(s.tape_writes()),static_cast<jlong>(s.direct_bytes())};
  auto a=e->NewLongArray(7);if(!a)throw std::runtime_error("status allocation");
  e->SetLongArrayRegion(a,0,7,values);return a;
 });
}

JNIEXPORT jbyteArray JNICALL Java_com_zx81fold_emulator_NativeMachine_earAudioNative(JNIEnv* e,jclass,jlong h,jlong begin){
 return checked<jbyteArray>(e,nullptr,[&]()->jbyteArray{
  if(begin<0)throw std::invalid_argument("negative audio time");
  auto pcm=session(h).ear_audio(static_cast<f03::Tick>(begin));
  auto a=e->NewByteArray(static_cast<jsize>(pcm.size()));
  if(!a)throw std::runtime_error("audio allocation");
  if(!pcm.empty())e->SetByteArrayRegion(a,0,static_cast<jsize>(pcm.size()),reinterpret_cast<const jbyte*>(pcm.data()));
  return a;
 });
}

JNIEXPORT jlongArray JNICALL Java_com_zx81fold_emulator_NativeMachine_tapeProfileNative(JNIEnv* e,jclass,jlong h){
 return checked<jlongArray>(e,nullptr,[&]()->jlongArray{
  auto p=session(h).tape_profile();
  jlong values[]={static_cast<jlong>(p[0]),static_cast<jlong>(p[1]),static_cast<jlong>(p[2])};
  auto a=e->NewLongArray(3);if(!a)throw std::runtime_error("profile allocation");
  e->SetLongArrayRegion(a,0,3,values);return a;
 });
}

#ifdef F037_WORKSHOP_W1
JNIEXPORT jbyteArray JNICALL Java_com_zx81fold_emulator_NativeMachine_workshopListingNative(JNIEnv* e,jclass,jlong h){
 return checked<jbyteArray>(e,nullptr,[&]()->jbyteArray{
  const auto b=session(h).workshop_listing();
  auto a=e->NewByteArray(static_cast<jsize>(b.size()));if(!a)throw std::runtime_error("listing allocation");
  if(!b.empty())e->SetByteArrayRegion(a,0,static_cast<jsize>(b.size()),reinterpret_cast<const jbyte*>(b.data()));
  if(e->ExceptionCheck())throw std::runtime_error("listing transfer");
  return a;
 });
}
#endif

#ifdef F037_SAVE_H2
JNIEXPORT jlongArray JNICALL Java_com_zx81fold_emulator_NativeMachine_recordStatusNative(JNIEnv* e,jclass,jlong h){
 return checked<jlongArray>(e,nullptr,[&]{
  const auto& s=session(h);const auto& r=s.recording();
  jlong v[]={r.state,static_cast<jlong>(r.arm),static_cast<jlong>(s.time()),static_cast<jlong>(r.finish),static_cast<jlong>(r.pulses)};
  auto a=e->NewLongArray(5);if(!a)throw std::runtime_error("record status allocation");
  e->SetLongArrayRegion(a,0,5,v);return a;
 });
}
JNIEXPORT jboolean JNICALL Java_com_zx81fold_emulator_NativeMachine_recordStartNative(JNIEnv* e,jclass,jlong h,jboolean normal){
 return checked<jboolean>(e,JNI_FALSE,[&]{return session(h).begin_recording(normal==JNI_TRUE)?JNI_TRUE:JNI_FALSE;});
}
JNIEXPORT jboolean JNICALL Java_com_zx81fold_emulator_NativeMachine_recordCancelNative(JNIEnv* e,jclass,jlong h){
 return checked<jboolean>(e,JNI_FALSE,[&]{return session(h).cancel_recording()?JNI_TRUE:JNI_FALSE;});
}
JNIEXPORT jbyteArray JNICALL Java_com_zx81fold_emulator_NativeMachine_recordBytesNative(JNIEnv* e,jclass,jlong h,jboolean name){
 return checked<jbyteArray>(e,nullptr,[&]{
  const auto& r=session(h).recording();
  const auto& b=name==JNI_TRUE?r.name:r.payload;
  auto a=e->NewByteArray(static_cast<jsize>(b.size()));if(!a)throw std::runtime_error("record bytes allocation");
  if(!b.empty())e->SetByteArrayRegion(a,0,static_cast<jsize>(b.size()),reinterpret_cast<const jbyte*>(b.data()));
  return a;
 });
}
JNIEXPORT jbyteArray JNICALL Java_com_zx81fold_emulator_NativeMachine_micAudioNative(JNIEnv* e,jclass,jlong h){
 return checked<jbyteArray>(e,nullptr,[&]{
  const auto b=session(h).mic_audio();
  auto a=e->NewByteArray(static_cast<jsize>(b.size()));if(!a)throw std::runtime_error("MIC allocation");
  if(!b.empty())e->SetByteArrayRegion(a,0,static_cast<jsize>(b.size()),reinterpret_cast<const jbyte*>(b.data()));
  return a;
 });
}
#endif

}
