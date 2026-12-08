/* C29.1G.4G reset supervisor trial.
 * Nominal logical reset, with conservative complete rising-to-rising cycles.
 * Not a physical reset synchronizer or an analog power-on RC model.
 * Include after z80.h.
 */
#ifndef CLEAN_SLATE_RESET_SUPERVISOR_H
#define CLEAN_SLATE_RESET_SUPERVISOR_H
#include "int-sample.h"
typedef enum {RESET_RUN,RESET_HOLD,RESET_QUALIFIED,RESET_RELEASE,RESET_FAULT} ResetMode;
typedef struct {
 ResetMode mode;
 uint64_t time, last_rise;
 unsigned complete_cycles, resets;
 bool initialized, have_rise;
} ResetSupervisor;
typedef struct {
 bool valid, cpu_allowed, address_z, data_z, controls_inactive, restarted;
} ResetView;
static inline void reset_supervisor_init(ResetSupervisor *r){*r=(ResetSupervisor){0};}
// Feed every master-half-period tick and independent CPU rising-edge flag.
// Already-running initial condition; power-on sequencing is a separate gate.
// No decoder ticks while held. Early release is explicitly indeterminate,
// not an assumed successful reset or a resumed partial transaction.
static inline ResetView reset_observe(ResetSupervisor*r,z80_t*c,NmiCapture*n,IntSample*i,
 uint64_t*p,uint64_t t,bool rise,unsigned reset_level,unsigned nmi_level){
 ResetView v={0};
 if(reset_level>1||nmi_level>1||(r->initialized&&(r->time==UINT64_MAX||t!=r->time+1)))return v;
 r->initialized=true;r->time=t;v.valid=true;
 if(!reset_level){
  if(r->mode==RESET_RUN||r->mode==RESET_RELEASE||r->mode==RESET_FAULT){
   r->mode=RESET_HOLD;r->complete_cycles=0;r->have_rise=false;
   nmi_capture_init(n);int_sample_init(i);
  }
  if(r->mode==RESET_HOLD&&rise){
   if(r->have_rise){
    if(t-r->last_rise!=4){r->mode=RESET_FAULT;goto isolated;}
    r->complete_cycles++;
   }
   r->have_rise=true;r->last_rise=t;
   if(r->complete_cycles==3){
    *p=z80_reset(c);nmi_capture_init(n);int_sample_init(i);
    r->resets++;r->mode=RESET_QUALIFIED;
   }
  }
 }else{
  if(r->mode==RESET_HOLD)r->mode=RESET_FAULT;
  if(r->mode==RESET_QUALIFIED)r->mode=RESET_RELEASE;
  if(r->mode==RESET_RELEASE&&rise){
   // A held NMI is the new baseline, not an invented assertion edge.
   nmi_capture_init(n);int_sample_init(i);
   if(!nmi_observe(n,t,nmi_level)){r->mode=RESET_FAULT;goto isolated;}
   r->mode=RESET_RUN;v.restarted=true;
  }
  if(r->mode==RESET_RUN){v.cpu_allowed=true;return v;}
 }
isolated:
 // CPU output drive intent only: other bus owners may still drive.
 // Discard raw controls during reset; no writes or callbacks from this view.
 v.address_z=true;v.data_z=true;v.controls_inactive=true;
 return v;
}
#endif
