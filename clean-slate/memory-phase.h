/* C29.1G.4I bounded autonomous M1/memory phase scheduler.
 * Include after pinned z80.h and generated Intent/intent().
 * Nominal phase model, not physical propagation or a complete CPU scheduler.
 * Unsupported cycle classes fail closed. No interrupts in this trial.
 */
#ifndef CLEAN_SLATE_MEMORY_PHASE_H
#define CLEAN_SLATE_MEMORY_PHASE_H
typedef enum {PH_IDLE,PH_M1,PH_READ,PH_WRITE,PH_FAULT} PhaseKind;
typedef struct {
 PhaseKind kind;
 uint64_t now,start;
 unsigned waits,cycles,calls;
 uint64_t raw,mask;
 uint16_t addr;
 uint8_t data;
 bool initialized,drive;
} MemoryPhase;
typedef struct {
 bool valid,sample,commit,begin,refresh;
 uint64_t mask;
 uint16_t address,sample_addr,commit_addr;
 bool drive;
 uint8_t data,commit_data;
} PhaseView;
static inline void phase_init(MemoryPhase*s,uint64_t p){*s=(MemoryPhase){.raw=p};}
static inline uint64_t phase_cpu(MemoryPhase*s,z80_t*c,bool wait,uint8_t data){
 uint64_t p=s->raw&~(Z80_WAIT|Z80_INT|Z80_NMI);
 if(wait)p|=Z80_WAIT;
 Z80_SET_DATA(p,data);
 s->raw=z80_tick(c,p);s->calls++;return s->raw;
}
static inline PhaseView memory_phase_tick(MemoryPhase*s,z80_t*c,uint64_t t,unsigned wait_level,uint8_t bus_data){
 PhaseView v={0};
 if(s->kind==PH_FAULT||wait_level>1||(s->initialized&&(s->now==UINT64_MAX||t!=s->now+1)))goto fault;
 s->initialized=true;s->now=t;
 if(s->kind!=PH_IDLE&&t-s->start==(s->kind==PH_M1?16u:12u)+4ull*s->waits)s->kind=PH_IDLE;
 if(s->kind==PH_IDLE){
  s->start=t;s->waits=0;s->mask=0;s->drive=false;
  uint64_t p=phase_cpu(s,c,false,0);
  if((p&Z80_CTRL_PIN_MASK)==(Z80_M1|Z80_MREQ|Z80_RD)&&c->step==Z80_M1_T2&&!(p&Z80_HALT)){
   s->kind=PH_M1;s->addr=Z80_GET_ADDR(p);s->mask=Z80_M1;
  }else if(!(p&Z80_CTRL_PIN_MASK)){
   Intent a=intent(c);
   if(!a.valid||(a.mask!=(Z80_MREQ|Z80_RD)&&a.mask!=(Z80_MREQ|Z80_WR)))goto fault;
   s->kind=(a.mask&Z80_WR)?PH_WRITE:PH_READ;s->addr=a.addr;s->data=a.data;
  }else goto fault;
  s->cycles++;v.begin=true;
 }
 uint64_t x=t-s->start;
 if(x==2){
  if(s->kind==PH_M1||s->kind==PH_READ)s->mask|=Z80_MREQ|Z80_RD;
  else {s->mask|=Z80_MREQ;s->drive=true;}
 }
 if(x==6+4ull*s->waits){
  uint16_t before=c->step;
  if(!wait_level){
   if(s->waits==UINT32_MAX)goto fault;
   uint64_t p=phase_cpu(s,c,true,bus_data);
   if(c->step!=before||(p&Z80_CTRL_PIN_MASK))goto fault;
   s->waits++;
  }else if(s->kind!=PH_M1){
   // The semantic decoder emits its event here; the external levels stay held.
   uint64_t p=phase_cpu(s,c,false,bus_data);
   uint64_t want=Z80_MREQ|(s->kind==PH_WRITE?Z80_WR:Z80_RD);
   if((p&Z80_CTRL_PIN_MASK)!=want||Z80_GET_ADDR(p)!=s->addr||
      (s->kind==PH_WRITE&&Z80_GET_DATA(p)!=s->data))goto fault;
  }
  if(s->kind==PH_WRITE)s->mask|=Z80_WR;
 }
 if(s->kind==PH_M1){
  if(x==8+4ull*s->waits){
   v.sample=true;v.sample_addr=s->addr;
   phase_cpu(s,c,false,bus_data);
   if(c->opcode!=bus_data)goto fault;
   uint64_t p=phase_cpu(s,c,false,0);
   if((p&Z80_CTRL_PIN_MASK)!=(Z80_MREQ|Z80_RFSH))goto fault;
   s->addr=Z80_GET_ADDR(p);s->mask=Z80_RFSH;v.refresh=true;
  }
  if(x==10+4ull*s->waits)s->mask|=Z80_MREQ;
  if(x==12+4ull*s->waits){if(phase_cpu(s,c,false,0)&Z80_CTRL_PIN_MASK)goto fault;}
  if(x==14+4ull*s->waits)s->mask&=~Z80_MREQ;
 }else if(x==10+4ull*s->waits){
  if(s->kind==PH_READ){v.sample=true;v.sample_addr=s->addr;}
  else {v.commit=true;v.commit_addr=s->addr;v.commit_data=s->data;}
  if(phase_cpu(s,c,false,bus_data)&Z80_CTRL_PIN_MASK)goto fault;
  s->mask=0;
 }
 v.valid=true;v.mask=s->mask;v.address=s->addr;v.drive=s->drive;v.data=s->data;
 return v;
fault:
 s->kind=PH_FAULT;s->mask=0;s->drive=false;return (PhaseView){0};
}
#endif
