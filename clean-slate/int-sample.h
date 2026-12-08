/* C29.1G.4E: explicit INT boundary sample, separate from NMI edge capture.
 * Trial bridge for exact pinned Floooh decoder; include after z80.h.
 * Does not identify instruction boundaries or establish physical sampling aperture.
 */
#ifndef CLEAN_SLATE_INT_SAMPLE_H
#define CLEAN_SLATE_INT_SAMPLE_H
#include "nmi-capture.h"
typedef struct {
    uint64_t sample_time, samples, consumed;
    bool valid, initialized, asserted;
} IntSample;
static inline void int_sample_init(IntSample *s){*s=(IntSample){0};}
// Only the scheduler's independently qualified final-T sample may call this.
// An arbitrary asserted INT level must never become a pending interrupt.
static inline bool int_sample_final(IntSample *s,uint64_t time,unsigned level){
    if(level>1||s->valid||(s->initialized&&time<=s->sample_time))return false;
    s->initialized=true;s->sample_time=time;s->valid=true;s->asserted=level==0;s->samples++;
    return true;
}
static inline bool int_decoder_tick(IntSample *s,NmiCapture*n,z80_t*c,uint64_t*p,
                                   bool boundary,uint64_t now){
    if(boundary&&(!s->valid||s->sample_time>now))return false;
    // Do not deliver unsampled raw INT, or allow the previous decoder call's
    // INT to survive. The CPU still decides IFF, EI/DI and NMI priority.
    c->int_bits=(c->int_bits&~Z80_INT)|
      (boundary&&s->asserted?Z80_INT:0);
    *p=nmi_decoder_tick(n,c,*p&~Z80_INT);
    if(boundary){s->valid=false;s->consumed++;}
    return true;
}
#endif
