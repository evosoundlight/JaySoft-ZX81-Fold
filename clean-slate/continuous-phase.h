/* C29.1G.4K extended continuous phase trial, preserves G.4I baseline.
 * Include after pinned z80.h, generated Intent/intent() and io_setup().
 * Nominal phases only, no interrupt or reset integration. Changed HALT data
 * requires the explicitly marked U17-qualified local CPU derivative. */
#ifndef CLEAN_SLATE_CONTINUOUS_PHASE_H
#define CLEAN_SLATE_CONTINUOUS_PHASE_H
typedef enum {PH_IDLE,PH_M1,PH_READ,PH_WRITE,PH_IN,PH_OUT,PH_INTERNAL,PH_FAULT,PH_IRQ_HANDOFF,PH_NMI,PH_ACK} PhaseKind;
// Optional semantic decoder hook; null preserves the non-IRQ baseline.
typedef bool (*PhaseDecoderHook)(void*,z80_t*,uint64_t*,uint64_t);
typedef struct {
 PhaseKind kind;
 uint64_t now,start;
 unsigned waits,cycles,calls;
 uint64_t raw,mask;
 uint16_t addr;
 uint8_t data;
 bool initialized,drive,halt,hook_fault,complete_irq;
 unsigned irq_mode;
 PhaseDecoderHook decoder;
 void *decoder_context;
} MemoryPhase;
typedef struct {
 bool valid,sample,commit,begin,refresh,address_valid,discard,irq_handoff,vector_sample,irq_tail_unqualified;
 uint64_t unknown_controls;
 uint16_t irq_state;
 uint64_t irq_raw;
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
 if(s->decoder){if(!s->decoder(s->decoder_context,c,&p,s->now)){s->hook_fault=true;return 0;}s->raw=p;}
 else s->raw=z80_tick(c,p);
 s->calls++;return s->raw;
}
static inline PhaseView continuous_phase_tick(MemoryPhase*s,z80_t*c,uint64_t t,unsigned wait_level,uint8_t bus_data){
 PhaseView v={0};
 if(s->kind==PH_FAULT||s->kind==PH_IRQ_HANDOFF||s->hook_fault||wait_level>1||(s->initialized&&(s->now==UINT64_MAX||t!=s->now+1)))goto fault;
 s->initialized=true;s->now=t;
 if(s->kind!=PH_IDLE&&t-s->start==(s->kind==PH_NMI?20u:s->kind==PH_ACK?28u:s->kind==PH_INTERNAL?4u:(s->kind==PH_M1||s->kind==PH_IN||s->kind==PH_OUT)?16u:12u)+4ull*s->waits)s->kind=PH_IDLE;
 if(s->kind==PH_IDLE){
  s->start=t;s->waits=0;s->mask=0;s->drive=false;s->halt=false;
  uint64_t p=phase_cpu(s,c,false,0);
  if(s->hook_fault)goto fault;
  if(s->decoder&&(c->step==Z80_NMI_STEP||c->step==Z80_INT_IM0_STEP||c->step==Z80_INT_IM1_STEP||c->step==Z80_INT_IM2_STEP)){
   v.irq_handoff=true;v.irq_state=c->step;v.irq_raw=p;
   if(!s->complete_irq){s->kind=PH_IRQ_HANDOFF;v.valid=true;return v;}
   s->kind=c->step==Z80_NMI_STEP?PH_NMI:PH_ACK;
   s->irq_mode=c->im;s->addr=c->pc;s->mask=Z80_M1;
   if(s->kind==PH_NMI&&((p&Z80_CTRL_PIN_MASK)!=(Z80_M1|Z80_MREQ|Z80_RD)||Z80_GET_ADDR(p)!=s->addr))goto fault;
   if(s->kind==PH_ACK&&(p&Z80_CTRL_PIN_MASK))goto fault;
  }else if((p&Z80_CTRL_PIN_MASK)==(Z80_M1|Z80_MREQ|Z80_RD)&&(c->step==Z80_M1_T2||c->step==Z80_CB_M1_T2||c->step==Z80_ED_M1_T2||c->step==Z80_DDFD_M1_T2)){
   s->kind=PH_M1;s->addr=Z80_GET_ADDR(p);s->mask=Z80_M1;s->halt=(p&Z80_HALT)!=0;
  }else if(!(p&Z80_CTRL_PIN_MASK)){
   Intent a=io_setup(c);
   if(a.valid){s->kind=(a.mask&Z80_WR)?PH_OUT:PH_IN;s->addr=a.addr;s->data=a.data;}
   else {a=intent(c);
    if(!a.valid)s->kind=PH_INTERNAL;
    else {if(a.mask!=(Z80_MREQ|Z80_RD)&&a.mask!=(Z80_MREQ|Z80_WR))goto fault;
      s->kind=(a.mask&Z80_WR)?PH_WRITE:PH_READ;s->addr=a.addr;s->data=a.data;}
   }
  }else goto fault;
  s->cycles++;v.begin=true;
 }
 uint64_t x=t-s->start;
 if(s->kind==PH_INTERNAL){if(s->hook_fault)goto fault;v.valid=true;return v;}
 if(s->kind==PH_NMI||s->kind==PH_ACK){
  bool ack=s->kind==PH_ACK;
  unsigned sample=ack?16:8;
  if(!ack&&x==2)s->mask|=Z80_MREQ|Z80_RD;
  if(ack&&x==4){if(phase_cpu(s,c,false,0)&Z80_CTRL_PIN_MASK)goto fault;}
  if(ack&&x==10){if((phase_cpu(s,c,false,0)&Z80_CTRL_PIN_MASK)!=(Z80_M1|Z80_IORQ))goto fault;s->mask|=Z80_IORQ;}
  if(x==sample-2+4ull*s->waits&&!wait_level){
   uint16_t before=c->step;
   if((phase_cpu(s,c,true,bus_data)&Z80_CTRL_PIN_MASK)||c->step!=before||s->waits==UINT32_MAX)goto fault;
   s->waits++;
  }
  uint64_t q=sample+4ull*s->waits;
  if(x==q){
   if(phase_cpu(s,c,false,bus_data)&Z80_CTRL_PIN_MASK)goto fault;
   // This bounded seven-T ACK envelope covers IM0 RST only.
   if(ack&&s->irq_mode==0&&(c->opcode!=bus_data||(bus_data&0xc7)!=0xc7))goto fault;
   if(ack&&s->irq_mode==2&&c->dlatch!=bus_data)goto fault;
   v.vector_sample=ack&&s->irq_mode!=1;v.discard=!ack;v.sample_addr=s->addr;
   uint64_t p=phase_cpu(s,c,false,0);
   if((p&Z80_CTRL_PIN_MASK)!=(Z80_MREQ|Z80_RFSH))goto fault;
   s->addr=Z80_GET_ADDR(p);s->mask=Z80_RFSH;v.refresh=true;
  }
  if(x==q+2)s->mask|=Z80_MREQ;
  if(x==q+4){if(phase_cpu(s,c,false,0)&Z80_CTRL_PIN_MASK)goto fault;}
  if(x==q+6)s->mask&=~Z80_MREQ;
  if(x==q+8){
   if(phase_cpu(s,c,false,0)&Z80_CTRL_PIN_MASK)goto fault;
   s->mask=0;
  }
  // M-D: physical full-clock trace and netlist half-clock trace support
  // nominal ACK refresh controls. Extra internal T address remains unknown.
  if(ack&&x>=q+8)v.irq_tail_unqualified=true;
  if(x>=q+8){
   if(s->hook_fault)goto fault;
   v.valid=true;v.mask=s->mask;return v;
  }
  goto output;
 }
 bool io=s->kind==PH_IN||s->kind==PH_OUT;
 if(io){
  if(x==2&&s->kind==PH_OUT)s->drive=true;
  if(x==4){
   uint64_t p=phase_cpu(s,c,false,0);
   if(s->kind==PH_OUT){
    if((p&Z80_CTRL_PIN_MASK)!=(Z80_IORQ|Z80_WR)||Z80_GET_ADDR(p)!=s->addr||Z80_GET_DATA(p)!=s->data)goto fault;
   }else{Intent a=intent(c);if((p&Z80_CTRL_PIN_MASK)||!a.valid||a.mask!=(Z80_IORQ|Z80_RD)||a.addr!=s->addr)goto fault;}
   s->mask=Z80_IORQ|(s->kind==PH_OUT?Z80_WR:Z80_RD);
  }
  if(x==10+4ull*s->waits){
   uint16_t before=c->step;
   uint64_t p=phase_cpu(s,c,!wait_level,bus_data);
   if(!wait_level){if(c->step!=before||(p&Z80_CTRL_PIN_MASK)||s->waits==UINT32_MAX)goto fault;s->waits++;}
   else if(s->kind==PH_IN){if((p&Z80_CTRL_PIN_MASK)!=(Z80_IORQ|Z80_RD)||Z80_GET_ADDR(p)!=s->addr)goto fault;}
   else if(p&Z80_CTRL_PIN_MASK)goto fault;
  }
  if(x==14+4ull*s->waits){
   if(s->kind==PH_IN){v.sample=true;v.sample_addr=s->addr;}
   else{v.commit=true;v.commit_addr=s->addr;v.commit_data=s->data;}
   if(phase_cpu(s,c,false,bus_data)&Z80_CTRL_PIN_MASK)goto fault;
   s->mask=0;
  }
  goto output;
 }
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
#ifndef CLEAN_SLATE_HALT_DISCARD
   if(s->halt&&bus_data!=0x76)goto fault;
#endif
   v.sample=!s->halt;v.discard=s->halt;v.sample_addr=s->addr;
   phase_cpu(s,c,false,bus_data);
   if(c->opcode!=(s->halt?0x76:bus_data))goto fault;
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
 output:
 if(s->hook_fault)goto fault;
 v.address_valid=true;v.valid=true;v.mask=s->mask;v.address=s->addr;v.drive=s->drive;v.data=s->data;
 return v;
fault:
 s->kind=PH_FAULT;s->mask=0;s->drive=false;return (PhaseView){0};
}
#endif
