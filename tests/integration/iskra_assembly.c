#include "assembly.h"
#include <assert.h>
#include <string.h>

static iskra_assembly a;
int main(void) {
  unsigned known=0, rows=0;
  for (unsigned i=0;i<256;i++) {
    const iskra_instruction *d=iskra_describe(i);
    known+=!!d;
    rows+=d && d->base==i;
    char line[64];
    unsigned size=iskra_disassemble(line,0,i,37);
    assert(iskra_assemble(&a,line,0));
    assert(a.bytes[0]==i && a.kind[0] && (size==1 || a.bytes[1]==37));
    assert(!a.kind[size]);
    size=iskra_disassemble_mode(line,0,i,37,1);
    if (!d && iskra_describe_extended(i)) assert(!iskra_assemble(&a,line,0));
    assert(iskra_assemble_mode(&a,line,0,1));
    assert(a.bytes[0]==i && a.kind[0] && (size==1 || a.bytes[1]==37));
    assert(!a.kind[size]);
  }
  assert(known==244 && rows==44 && !iskra_describe(0x39));
  assert(iskra_assemble(&a,".equ N, 0o10\n.kind 2\n.fill 2,(N-1)*3\n.hole 2\n"
                           "BANK\nCALL foo\n.org $2100\nfoo: RET\n.expect 1,21\n.assert N",0));
  assert(a.bytes[1]==21 && a.kind[1]==2 && !a.kind[2] && a.check[1]);
  assert(a.bytes[5]==1 && a.bytes[0x2100]==0x3b);
  assert(iskra_assemble(&a,".org $1ff\nADDI 5",1) && a.bytes[256]==5);
  const char *bad[]={"JMP absent","ADDI 256","CALL $2000","CALL13 $2000","ST A8",
    ".org 255\nJMP 0",".byte 1\n.org 0\n.byte 2","a: BANK\na: RET",
    ".assert 0","JMP far\n.org 256\nfar: RET","ADDK 5",".byte 1/0",".fill -1,2"};
  for (unsigned i=0;i<sizeof bad/sizeof *bad;i++)
    assert(!iskra_assemble(&a,bad[i],0) && a.error_line && strlen(a.error));
}
