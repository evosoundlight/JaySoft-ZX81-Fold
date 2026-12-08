/* F03.7J1: isolated optional direct LOAD seam on the existing CPU.
 * No global arm, no fabricated return or modified ROM.
 * Called only at the held first LD (HL),C fetch before decoder sample.
 */
int zx_direct_load(void* handle,uint64_t tick,unsigned first,unsigned last,unsigned value){
 State* st=handle;
 if(!st||st->faulted||st->next_tick!=tick||first>255||value>255||
    last<0x4009||last>=0x8000||st->cpu.hl!=0x4009||st->cpu.c!=first||
    !st->previous.address_valid||st->previous.address!=0x037f||
    (st->previous.mask&(Z80_M1|Z80_MREQ|Z80_RD))!=(Z80_M1|Z80_MREQ|Z80_RD)||
    st->previous.drive||st->handover.machine.phase.kind!=PH_M1)return 0;
 st->cpu.hl=(uint16_t)last;st->cpu.c=(uint8_t)value;
 return 1;
}
