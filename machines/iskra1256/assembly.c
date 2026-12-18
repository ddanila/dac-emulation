/* Table 12 and appendix 1, plus the cycle times in table 1.
 * Keep the physical logic decoder separate from this programmer's view. */
#include "assembly.h"
#include "isa.h"
#include <ctype.h>
#include <string.h>

#define ROW(base,bits,name,manual,form,size,effect,time) \
  {name,manual,#form,effect,time,base,bits,size}
#define ADD "ACC += value, w1 nibble carry, w2 byte carry"
#define SUB "ACC -= value, w1/w2 no borrow"
#define ST "store ACC, clear ACC"
#define LOGIC "ACC logic, w1 zero, w2 reconstructed C8_n"
#define BR "conditional page branch, clear ACC"
#define KST "arithmetic, store to retained cell on page 0, clear ACC"
static const iskra_instruction rows[] = {
  ROW(0x00,5,"CALL13","ПВ",call,2,"push return, jump using bank latch","2.6"),
  ROW(0x20,0,"XORI","ДС",imm,2,LOGIC,"2.8"),
  ROW(0x21,0,"ANDI","∧",imm,2,LOGIC,"2.8"),
  ROW(0x22,0,"ORI","∨",imm,2,LOGIC,"2.8"),
  ROW(0x23,0,"ADDI","+С",imm,2,ADD,"2.6"),
  ROW(0x24,0,"ADD","+Я",direct,2,ADD,"3.4"),
  ROW(0x25,0,"ST","↑Я",direct,2,ST,"3.2"),
  ROW(0x26,0,"TABLE","ТАБ",none,1,"ACC = ROM[page:ACC]","3.4"),
  ROW(0x27,0,"XCHG","Обмен",none,1,"output = ACC, ACC = input","1.3"),
  ROW(0x28,0,"POLL","Опрос",none,1,"w2 = device request, clear ACC","1.3"),
  ROW(0x29,0,"IO","Вызов",none,1,"command ACC, return device status","1.6-5"),
  ROW(0x2c,0,"BNW1","УП0",branch,2,BR,"2.8"),
  ROW(0x2d,0,"BW1","УП1",branch,2,BR,"2.8"),
  ROW(0x2e,0,"BW2","УП2",branch,2,BR,"2.8"),
  ROW(0x2f,0,"JMP","БП",branch,2,"jump in current page","2.8"),
  ROW(0x30,0,"DISPATCH","ПК",page,2,"jump via inline table indexed by ACC, clear ACC","4"),
  ROW(0x31,0,"BANK","УСП",none,1,"select opposite ROM half for calls","1.3"),
  ROW(0x35,0,"BCDADD","ЦСЛ",none,1,"packed add, w2 carry, clear ACC","6.3-50"),
  ROW(0x36,0,"BCDSUB","ЦВЧ",none,1,"packed subtract, w2 no borrow, clear ACC","6.3-50"),
  ROW(0x3b,0,"RET","ВВ",none,1,"pop PC and restore bank","1.6"),
  ROW(0x3f,0,"PAGE","УСМ",none,1,"RAM page = ACC, clear ACC","1.3"),
  ROW(0x40,4,"SUB","−В",reg,1,SUB,"2"),
  ROW(0x50,3,"SUB.L","−МА",short,1,SUB,"2"),
  ROW(0x58,2,"SUBK.ST","−К↑",small,1,KST,"2"),
  ROW(0x5c,2,"ADDK.ST","+К↑",small,1,KST,"2"),
  ROW(0x60,3,"SUB.H","−СА",short,1,SUB,"2"),
  ROW(0x68,2,"SUBK","−К",small,1,SUB,"1.3"),
  ROW(0x6c,2,"ADDK","+К",small,1,ADD,"1.3"),
  ROW(0x70,3,"SUB","−А",short,1,SUB,"2"),
  ROW(0x78,3,"SUB","−(А)",indirect,1,SUB,"4"),
  ROW(0x80,4,"ADD","+В",reg,1,ADD,"2"),
  ROW(0x90,3,"ADD.L","+МА",short,1,ADD,"2"),
  ROW(0x98,3,"ADD.L","+М(А)",indirect,1,ADD,"4"),
  ROW(0xa0,3,"ADD.H","+СА",short,1,ADD,"2"),
  ROW(0xa8,3,"ADD.H","+С(А)",indirect,1,ADD,"4"),
  ROW(0xb0,3,"ADD","+А",short,1,ADD,"2"),
  ROW(0xb8,3,"ADD","+(А)",indirect,1,ADD,"4"),
  ROW(0xc0,4,"ST","↑В",reg,1,ST,"2"),
  ROW(0xd0,3,"ST.L","↑МА",short,1,ST,"2"),
  ROW(0xd8,3,"ST.L","↑М(А)",indirect,1,ST,"3.6"),
  ROW(0xe0,3,"ST.H","↑СА",short,1,ST,"2"),
  ROW(0xe8,3,"ST.H","↑С(А)",indirect,1,ST,"3.6"),
  ROW(0xf0,3,"ST","↑А",short,1,ST,"2"),
  ROW(0xf8,3,"ST","↑(А)",indirect,1,ST,"3.6"),
  ROW(0x33,0,"RET.33","ВВ?",none,1,"experimental RET alias","-"),
  ROW(0x37,0,"PAGE.37","УСМ?",none,1,"experimental PAGE alias","-"),
  ROW(0x38,0,"DISPATCH.38","ПК?",page,2,"experimental DISPATCH alias","-"),
  ROW(0x39,0,"BANK.39","УСП?",none,1,"experimental BANK alias","-"),
  ROW(0x3d,0,"BCDADD.3D","ЦСЛ?",none,1,"experimental BCDADD alias","-"),
  ROW(0x3e,0,"BCDSUB.3E","ЦВЧ?",none,1,"experimental BCDSUB alias","-")
};
#define NROWS (sizeof rows / sizeof *rows)
#define EQ(a,b) (strcmp((a),(b))==0)

const iskra_instruction *iskra_describe(unsigned code) {
  if (iskra_semantic(code)!=code) return NULL;
  return iskra_describe_extended(code);
}

const iskra_instruction *iskra_describe_extended(unsigned code) {
  for (unsigned i=0; i<NROWS; ++i)
    if (code-rows[i].base < (1u<<rows[i].bits)) return rows+i;
  return NULL;
}

/* Keep the reactor independent of stdio and WASI imports. */
static void digits(char *text, unsigned n, unsigned width) {
  size_t end=strlen(text)+width;
  text[end]=0;
  while (width--) {
    text[--end]="0123456789ABCDEF"[n&15];
    n>>=4;
  }
}

unsigned iskra_disassemble(char text[64], unsigned pc, unsigned op, unsigned arg) {
  return iskra_disassemble_mode(text,pc,op,arg,0);
}

unsigned iskra_disassemble_mode(char text[64], unsigned pc, unsigned op, unsigned arg, int experimental) {
  const iskra_instruction *d=experimental ? iskra_describe_extended(op) : iskra_describe(op);
  if (!d || (iskra_semantic(op)==I_DISPATCH && arg>63)) {
    strcpy(text,".byte $");
    digits(text,op,2);
    return 1;
  }
  const char *f=d->form;
  strcpy(text,d->name);
  if (EQ(f,"none")) return 1;
  strcat(text," ");
  if (d->size==1) {
    if (EQ(f,"reg")) strcat(text,"B");
    if (EQ(f,"short")) strcat(text,"A");
    if (EQ(f,"indirect")) strcat(text,"[A");
    digits(text,op-d->base+EQ(f,"small"),1);
    if (EQ(f,"indirect")) strcat(text,"]");
  } else {
    strcat(text,EQ(f,"direct") ? "[$" : "$");
    if (EQ(f,"call")) digits(text,op*256+arg,4);
    else if (EQ(f,"branch")) digits(text,(pc&0x3f00)|arg,4);
    else digits(text,arg,2);
    if (EQ(f,"direct")) strcat(text,"]");
  }
  return d->size;
}

typedef struct {
  iskra_assembly *out;
  const char *p, *start, *original;
  unsigned scope, origin, lo, hi;
  iskra_symbol *variable;
  unsigned pass, line, pc, kind, bank, wrap;
  int unresolved, symbol, experimental;
} parser;

static int fail(parser *s, const char *reason) {
  if (!s->out->error_line) {
    s->out->error_line=s->line;
    s->out->error_column=(unsigned)(s->p-s->start)+1;
    strncpy(s->out->error,reason,sizeof s->out->error-1);
  }
  return 0;
}

static void space(parser *s) {
  while (isspace((unsigned char)*s->p)) ++s->p;
}

static int take(parser *s, char ch) {
  space(s);
  if (*s->p!=ch) return 0;
  ++s->p;
  return 1;
}

static int identifier(parser *s, char *name) {
  space(s);
  unsigned i=0;
  if (!isalpha((unsigned char)*s->p) && *s->p!='_') return fail(s,"expected identifier");
  while (isalnum((unsigned char)*s->p) || *s->p=='_' || *s->p=='.') {
    if (i>=I_NAME-1) return fail(s,"identifier too long");
    name[i++]=(char)toupper((unsigned char)*s->p++);
  }
  name[i]=0;
  return 1;
}

static int scoped(parser *s, char *name) {
  if (!take(s,'.')) return identifier(s,name);
  if (!s->scope) return fail(s,"local label needs a preceding global label");
  char local[I_NAME];
  if (!identifier(s,local)) return 0;
  const char *parent=s->out->symbols[s->scope-1].name;
  if (strlen(parent)+strlen(local)+2>I_NAME) return fail(s,"qualified label too long");
  strcpy(name,parent);
  strcat(name,".");
  strcat(name,local);
  return 1;
}

static uint16_t *slot(iskra_assembly *out, const char *name) {
  unsigned hash=0;
  for (const char *c=name; *c; ++c) hash=hash*33+(unsigned char)*c;
  for (;;) {
    uint16_t *index=&out->index[hash++%(2*I_SYMBOLS)];
    if (!*index || EQ(out->symbols[*index-1].name,name)) return index;
  }
}

static iskra_symbol *lookup(parser *s, const char *name) {
  unsigned i=*slot(s->out,name);
  return i ? s->out->symbols+i-1 : NULL;
}

static int digit(char ch);
static int hardware(const char *n) {
  return (*n=='A' || *n=='B') && n[1] && !n[2] && digit(n[1])<(*n=='A'?8:16);
}

static int define(parser *s, const char *name, int v, unsigned type) {
  if (s->pass) return 1;
  if (hardware(name)) return fail(s,"reserved hardware register");
  if (lookup(s,name)) return fail(s,"duplicate symbol");
  if (s->out->count==I_SYMBOLS) return fail(s,"too many symbols");
  iskra_symbol *sym=s->out->symbols+s->out->count++;
  *slot(s->out,name)=(uint16_t)s->out->count;
  strcpy(sym->name,name);
  sym->value=v;
  sym->type=type;
  sym->line=s->line;
  sym->length=1;
  return 1;
}

static int digit(char ch) {
  int c=toupper((unsigned char)ch);
  if (c>='0' && c<='9') return c-'0';
  if (c>='A' && c<='F') return c-'A'+10;
  return 16;
}

/* Signed 32-bit expressions with bounded recursion and checked intermediates. */
static int expr(parser *s, unsigned priority, unsigned depth) {
  if (depth>24) return fail(s,"expression too deep");
  space(s);
  int64_t v=0;
  if (take(s,'(')) {
    v=expr(s,0,depth+1);
    if (!take(s,')')) return fail(s,"expected )");
  } else if (take(s,'-')) {
    v=-(int64_t)expr(s,10,depth+1);
  } else if (take(s,'~')) {
    v=~expr(s,10,depth+1);
  } else if (take(s,'\'')) {
    if (*s->p<32 || (unsigned char)*s->p>126 || s->p[1]!='\'')
      return fail(s,"expected one printable ASCII character");
    v=*s->p;
    s->p+=2;
  } else if (isalpha((unsigned char)*s->p) || *s->p=='_' || *s->p=='.') {
    char name[I_NAME];
    if (!scoped(s,name)) return 0;
    int fn=take(s,'(');
    if (fn && !EQ(name,"SIZEOF")) {
      int n=expr(s,0,depth+1);
      if (!take(s,')')) return fail(s,"expected )");
      if (EQ(name,"LO")) v=n&255;
      else if (EQ(name,"HI") || EQ(name,"PAGE")) v=((unsigned)n>>8)&255;
      else if (EQ(name,"BANK")) v=((unsigned)n>>13)&1;
      else return fail(s,"unknown expression function");
    } else {
      if (fn && (!scoped(s,name) || !take(s,')'))) return fail(s,"expected sizeof(name)");
      iskra_symbol *sym=lookup(s,name);
      s->symbol=1;
      if (sym && !sym->pending) {
        v=fn ? (int)sym->length : sym->value;
        if (!fn && sym->type==I_VAR) s->variable=sym;
      } else if (s->pass) {
        char msg[100]="undefined symbol ";
        return fail(s,strcat(msg,name));
      } else s->unresolved=1;
    }
  } else if (*s->p=='$' && digit(s->p[1])==16) {
    ++s->p;
    v=s->pc;
    s->symbol=1;
  } else {
    int base=10;
    if (take(s,'$')) base=16;
    else if (*s->p=='0' && strchr("oObB",s->p[1]) && s->p[1]) {
      base=toupper((unsigned char)s->p[1])=='B'?2:8;
      s->p+=2;
    }
    if (digit(*s->p)>=base) return fail(s,"expected number");
    while (digit(*s->p)<base) {
      v=v*base+digit(*s->p++);
      if (v>INT32_MAX) return fail(s,"number overflow");
    }
  }
  for (;;) {
    if (v<INT32_MIN || v>INT32_MAX) return fail(s,"expression overflow");
    space(s);
    static const char *const ops[]={"==","!=","<=",">=","<<",">>","<",">","|","^","&","+","-","*","/","%"};
    static const unsigned prec[]={4,4,5,5,6,6,5,5,1,2,3,7,7,8,8,8};
    unsigned i=0;
    while (i<sizeof prec/sizeof *prec && strncmp(s->p,ops[i],strlen(ops[i]))) i++;
    if (i==sizeof prec/sizeof *prec || prec[i]<=priority || s->out->error_line) return (int)v;
    s->p+=strlen(ops[i]);
    int rhs=expr(s,prec[i],depth+1);
    if (s->unresolved && !s->pass) { v=0; continue; }
    switch (i) {
    case 0: v=v==rhs; break;
    case 1: v=v!=rhs; break;
    case 2: v=v<=rhs; break;
    case 3: v=v>=rhs; break;
    case 4: case 5:
      if ((unsigned)rhs>=32) return fail(s,"shift must be 0..31");
      v=i==4 ? v*((int64_t)1<<rhs) : v>>rhs;
      break;
    case 6: v=v<rhs; break;
    case 7: v=v>rhs; break;
    case 8: v|=rhs; break;
    case 9: v^=rhs; break;
    case 10: v&=rhs; break;
    case 11: v+=rhs; break;
    case 12: v-=rhs; break;
    case 13: v*=rhs; break;
    default:
      if (!rhs) return fail(s,"division by zero");
      v=i==14 ? v/rhs : v%rhs;
    }
  }
}

static int value(parser *s) {
  s->variable=NULL;
  s->symbol=s->unresolved=0;
  return expr(s,0,0);
}

static int emit(parser *s, unsigned v, int hole) {
  if (s->pc>=I_ROM) return fail(s,"ROM overflow");
  if (s->pass) {
    if (v>255) return fail(s,"byte out of range");
    if (s->out->line[s->pc]) return fail(s,"overlapping output");
    s->out->bytes[s->pc]=(uint8_t)v;
    s->out->kind[s->pc]=hole ? 0 : s->kind;
    s->out->line[s->pc]=s->line;
    s->out->origin[s->pc]=(uint16_t)s->origin;
  }
  s->pc++;
  return 1;
}

static int reserve(parser *s, unsigned addr, unsigned length) {
  if (addr>=s->out->ram_size || !length || length>s->out->ram_size-addr)
    return fail(s,"RAM allocation outside configured memory");
  uint8_t *p=s->out->reserved+addr;
  if (memchr(p,1,length)) return fail(s,"overlapping RAM allocation");
  memset(p,1,length);
  return 1;
}

static int declaration(parser *s, const char *op) {
  s->unresolved=0;
  if (EQ(op,"RAM")) {
    unsigned lo=value(s);
    if (s->unresolved || !take(s,',')) return fail(s,"expected known RAM range");
    unsigned hi=value(s);
    if (s->unresolved || lo>hi || hi>=s->out->ram_size) return fail(s,"invalid RAM range");
    if (lo<0x30) {
      char ack[I_NAME];
      if (!take(s,',') || !identifier(s,ack) || !EQ(ack,"WORKSPACE"))
        return fail(s,"range covers hardware workspace. Add , workspace to acknowledge");
    }
    s->lo=lo;
    s->hi=hi+1;
    return 1;
  }
  char name[I_NAME];
  if (!identifier(s,name)) return 0;
  if (EQ(op,"REG")) {
    char reg[I_NAME];
    if (!take(s,',') || !identifier(s,reg) || !hardware(reg)) return fail(s,"expected A0..A7 or B0..BF");
    return define(s,name,(reg[0]=='A'?24:32)+digit(reg[1]),I_REGISTER);
  }
  unsigned count=1;
  int array=take(s,'[');
  if (array || take(s,',')) {
    count=value(s);
    if (s->unresolved || !count || count>s->out->ram_size || (array && !take(s,']')))
      return fail(s,"invalid RAM array length");
  }
  int fixed=take(s,'=');
  unsigned address=fixed?(unsigned)value(s):s->lo;
  if (s->unresolved) return fail(s,"RAM address must be known");
  if (s->pass) return 1;
  if (fixed && !reserve(s,address,count)) return 0;
  if (!fixed && !s->hi) return fail(s,"declare .ram before automatic variables");
  if (!define(s,name,(int)address,I_VAR)) return 0;
  iskra_symbol *sym=s->out->symbols+s->out->count-1;
  sym->length=count;
  sym->pending=fixed?0:s->hi;
  return 1;
}

static int constants(iskra_assembly *out, int final);

static int directive(parser *s, const char *op) {
  if (!s->pass && (EQ(op,"VAR") || EQ(op,"ORG") || EQ(op,"RAM") || EQ(op,"FILL") ||
                   EQ(op,"HOLE") || EQ(op,"BANK") || EQ(op,"KIND")) && !constants(s->out,0)) return 0;
  if (EQ(op,"RAM") || EQ(op,"REG") || EQ(op,"VAR")) return declaration(s,op);
  if (EQ(op,"EQU")) {
    char name[I_NAME];
    if (!identifier(s,name) || !take(s,',')) return fail(s,"expected name, value");
    const char *expression=s->original+(s->p-s->start);
    int n=value(s);
    if (!define(s,name,n,I_CONST)) return 0;
    if (!s->pass && s->unresolved) {
      iskra_symbol *sym=s->out->symbols+s->out->count-1;
      sym->pending=1;
      sym->expression=expression;
      sym->scope=s->scope;
      sym->pc=s->pc;
    }
    return 1;
  }
  if (EQ(op,"BYTE")) {
    do {
      int n=value(s);
      if (!emit(s,n,0)) return 0;
    } while (take(s,','));
    return 1;
  }
  int n=value(s);
  if (EQ(op,"ASSERT")) return !s->pass || n || fail(s,"assertion failed");
  if (EQ(op,"EXPECT")) {
    if (!take(s,',')) return fail(s,"expected address, byte");
    int b=value(s);
    if (!s->pass) return 1;
    if ((unsigned)n>=I_ROM || (unsigned)b>255 || s->out->check[n])
      return fail(s,"invalid or duplicate expectation");
    s->out->check[n]=1;
    s->out->expected[n]=(uint8_t)b;
    return 1;
  }
  if (s->unresolved) return fail(s,"layout needs a known value");
  if (EQ(op,"ORG")) {
    if ((unsigned)n>=I_ROM) return fail(s,"origin out of range");
    s->origin=s->pc=n;
    s->bank=n&0x2000;
  } else if (EQ(op,"BANK")) {
    if ((unsigned)n>1) return fail(s,"bank must be 0 or 1");
    s->bank=n*8192;
  } else if (EQ(op,"KIND")) {
    if (n!=1 && n!=2) return fail(s,"kind must be 1 or 2");
    s->kind=n;
  } else if (EQ(op,"FILL") || EQ(op,"HOLE")) {
    int b=0, hole=EQ(op,"HOLE");
    if (!hole) {
      if (!take(s,',')) return fail(s,"expected count, byte");
      b=value(s);
    }
    if (n<1 || n>I_ROM) return fail(s,"invalid length");
    while (n--) if (!emit(s,b,hole)) return 0;
  } else return fail(s,"unknown directive");
  return 1;
}

static int instruction(parser *s, const char *name) {
  int call=EQ(name,"CALL");
  if (call) name="CALL13";
  int bracket=take(s,'[');
  const char *form=NULL;
  int reg=0;
  if (EQ(name,"ADD") || EQ(name,"ST") || EQ(name,"SUB") ||
      EQ(name,"ADD.L") || EQ(name,"ADD.H") || EQ(name,"SUB.L") ||
      EQ(name,"SUB.H") || EQ(name,"ST.L") || EQ(name,"ST.H")) {
    space(s);
    const char *begin=s->p;
    char alias[I_NAME];
    if (isalpha((unsigned char)*begin) || *begin=='_') {
      if (!identifier(s,alias)) return 0;
      iskra_symbol *sym=lookup(s,alias);
      int addr=hardware(alias)?(alias[0]=='A'?24:32)+digit(alias[1]):
               sym && sym->type==I_REGISTER?sym->value:0;
      if (addr) {
        reg=addr>=32?addr-32:addr-24;
        if (bracket && addr>=32) return fail(s,"only A registers support indirection");
        form=addr>=32?"reg":bracket?"indirect":"short";
        if (sym && sym->line>s->line) return fail(s,"declare register before use");
      } else s->p=begin;
    }
    if (!form && bracket) form="direct";
  }
  for (unsigned i=0; i<NROWS; ++i) {
    const iskra_instruction *d=rows+i;
    if (!EQ(d->name,name)) continue;
    if (!s->experimental && iskra_semantic(d->base)!=d->base)
      return fail(s,"enable experimental mnemonics for aliases");
    const char *f=d->form;
    if (form ? !EQ(f,form) : (bracket || EQ(f,"reg") || EQ(f,"short") ||
                             EQ(f,"indirect") || EQ(f,"direct"))) continue;
    unsigned op=d->base+reg, arg=0, pc=s->pc;
    if (d->size==2 || EQ(f,"small")) {
      arg=(unsigned)value(s);
      if (s->pass && s->variable && (EQ(f,"branch") || EQ(f,"call")))
        return fail(s,"RAM variable used as a ROM target");
      if (s->pass && EQ(f,"direct")) {
        if (arg>255) return fail(s,"direct RAM exceeds page zero. Use PAGE and [A0] with an explicit pointer");
        if (s->variable && arg-(unsigned)s->variable->value>=s->variable->length)
          return fail(s,"RAM offset outside declared variable");
      }
      if (!s->pass) arg=1;
      if (EQ(f,"small")) {
        if (arg<1 || arg>4) return fail(s,"K must be 1..4");
        op+=arg-1;
      } else if (EQ(f,"call")) {
        if (s->pass && (call ? arg>=I_ROM || (arg&8192)!=s->bank : arg>=8192))
          return fail(s,"wrong call bank or target. Check BANK and .bank, or encode CALL13 explicitly");
        op=(arg>>8)&31;
        arg&=255;
      } else if (EQ(f,"branch")) {
        if (s->pass && (s->symbol || arg>255) && (arg>>8)!=(pc>>8))
          {
          char error[160]="branch crosses ROM page. Target $";
          digits(error,arg,4);
          strcat(error,", reachable $");
          digits(error,pc&~255u,4);
          strcat(error,"..$");
          digits(error,pc|255,4);
          return fail(s,strcat(error,". Move target or use explicit transfer"));
        }
        arg&=255;
      } else if (EQ(f,"page") && arg>63) return fail(s,"dispatch page exceeds 63");
    }
    if (bracket && !take(s,']')) return fail(s,"expected ]");
    if (s->pass && pc<I_ROM) s->out->instruction[pc]=(uint8_t)d->size;
    if (!emit(s,op,0)) return 0;
    if (d->size==2) {
      if ((pc&255)==255) {
        if (!s->wrap) return fail(s,"operand wraps to page start");
        s->pc=iskra_next(pc,1);
      }
      if (!emit(s,arg,0)) return 0;
    }
    if (iskra_semantic(op)==I_BANK) s->bank=(pc&8192)^8192;
    else if (op<I_XOR) s->bank=pc&8192;
    return 1;
  }
  return fail(s,"unknown mnemonic or addressing mode");
}

static int statement(parser *s) {
  char name[I_NAME];
  space(s);
  if (!*s->p) return 1;
  const char *begin=s->p;
  int local=take(s,'.');
  if (!identifier(s,name)) return 0;
  if (take(s,':')) {
    if (local) {
      s->p=begin;
      if (!scoped(s,name) || !take(s,':')) return 0;
    }
    if (s->pc>=I_ROM || !define(s,name,(int)s->pc,I_LABEL)) return fail(s,"invalid label");
    if (!local) s->scope=(unsigned)(lookup(s,name)-s->out->symbols)+1;
    space(s);
    if (!*s->p) return 1;
    local=take(s,'.');
    if (!identifier(s,name)) return 0;
  }
  if (!(local ? directive(s,name) : instruction(s,name))) return 0;
  space(s);
  return !*s->p || fail(s,"trailing input");
}

/* Fixed reservations take precedence, even when declared after automatic arrays. */
static int allocate(iskra_assembly *out) {
  for (unsigned i=0;i<out->count;i++) {
    iskra_symbol *v=out->symbols+i;
    if (v->type!=I_VAR || !v->pending) continue;
    unsigned run=0,addr=(unsigned)v->value;
    while (addr<v->pending && run<v->length)
      run=out->reserved[addr++]?0:run+1;
    parser s={.out=out,.line=v->line,.start=v->name,.p=v->name};
    if (run<v->length) return fail(&s,"no contiguous space in declared RAM range");
    v->value=(int)(addr-run);
    v->pending=0;
    if (!reserve(&s,addr-run,run)) return 0;
  }
  return 1;
}

static size_t read_line(char *line, const char *p) {
  size_t n=strcspn(p,"\n");
  if (n>=1024) return n;
  memcpy(line,p,n);
  line[n]=0;
  for (char *c=line; *c; ++c) {
    if (*c=='\'' && c[1] && c[2]=='\'') c+=2;
    else if (*c==';') { *c=0; break; }
  }
  return n;
}

static int constants(iskra_assembly *out, int final) {
  for (unsigned round=0;;round++) {
    unsigned waiting=0, changed=0;
    for (unsigned i=0;i<out->count;i++) {
      iskra_symbol *v=out->symbols+i;
      if (v->type!=I_CONST || !v->pending) continue;
      char line[1024];
      read_line(line,v->expression);
      parser s={.out=out,.line=v->line,.scope=v->scope,.pc=v->pc,.start=line,.p=line};
      v->value=value(&s);
      if (out->error_line) return 0;
      if (s.unresolved) waiting=i+1;
      else { v->pending=0; v->expression=NULL; changed++; }
    }
    if (!waiting) return 1;
    if (!changed || round>=127) {
      if (!final) return 1;
      iskra_symbol *v=out->symbols+waiting-1;
      parser s={.out=out,.line=v->line,.start=v->name,.p=v->name};
      return fail(&s,"circular or unresolved constant (maximum 128 dependency levels)");
    }
  }
}

int iskra_assemble(iskra_assembly *out, const char *source, int allow_wrap) {
  return iskra_assemble_mode(out,source,allow_wrap,0);
}

int iskra_assemble_mode(iskra_assembly *out, const char *source, int allow_wrap, int experimental) {
  return iskra_assemble_ram(out,source,allow_wrap,experimental,4096);
}

int iskra_assemble_ram(iskra_assembly *out, const char *source, int allow_wrap, int experimental, unsigned ram_size) {
  memset(out,0,sizeof *out);
  if (!ram_size || ram_size>65536) {
    strcpy(out->error,"invalid RAM size");
    return 0;
  }
  out->ram_size=ram_size;
  for (unsigned pass=0; pass<2; ++pass) {
    parser s={.out=out,.pass=pass,.kind=1,.wrap=allow_wrap!=0,.experimental=experimental};
    for (const char *p=source; *p;) {
      ++s.line;
      char line[1024];
      s.original=p;
      s.start=s.p=line;
      size_t n=read_line(line,p);
      if (n>=sizeof line) return fail(&s,"line too long");
      if (!statement(&s) || out->error_line) return 0;
      p+=n;
      if (*p) ++p;
    }
    if (!pass && (!allocate(out) || !constants(out,1))) return 0;
  }
  return 1;
}
