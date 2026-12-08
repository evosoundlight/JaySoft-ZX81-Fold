#!/usr/bin/env python3
"""Derive read-only transaction intents from the pinned Floooh decoder.
Derived from Andre Weissflog's z80.h (zlib/libpng); not a modified CPU.
Reject unrecognized expressions and source shape instead of guessing.
"""
import re,sys
from pathlib import Path
s=Path(sys.argv[1]).read_text()
out=["/* Generated trial intent table; source: floooh/chips z80.h, Andre Weissflog, zlib/libpng. */",
"static Intent intent(const z80_t *cpu) {", " switch(cpu->step) {"]
counts={"mread":0,"mwrite":0,"ioread":0}
addr=re.compile(r"cpu->(?:pc|bc|de|wz|addr|sp|hl)(?:\+\+|--|\+1)?$")
data=re.compile(r"cpu->(?:[abcd ehlf]|dlatch|pch|pcl|spl|sph|hlx\[cpu->hlx_idx\]\.[lh])$".replace(" ",""))
for line in s.splitlines():
 if not re.search(r"case .*_wait\(\).*_(mread|mwrite|ioread)\(",line):continue
 m=re.search(r"case\s+(\w+):.*?_wait\(\);\s*_(mread|mwrite|ioread)\((.*?)\);",line)
 if not m:raise ValueError(line)
 state,kind,args=m.groups(); parts=args.split(","); a=parts[0]
 if a=="--cpu->sp":a="(cpu->sp-1)"
 elif addr.fullmatch(a):a=a.removesuffix("++").removesuffix("--")
 else:raise ValueError(a)
 if kind=="mwrite":
  if len(parts)!=2 or not data.fullmatch(parts[1]):raise ValueError(parts)
  d=parts[1]
 else:
  if len(parts)!=1:raise ValueError(parts)
  d="0"
 guard=""
 if state=="Z80_DDFD_D_T5":guard="if(cpu->opcode!=0x36) return (Intent){0}; "
 elif "if (" in line.split("_wait()")[0]:raise ValueError(line)
 mask={"mread":"Z80_MREQ|Z80_RD","mwrite":"Z80_MREQ|Z80_WR","ioread":"Z80_IORQ|Z80_RD"}[kind]
 out.append(f" case {state}: {guard}return (Intent){{true,{mask},(uint16_t)({a}),(uint8_t)({d})}};")
 counts[kind]+=1
assert counts=={"mread":176,"mwrite":86,"ioread":13},counts
out+=[" default:return (Intent){0};"," }","}"]
Path(sys.argv[2]).write_text("\n".join(out)+"\n")
print(counts)
