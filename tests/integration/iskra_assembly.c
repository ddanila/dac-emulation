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
  assert(iskra_assemble(&a,".equ N, SIZE+1\n.equ SIZE,2\n.reg count,B0\n.reg ptr,A2\n"
                          ".ram $40,$7F\n.var buffer,N\n.var slot = $41\n"
                          "start: ADD count\n.loop: ADD [ptr]\nBNW1 .loop\nST [buffer+1]\n"
                          ".assert sizeof(buffer)==3\n.byte lo($),';',0b110,5%3,hi($1234)\n"
                          "other: JMP .loop\n.loop: RET",0));
  assert(a.bytes[0]==0x80 && a.bytes[1]==0xba && a.bytes[3]==1 && a.bytes[5]==0x43);
  assert(a.bytes[6]==6 && a.bytes[7]==';' && a.bytes[8]==6 && a.bytes[9]==2 &&
         a.bytes[10]==18 && a.bytes[12]==13);
  assert(iskra_assemble_ram(&a,".var high = $FFFF\n.byte hi(high)",0,0,65536));
  assert(a.bytes[0]==255);
  const char *bad[]={".reg test,BF\nADD [test]",".reg B0,A0",".var v = $100\nST [v]",
    ".var v[2]=$40\nADD [v+2]",".ram 0,40",".var one=$40\n.var two=$40",
    ".ram $40,$41\n.var large,3",".equ n,k\n.equ k,n","JMP .no_parent",
    ".byte 1<<32",".byte 'Я'",".var v = $1000","JMP absent","ADDI 256","CALL $2000","CALL13 $2000","ST A8",
    ".org 255\nJMP 0",".byte 1\n.org 0\n.byte 2","a: BANK\na: RET",
    ".assert 0","JMP far\n.org 256\nfar: RET","ADDK 5",".byte 1/0",".fill -1,2"};
  for (unsigned i=0;i<sizeof bad/sizeof *bad;i++)
    assert(!iskra_assemble(&a,bad[i],0) && a.error_line && strlen(a.error));
}
