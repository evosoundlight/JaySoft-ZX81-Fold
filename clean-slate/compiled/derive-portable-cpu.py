"""Derive portable C ABI from the pinned, qualified native bridge.
Same preflight, scheduler and 32-field view. No N-API in the execution loop.
Trusted, same-layout engineering import only; not a portable state format.
"""
import pathlib, sys, subprocess, re
src,out=map(pathlib.Path,sys.argv[1:3])
assert subprocess.check_output(["git","hash-object",str(src)],text=True).strip()=="bb3625ff15bd14946051a9969c6cd8c4d1eadef4"
s=src.read_text()
prefix=s.split("static int fault(",1)[0]
start=s.index("  if(t!=next||")
end=s.index('  printf("{\\"t\\":',start)
core=s[start:end]
core=re.sub(r'return fault\("([^"]+)",t\);',r'return fail(st,"\1");',core)
assert "return fault" not in core and core.count("return fail(")==12,core
fields=[
"t","low(mask,Z80_M1)","low(mask,Z80_MREQ)","low(mask,Z80_RD)","low(mask,Z80_WR)","low(mask,Z80_IORQ)","low(mask,Z80_RFSH)","halt",
"v.address_valid?(int)v.address:(r.isolated?-2:-1)","v.drive?(int)v.data:-2",
"v.begin","v.sample","v.discard","v.vector_sample","v.commit","v.sample_addr","v.commit_addr","v.commit_data",
"s.machine.phase.kind","t-s.machine.phase.start","Z80_GET_ADDR(s.machine.phase.raw)","s.machine.phase.addr",
"v.refresh","v.irq_handoff","v.irq_tail_unqualified","r.isolated","r.restarted","s.machine.phase.waits","c.pc","c.sp","c.a","c.r"]
assert len(fields)==32
header=r'''
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
typedef struct { z80_t cpu; IrqHandover handover; PhaseView previous; uint64_t next_tick; bool faulted; } State;
static const char* fail(State*st,const char*msg){st->faulted=true;return msg;}
size_t zx_state_size(void){return sizeof(State);}
void* zx_restore(const void*data,size_t len,uint64_t tick){
 if(len!=sizeof(State))return NULL;
 State*st=calloc(1,sizeof(*st));if(!st)return NULL;
 memcpy(st,data,len);
 if(st->faulted||st->next_tick!=tick||st->handover.machine.phase.decoder!=NULL||
    st->handover.machine.phase.decoder_context!=NULL){free(st);return NULL;}
 st->handover.machine.phase.decoder=irq_decoder;
 st->handover.machine.phase.decoder_context=&st->handover;
 return st;
}
void zx_close(void*state){free(state);}
const char* zx_tick(void*state,uint64_t t,unsigned reset,unsigned nmi,unsigned intr,unsigned wait,int data,int64_t*view){
 State*st=state;
 if(!st||st->faulted)return "invalid state";
#define s (st->handover)
#define c (st->cpu)
#define prev (st->previous)
#define next (st->next_tick)
'''
tail=r'''
 prev=v;next++;
#undef s
#undef c
#undef prev
#undef next
 return NULL;
}
'''
out.write_text(prefix+header+core+"\n".join(f" view[{i}]=(int64_t)({e});" for i,e in enumerate(fields))+"\n"+tail)
