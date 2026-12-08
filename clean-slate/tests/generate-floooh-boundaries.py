#!/usr/bin/env python3
"""Pinned source-derived ordinary-fetch boundary map; no upstream edits.
Derived from Andre Weissflog's z80.h (zlib/libpng); not a modified CPU.
"""
import re,sys
from pathlib import Path
s=Path(sys.argv[1]).read_text()
states=[]
for line in s.splitlines():
 if not re.search(r"case\s+\w+:.*(?:_fetch\(\)|_z80_fetch\(cpu,pins\))",line):continue
 m=re.match(r"\s*case\s+(\w+):",line)
 assert m and not re.search(r"\bif\s*\(|_wait\(|_goto\(|return ",line),line
 states.append(m[1])
assert len(states)==len(set(states))==516,len(states)
out=["/* Derived from pinned floooh/chips z80.h, Andre Weissflog, zlib/libpng. */",
"static bool ordinary_boundary(uint16_t state){"," switch(state){"]
out += [f" case {x}:" for x in states]
out+=["  return true;"," default:return false;"," }","}"]
Path(sys.argv[2]).write_text("\n".join(out)+"\n")
print("ordinary_fetch_states=",len(states))
