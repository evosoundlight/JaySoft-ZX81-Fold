/* C29.1 resolved integration A: native U18 electrical boundary.
 * Line protocol: t reset nmi int wait data; active-low inputs 0/1;
 * data -1=X, -2=Z, 0..255 known. One JSON view per tick.
 * Nominal scheduler retained; no hardware waveform/impedance claim.
 * Preflight uses current phase to reject unresolved consumed data BEFORE
 * decoder mutation; unused decoder input is an explicitly inert placeholder.
 */
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#define CHIPS_IMPL
#include "z80.h"
typedef struct {bool valid;uint64_t mask;uint16_t addr;uint8_t data;} Intent;
#include "intents.h"
#include "io-setup.h"
#include "boundaries.h"
#include "continuous-phase.h"
#include "irq-handover.h"
#ifndef CLEAN_SLATE_HALT_NEXT_PC
#error U18 required
#endif
typedef enum {NEED_NONE,NEED_READ,NEED_VECTOR,NEED_WRITE} Need;
static Need need_at(const IrqHandover*s,uint64_t t,unsigned reset){
 const MemoryPhase*p=&s->machine.phase;
 if(!reset||s->machine.reset.mode!=RESET_RUN||!p->initialized||t<p->start)return NEED_NONE;
 uint64_t x=t-p->start,w=4ull*p->waits;
 switch(p->kind){
 case PH_M1:return x==8+w&&!p->halt?NEED_READ:NEED_NONE;
 case PH_READ:return x==10+w?NEED_READ:NEED_NONE;
 case PH_WRITE:return x==10+w?NEED_WRITE:NEED_NONE;
 case PH_IN:return x==14+w?NEED_READ:NEED_NONE;
 case PH_OUT:return x==14+w?NEED_WRITE:NEED_NONE;
 case PH_ACK:return x==16+w&&p->irq_mode!=1?NEED_VECTOR:NEED_NONE;
 default:return NEED_NONE;
 }
}
static int low(uint64_t mask,uint64_t bit){return (mask&bit)?0:1;}
static int fault(const char*why,uint64_t t){
 printf("{\"fault\":\"%s\",\"t\":%llu}\n",why,(unsigned long long)t);fflush(stdout);return 1;
}
int main(void){
 z80_t c;IrqHandover s;irq_handover_init(&s,z80_init(&c));
 s.machine.phase.complete_irq=true;
 PhaseView prev={0};unsigned long long tick;uint64_t next=0;
 unsigned reset,nmi,intr,wait;int data;
 while(scanf("%llu %u %u %u %u %d",&tick,&reset,&nmi,&intr,&wait,&data)==6){
  uint64_t t=tick;
  if(t!=next||reset>1||nmi>1||intr>1||wait>1||data< -2||data>255)return fault("input",t);
  Need need=need_at(&s,t,reset);
  if(need!=NEED_NONE){
   if(data<0)return fault("unresolved-required-data",t);
   if(!prev.address_valid||prev.address!=s.machine.phase.addr)return fault("previous-address",t);
   if(need==NEED_READ&&(!(prev.mask&Z80_RD)||prev.drive))return fault("previous-read",t);
   if(need==NEED_VECTOR&&((prev.mask&(Z80_M1|Z80_IORQ))!=(Z80_M1|Z80_IORQ)||prev.drive))return fault("previous-ack",t);
   if(need==NEED_WRITE&&(!(prev.mask&Z80_WR)||!prev.drive||data!=prev.data))return fault("previous-write",t);
  }
  ResetPhaseView r=irq_handover_tick(&s,&c,t,t%4==0,reset,nmi,intr,wait,data>=0?(uint8_t)data:0);
  PhaseView v=r.bus;
  if(!r.valid)return fault("scheduler",t);
  if(v.unknown_controls)return fault("unqualified-controls",t);
  if((v.sample!=(need==NEED_READ))||(v.vector_sample!=(need==NEED_VECTOR))||(v.commit!=(need==NEED_WRITE)))return fault("preflight-event-mismatch",t);
  if(v.commit&&(v.commit_addr!=prev.address||v.commit_data!=data))return fault("commit-mismatch",t);
  if((v.sample||v.vector_sample||v.discard)&&(!prev.address_valid||v.sample_addr!=prev.address))return fault("sample-address-mismatch",t);
  if(v.discard&&(!(prev.mask&Z80_RD)||prev.drive))return fault("discard-window",t);
  uint64_t mask=v.mask;int halt=r.isolated?1:low(s.machine.phase.raw,Z80_HALT);
  printf("{\"t\":%llu,\"pins\":{\"m1\":%d,\"mreq\":%d,\"rd\":%d,\"wr\":%d,\"iorq\":%d,\"rfsh\":%d,\"halt\":%d},",
   tick,low(mask,Z80_M1),low(mask,Z80_MREQ),low(mask,Z80_RD),low(mask,Z80_WR),low(mask,Z80_IORQ),low(mask,Z80_RFSH),halt);
  if(v.address_valid)printf("\"address\":%u,",v.address);
  else printf("\"address\":\"%c\",",r.isolated?'Z':'X');
  if(v.drive)printf("\"drive\":%u,",v.data);else printf("\"drive\":\"Z\",");
  printf("\"begin\":%u,\"sample\":%u,\"discard\":%u,\"vector\":%u,\"commit\":%u,\"sampleAddress\":%u,\"commitAddress\":%u,\"commitData\":%u,",
   v.begin,v.sample,v.discard,v.vector_sample,v.commit,v.sample_addr,v.commit_addr,v.commit_data);
  printf("\"phaseKind\":%u,\"phaseAge\":%llu,\"rawAddress\":%u,\"phaseAddress\":%u,", (unsigned)s.machine.phase.kind,(unsigned long long)(t-s.machine.phase.start),(unsigned)Z80_GET_ADDR(s.machine.phase.raw),(unsigned)s.machine.phase.addr);
  printf("\"refresh\":%u,\"irq\":%u,\"irqTail\":%u,\"isolated\":%u,\"restart\":%u,\"waits\":%u,\"pc\":%u,\"sp\":%u,\"a\":%u,\"r\":%u}\n",
   v.refresh,v.irq_handoff,v.irq_tail_unqualified,r.isolated,r.restarted,s.machine.phase.waits,c.pc,c.sp,c.a,c.r);
  fflush(stdout);prev=v;next++;
 }
 return feof(stdin)?0:1;
}
