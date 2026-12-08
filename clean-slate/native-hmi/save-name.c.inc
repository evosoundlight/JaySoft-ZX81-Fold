/* Read-only SAVE name pointer at the H1-qualified held opcode.
 * No register or memory mutation. Pinned improved ROM only.
 */
int zx_save_name_pointer(void* handle,uint64_t tick){
 State* st=handle;
 if(!st||st->faulted||st->next_tick!=tick||
    !st->previous.address_valid||st->previous.address!=0x02fb||
    (st->previous.mask&(Z80_M1|Z80_MREQ|Z80_RD))!=(Z80_M1|Z80_MREQ|Z80_RD)||
    st->previous.drive||st->handover.machine.phase.kind!=PH_M1)return -1;
 return st->cpu.de;
}
