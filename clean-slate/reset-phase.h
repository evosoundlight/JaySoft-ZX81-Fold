/* C29.1G.4M-A — RESET composition with the continuous phase trial.
 * Include after z80.h, intent and io_setup tables, continuous-phase.h.
 * Nominal event priority: RESET before CPU phase action at same tick.
 * This is a logical cancellation contract, not a DRAM write-aperture model.
 */
#ifndef CLEAN_SLATE_RESET_PHASE_H
#define CLEAN_SLATE_RESET_PHASE_H
#include "reset-supervisor.h"
typedef struct {
 MemoryPhase phase;
 ResetSupervisor reset;
 NmiCapture nmi;
 IntSample intr;
 bool isolated, initialized;
 unsigned cancelled;
} ResetPhase;
typedef struct {
 PhaseView bus;
 bool valid, isolated, cancelled, restarted;
} ResetPhaseView;
static inline void reset_phase_init(ResetPhase *s,uint64_t p){
 *s=(ResetPhase){0};phase_init(&s->phase,p);
 reset_supervisor_init(&s->reset);nmi_capture_init(&s->nmi);int_sample_init(&s->intr);
}
static inline ResetPhaseView reset_phase_tick(ResetPhase*s,z80_t*c,uint64_t t,
 bool rise,unsigned reset_level,unsigned nmi_level,unsigned wait_level,uint8_t bus_data){
 ResetPhaseView v={0};
 ResetView r=reset_observe(&s->reset,c,&s->nmi,&s->intr,&s->phase.raw,t,rise,reset_level,nmi_level);
 if(!r.valid)return v;
 v.valid=true;v.restarted=r.restarted;
 if(!r.cpu_allowed){
  if(!s->isolated&&s->phase.initialized&&s->phase.kind!=PH_IDLE&&s->phase.kind!=PH_FAULT){
   v.cancelled=true;s->cancelled++;
  }
  s->isolated=true;
  s->phase.kind=PH_IDLE;s->phase.mask=0;s->phase.drive=false;s->phase.initialized=false;
  v.isolated=true;v.bus.valid=true;return v;
 }
 if(r.restarted){
  uint64_t raw=s->phase.raw;
  PhaseDecoderHook hook=s->phase.decoder;void *context=s->phase.decoder_context;bool complete_irq=s->phase.complete_irq;
  phase_init(&s->phase,raw);s->phase.decoder=hook;s->phase.decoder_context=context;s->phase.complete_irq=complete_irq;
  s->isolated=false;
 }
 // Observe NMI independently. Optional decoder hook handles delivery;
 // without hook pending NMI is not delivered to this memory/I/O trial.
 if(!nmi_observe(&s->nmi,t,nmi_level)){v.valid=false;return v;}
 v.bus=continuous_phase_tick(&s->phase,c,t,wait_level,bus_data);
 v.valid=v.bus.valid;return v;
}
#endif
