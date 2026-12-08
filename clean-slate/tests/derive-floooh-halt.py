#!/usr/bin/env python3
"""Generate a clearly marked local derivative of the pinned Floooh z80.h.
Original copyright and zlib/libpng notice remain intact.
No modification of upstream repository or original downloaded header.
"""
from pathlib import Path
import sys,hashlib
src=Path(sys.argv[1]).read_bytes()
assert hashlib.sha1(b"blob "+str(len(src)).encode()+b"\0"+src).hexdigest()=="055d581d6b7042dee217908566a772a4502d8b12"
s=src.decode()
pairs=[
("case Z80_M1_T2: _wait(); cpu->opcode = _gd(); _goto(Z80_M1_T3);",
 "case Z80_M1_T2: _wait(); if (!(pins & Z80_HALT)) cpu->opcode = _gd(); _goto(Z80_M1_T3);"),
("case Z80_M1_T4: cpu->addr = cpu->hl; _goto(cpu->opcode);",
 "case Z80_M1_T4: cpu->addr = cpu->hl; _goto((pins & Z80_HALT) ? 118 : cpu->opcode);")]
for old,new in pairs:
 assert s.count(old)==1,old
 s=s.replace(old,new)
s="/* Clean Slate local derivative: U17 HALT discard correction, 2026-11-27. Original notice below. */\n#define CLEAN_SLATE_HALT_DISCARD 1\n"+s
Path(sys.argv[2]).write_text(s)
print("HALT patch: two decoder sites; original header verified")
