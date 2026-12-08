/* C29.1G.4M-B — nominal autonomous interrupt handover.
 * Includes existing RESET composition. Does not emit IRQ electrical phases.
 * Clock sample age is exact for this nominal grid, not a measured aperture.
 */
#ifndef CLEAN_SLATE_IRQ_HANDOVER_H
#define CLEAN_SLATE_IRQ_HANDOVER_H
#include "reset-phase.h"
typedef struct {
 ResetPhase machine;
 uint64_t rise_time;
 unsigned rise_level;
 bool have_rise, bootstrap;
 unsigned samples;
 bool inhibit_nmi_response; // opt-in, transistor-model evidence only
 unsigned suppressed_pending;
} IrqHandover;
static inline bool irq_decoder(void *ctx,z80_t*c,uint64_t*p,uint64_t now){
 IrqHandover*s=ctx;
 // Pinned NMI response states 1674..1684. Preserve observed pin level,
 // but discard pending requests during response, including final arbitration.
 // Same-tick final-boundary policy is provisional, not a measured aperture.
 if(s->inhibit_nmi_response&&c->step>=Z80_NMI_STEP&&c->step<=1684&&s->machine.nmi.pending){
  s->machine.nmi.pending=false;s->suppressed_pending++;
 }
 bool boundary=ordinary_boundary(c->step)&&!s->bootstrap;
 if(boundary){
  if(!s->have_rise||now<s->rise_time||now-s->rise_time!=4)return false;
  if(!int_sample_final(&s->machine.intr,s->rise_time,s->rise_level))return false;
  s->samples++;
 }
 s->bootstrap=false;
 return int_decoder_tick(&s->machine.intr,&s->machine.nmi,c,p,boundary,now);
}
static inline void irq_handover_init(IrqHandover*s,uint64_t p){
 *s=(IrqHandover){0};reset_phase_init(&s->machine,p);
 s->bootstrap=true;s->machine.phase.decoder=irq_decoder;s->machine.phase.decoder_context=s;
}
static inline ResetPhaseView irq_handover_tick(IrqHandover*s,z80_t*c,uint64_t t,
 bool rise,unsigned reset,unsigned nmi,unsigned intr,unsigned wait,uint8_t data){
 if(intr>1)return (ResetPhaseView){0};
 ResetPhaseView v=reset_phase_tick(&s->machine,c,t,rise,reset,nmi,wait,data);
 if(!v.valid)return v;
 if(v.isolated){s->have_rise=false;s->bootstrap=true;}
 else if(rise){s->rise_time=t;s->rise_level=intr;s->have_rise=true;}
 return v;
}
#endif
