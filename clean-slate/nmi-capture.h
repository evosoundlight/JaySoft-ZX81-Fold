/* C29.1G.4D — independent active-low NMI event capture.
 * Integration trial for pinned Floooh z80.h blob 055d581d6b7042dee217908566a772a4502d8b12.
 * Include after z80.h. No upstream source modifications.
 * This is a logical edge latch, not an analog pulse-width filter.
 */
#ifndef CLEAN_SLATE_NMI_CAPTURE_H
#define CLEAN_SLATE_NMI_CAPTURE_H
#include <stdint.h>
#include <stdbool.h>
typedef struct {
    uint64_t time, edges, accepted, coalesced;
    bool initialized, level, pending;
} NmiCapture;
static inline void nmi_capture_init(NmiCapture *n) {
    *n=(NmiCapture){0};
}
// Observe resolved physical level (0 asserted, 1 released). First sample
// establishes baseline without inventing a falling edge. Reject unknown,
// reversal, and conflicting same-time observations; order must be explicit.
static inline bool nmi_observe(NmiCapture *n,uint64_t time,unsigned level) {
    if(level>1)return false;
    if(n->initialized&&(time<n->time||(time==n->time&&level!=n->level)))return false;
    if(n->initialized&&n->level&&!level){
        n->edges++;
        if(n->pending)n->coalesced++;
        n->pending=true;
    }
    n->initialized=true;n->time=time;n->level=level;
    return true;
}
// Source-pinned bridge: deliver a pending request to the decoder's internal
// interrupt latch, not a synthetic replay of the physical NMI pin.
// Every decoder call must use this bridge. INT and WAIT retain native handling.
// Caller must arrange observation before the intended acceptance boundary;
// same-time ordering and real silicon aperture are not inferred here.
static inline uint64_t nmi_decoder_tick(NmiCapture *n,z80_t *cpu,uint64_t pins) {
    const uint16_t before=cpu->step;
    cpu->int_bits=(cpu->int_bits&~Z80_NMI)|(n->pending?Z80_NMI:0);
    pins=z80_tick(cpu,pins&~Z80_NMI);
    if(before!=Z80_NMI_STEP&&cpu->step==Z80_NMI_STEP){
        n->pending=false;n->accepted++;
    }
    return pins;
}
#endif
