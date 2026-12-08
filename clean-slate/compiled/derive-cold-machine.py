"""Derive a standalone cold-boot driver from the verified U15.7 live loop.
No modification of original C/ULA kernels. Add only fresh startup and key input.
"""
import pathlib,sys
cpu,live,out=map(pathlib.Path,sys.argv[1:4])
s=cpu.read_text()
assert s.count("size_t zx_state_size(void)")==1
s+='''
void* zx_create(void){
 State*st=calloc(1,sizeof(*st));if(!st)return NULL;
 irq_handover_init(&st->handover,z80_init(&st->cpu));
 st->handover.machine.phase.complete_irq=true;
 return st;
}
'''
cpu.write_text(s)
s=live.read_text()
assert s.count("int main(int argc,char** argv)")==1
s=s.split("int main(int argc,char** argv)")[0]
def replace(a,b):
 global s
 assert s.count(a)==1,a
 s=s.replace(a,b)
replace(" size_t zx_state_size(void);"," void* zx_create(void);\n size_t zx_state_size(void);")
replace(" int refreshes=0;void* cpu=nullptr;A<39> result{};"," int refreshes=0;void* cpu=nullptr;A<39> result{};int keyRow=-1,keyCol=-1;")
replace(" ~Live(){if(cpu)zx_close(cpu);}",""" Live(const Tables& tables,const A<8192>& r):ula(tables),rom(r){
  ula.h=0;
  ula.gates={1,0,1,1,0,1,0,0,1,0,1,0,0,1,0,0,1};
  p={1,1,1,1,1,1,1};ram.fill(X);
  cpu=zx_create();if(!cpu)throw std::runtime_error("fresh CPU allocation failed");
 }
 ~Live(){if(cpu)zx_close(cpu);}""")
replace("  return {p,address,drive,io,address>=0?ram[address&0x3fff]:X};","""  if(io==0x7f&&keyRow>=0&&(address&(1<<keyRow))==0)io&=~(1<<keyCol);
  return {p,address,drive,io,address>=0?ram[address&0x3fff]:X};""")
out.write_text(s)
