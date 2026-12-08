#!/usr/bin/env python3
"""U18 local derivative of pinned U17-qualified CPU. Preserve original notice."""
from pathlib import Path
import sys,subprocess
src,dst=map(Path,sys.argv[1:3])
subprocess.run([sys.executable,str(Path(__file__).with_name("derive-floooh-halt.py")),str(src),str(dst)],check=True)
s=dst.read_text()
old="static inline uint64_t _z80_halt(z80_t* cpu, uint64_t pins) {\n    cpu->pc--;\n    return pins | Z80_HALT;\n}"
new="static inline uint64_t _z80_halt(z80_t* cpu, uint64_t pins) {\n    (void)cpu; // PC already points beyond HALT\n    return pins | Z80_HALT;\n}"
assert s.count(old)==1
s=s.replace(old,new)
a=s.index("static inline uint64_t _z80_fetch(z80_t* cpu, uint64_t pins) {")
b=s.index("static inline uint64_t _z80_fetch_cb",a)
f=s[a:b]
old="return _z80_set_ab_x(pins, cpu->pc++, Z80_M1|Z80_MREQ|Z80_RD);"
assert f.count(old)==2
f=f.replace(old,"return _z80_set_ab_x(pins, (pins & Z80_HALT) ? cpu->pc : cpu->pc++, Z80_M1|Z80_MREQ|Z80_RD);")
import re
f,n=re.subn(r"(pins &= ~Z80_HALT;)\n\s+cpu->pc\+\+;",r"\1",f)
assert n==2
s=s[:a]+f+s[b:]
dst.write_text("/* Clean Slate U18 trial: HALT PC hold and interrupt release, 2026-11-27. */\n#define CLEAN_SLATE_HALT_NEXT_PC 1\n"+s)
print("U18 local derivative: HALT PC hold; both ordinary fetch branches and both interrupt exits")
