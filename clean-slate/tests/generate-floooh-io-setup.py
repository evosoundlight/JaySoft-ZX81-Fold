#!/usr/bin/env python3
"""Source-derived I/O phase intents for pinned Floooh decoder (zlib/libpng)."""
import re,sys
from pathlib import Path
s=Path(sys.argv[1]).read_text()
reads=[]; writes=[]
for line in s.splitlines():
 m=re.search(r"case\s+(\d+):\s*_wait\(\);_ioread\(([^)]+)\);_goto\((\d+)\);",line)
 if m:
  state=int(m[1]); assert int(m[3])==state+1
  assert re.search(rf"case\s+{state-1}:\s*_goto\({state}\);",s)
  reads.append(state)
 m=re.search(r"case\s+(\d+):\s*_iowrite\(([^,]+),([^)]+)\);_goto\((\d+)\);",line)
 if m:
  state=int(m[1]); assert int(m[4])==state+1
  assert m[2] in ("cpu->wz","cpu->bc") and re.fullmatch(r"cpu->(?:[abcdehl]|dlatch)|0",m[3])
  assert re.search(rf"case\s+{state+1}:\s*_wait\(\);",s)
  writes.append((state,m[2],m[3]))
assert len(reads)==len(writes)==13
out=["/* Derived from pinned z80.h (Andre Weissflog, zlib/libpng). */",
"static Intent io_setup(const z80_t *cpu){"," switch(cpu->step){"]
out += [f" case {x-1}: {{ z80_t copy=*cpu;copy.step={x};return intent(&copy); }}" for x in reads]
out += [f" case {x}: return (Intent){{true,Z80_IORQ|Z80_WR,{a},{d}}};" for x,a,d in writes]
out += [" default:return (Intent){0};"," }","}"]
Path(sys.argv[2]).write_text("\n".join(out)+"\n")
print("io_setup_reads=13 io_setup_writes=13")
