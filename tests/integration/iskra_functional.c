#include "machines/iskra1256/functional.h"
#include "machines/iskra1256/screen.h"
#include <assert.h>
#include <string.h>

static void guarded_reads(void) {
  uint8_t rom[16384] = {0x23, 5, 0x30, 0x20, [9]=0x42, [0x2042]=0x26};
  uint8_t valid[16384] = {1};
  iskra_functional m;
  iskra_functional_init(&m, rom, valid);
  uint8_t reads[16384] = {0};
  m.reads = reads;
  assert(iskra_functional_step(&m)==ISKRA_F_HOLE && m.fault==1 && !m.instructions);
  assert(reads[0] && !reads[1]);
  valid[1]=valid[2]=1;
  assert(iskra_functional_run(&m, 4)==ISKRA_F_HOLE && m.fault==3);
  valid[3]=1;
  assert(iskra_functional_step(&m)==ISKRA_F_HOLE && m.fault==9 && m.acc==5);
  valid[9]=2;
  assert(iskra_functional_run(&m, 4)==ISKRA_F_HOLE && m.fault==0x2042);
  valid[0x2042]=1;
  assert(iskra_functional_step(&m)==ISKRA_F_HOLE && m.fault==0x2000);
  assert(reads[1] && reads[2] && reads[3] && reads[9] && reads[0x2042]);
  assert(!reads[4] && !reads[0x2000]);
}

static void decimal_call(void) {
  uint8_t rom[16384] = {0x31, 0, 7, 0x36, 0x3b, [0x2007]=0x35, 0x3b};
  iskra_functional m;
  iskra_functional_init(&m, rom, NULL);
  m.ram[0]=0x99;
  m.ram[16]=1;
  assert(iskra_functional_run(&m, 4)==ISKRA_F_LIMIT);
  assert(m.pc==3 && !m.sp && !m.ram[0] && m.ram[1]==1);
  assert(iskra_functional_step(&m)==ISKRA_F_STEP);
  assert(m.ram[0]==0x99 && !m.ram[1] && m.w2);
  assert(iskra_functional_step(&m)==ISKRA_F_STACK);
}

/* 3.030.002 ТО, appendix 1 §§1.3, 1.5. Indirect reads use the RAM page
 * register. The subsequent constant store keeps only the cell number. */
static void latched_store(void) {
  for (unsigned op=0x58; op<=0x5f; ++op) {
    uint8_t rom[16384] = {0xb8, (uint8_t)op};
    iskra_functional m;
    iskra_functional_init(&m, rom, NULL);
    m.page=2;
    m.ram[0x18]=0x52;
    m.ram[0x252]=17;
    assert(iskra_functional_run(&m, 2)==ISKRA_F_LIMIT);
    int delta=1+(op&3);
    assert(m.ram[0x52]==17+((op&4)?delta:-delta));
    assert(m.ram[0x252]==17 && m.page==2 && !m.acc && m.address==0x52);
  }
}

/* §1.10: the high byte of the operand register pairs with the last
 * participating result byte. Check rounding, carry and the untouched tail. */
static void decimal_fields(void) {
  for (unsigned sel=0; sel<2; ++sel)
    for (unsigned off=0; off<8; ++off)
      for (unsigned round=0; round<2; ++round) {
        uint8_t rom[16384] = {0x35, 0x36};
        iskra_functional m;
        iskra_functional_init(&m, rom, NULL);
        unsigned control=off | (sel<<3) | (round<<7);
        unsigned count=8-off;
        m.acc=control;
        m.ram[(sel?8:16)+off]=1;
        m.ram[0]=0x98;
        for (unsigned i=1;i<count;++i) m.ram[i]=0x99;
        if (off) m.ram[count]=0x45;
        assert(iskra_functional_step(&m)==ISKRA_F_STEP);
        assert(!m.acc && m.w2==round);
        for (unsigned i=0;i<count;++i) assert(m.ram[i]==(round?0:0x99));
        if (off) assert(m.ram[count]==0x45);
        m.acc=control;
        assert(iskra_functional_step(&m)==ISKRA_F_STEP);
        assert(!m.acc && m.ram[0]==0x98);
        for (unsigned i=1;i<count;++i) assert(m.ram[i]==0x99);
        if (off) assert(m.ram[count]==0x45);
      }

  /* 10 - 01 borrows from the tens digit only. РгО2 copies ω1 to ω2. */
  for (unsigned sel=0;sel<2;++sel) {
    uint8_t rom[16384] = {0x36};
    iskra_functional m;
    iskra_functional_init(&m, rom, NULL);
    m.acc=7 | (sel<<3);
    m.ram[0]=0x10;
    m.ram[sel?15:23]=1;
    assert(iskra_functional_step(&m)==ISKRA_F_STEP);
    assert(m.ram[0]==9 && !m.w1 && m.w2==sel);
  }
}

static void display(void) {
  iskra_screen s;
  iskra_screen_init(&s);
  assert(s.width==64 && s.height==16 && !s.x && !s.y);
  uint8_t pixels[ISKRA_RASTER_BYTES];
  static const uint8_t yu[] = {23,21,21,29,21,21,23};
  for (unsigned code=0; code<128; ++code) {
    iskra_screen a, b;
    iskra_screen_init(&a);
    iskra_screen_init(&b);
    iskra_screen_write(&a, code);
    iskra_screen_write(&b, code+128);
    assert(a.width==b.width && a.height==b.height && a.bells==b.bells);
    assert(a.x==b.x && a.y==b.y && !memcmp(a.cells,b.cells,sizeof a.cells));
    for (unsigned line=0; line<12; ++line)
      assert(iskra_bosgi_dots(code,line)==iskra_bosgi_dots(code+128,line));
  }
  iskra_screen_write(&s, 0xe0);
  iskra_screen_write(&s, 0xff);
  iskra_screen_render(&s, 1, pixels);
  for (unsigned i=0; i<7; ++i) {
    assert(pixels[64*(i+2)]==yu[i]);
    assert(!pixels[64*(i+2)+1]);
  }
  assert(pixels[64*10+2]==31);
  iskra_screen_render(&s, 0, pixels);
  assert(!pixels[64*10+2]);
  iskra_screen_write(&s, 14);
  for (int i=0; i<256; ++i) iskra_screen_write(&s, 'A'+i/32);
  assert(s.x==32 && s.y==7);
  iskra_screen_write(&s, 10);
  assert(s.cells[0][0]=='B' && s.cells[6][31]=='H' && s.cells[7][0]==' ');
  iskra_screen_write(&s, 8);
  iskra_screen_write(&s, 'X');
  assert(s.cells[6][31]=='X' && s.y==6 && s.x==32);
  iskra_screen_write(&s, 10);
  iskra_screen_write(&s, 12);
  iskra_screen_write(&s, 9);
  assert(s.y==6 && s.x==1);
  iskra_screen_write(&s, 3);
  assert(!s.y && !s.x && s.cells[6][31]==' ' && s.width==32);
  iskra_screen_write(&s, 15);
  assert(s.width==64 && s.height==16);
}

static unsigned bus(iskra_functional *m, unsigned cmd, unsigned data) {
  m->pc = 0;
  m->acc = cmd;
  m->output = data;
  assert(iskra_functional_step(m) == ISKRA_F_STEP);
  return m->acc;
}

static void printer(void) {
  uint8_t rom[16384] = {0x29};
  iskra_functional m;
  iskra_functional_init(&m, rom, NULL);
  assert(!bus(&m, 0, 12) && !m.w1);
  m.printer = true;
  assert(bus(&m, 0, 12) == 2 && m.w1);
  assert(bus(&m, 4, 0) == 2);

  iskra_daro d = {.reset_polls=2, .byte_polls=1};
  m.daro = &d;
  assert(bus(&m, 1, 0) == 1);
  assert(bus(&m, 4, 0) == 1);
  assert(bus(&m, 0, 5) == 2 && bus(&m, 0, 12) == 2);
  assert(bus(&m, 4, 0) == 1 && bus(&m, 4, 0) == 2);
  for (unsigned cmd=8; cmd<=10; ++cmd) {
    m.pc = 0;
    m.acc = cmd;
    m.output = 'A';
    assert(iskra_functional_step(&m) == ISKRA_F_PRINT);
    assert(m.w1 && m.acc == 1 && m.output == 'A');
    assert(bus(&m, cmd, 'B') == 1); /* occupied, no second byte */
    assert(bus(&m, 4, 0) == 1 && bus(&m, 4, 0) == 2);
  }
  d.paper_out = true;
  assert(bus(&m, 4, 0) == 0 && m.w1);
  assert(bus(&m, 10, 'A') == 0 && m.w1);
  m.printer = false;
  assert(!bus(&m, 0, 12) && !m.w1);
}

static void acquisition(void) {
  uint8_t rom[16384] = {0x29};
  iskra_functional m;
  iskra_functional_init(&m, rom, NULL);
  assert(!bus(&m, 0, 32) && !m.w1);
  iskra_adc a = {0};
  m.adc = &a;
  assert(bus(&m, 0, 32) == 2);
  assert(!bus(&m, 12, 0) && m.w1);
  for (unsigned c = 0; c < 2; ++c) {
    assert(bus(&m, 11, 32+c) == 2);
    assert(bus(&m, 0, 32) == 2);
    for (unsigned i = 0; i < 512; ++i) {
      a.bytes[c][i] = (uint8_t)(i+c);
      assert(bus(&m, i%2 ? 14 : 12, 0) == 2);
      assert(m.input == (uint8_t)(i+c));
    }
    assert(!bus(&m, 12, 0) && m.w1);
  }
  assert(bus(&m, 11, 32) == 2 && bus(&m, 12, 0) == 2 && m.input == 0);
  assert(!bus(&m, 11, 34) && !bus(&m, 14, 0));
}

static void observations(void) {
  uint8_t rom[16384] = {0xf8,0x58,0x35,0x30,0x10,0x41};
  iskra_functional m;
  iskra_observation o;
  iskra_functional_init(&m,rom,NULL);
  m.observe=&o;
  m.page=20;
  m.ram[24]=0x42;
  assert(iskra_functional_step(&m)==ISKRA_F_STEP && o.count==3);
  assert(o.access[1].address==24 && o.access[1].kind==ISKRA_RAM_READ);
  assert(!o.access[2].present && o.access[2].address==0x1442);
  assert(iskra_functional_step(&m)==ISKRA_F_STEP && o.count==2);
  assert(o.access[1].address==0x42 && o.access[1].value==255);
  assert(iskra_functional_step(&m)==ISKRA_F_STEP && o.count==25);
  assert(o.access[24].address==7 && o.access[24].kind==ISKRA_RAM_WRITE);
  assert(iskra_functional_step(&m)==ISKRA_F_STEP && o.count==3);
  assert(o.access[1].kind==ISKRA_FETCH_ARG && o.access[2].kind==ISKRA_LOOKUP);
}

static void p12_test(void) {
  uint8_t rom[16384]={0x29}, bytes[300]={0};
  iskra_functional m;
  iskra_functional_init(&m,rom,NULL);
  iskra_p12 p={.byte_polls=1,.rewind_polls=1};
  iskra_tape t={.data=bytes,.capacity=sizeof bytes,.p12=&p};
  m.tape=&t;
  assert(bus(&m,0,8)==2 && bus(&m,11,4)==2);
  /* Do not stop or rewind at the TAP zone size. */
  for (unsigned i=0;i<sizeof bytes;i++) {
    assert(bus(&m,i ? 9 : 8,i)==1);
    assert(bus(&m,4,0)==1 && t.length==i);
    assert(bus(&m,4,0)==2 && t.length==i+1 && bytes[i]==(uint8_t)i);
  }
  assert(bus(&m,11,0)==2 && !t.writing);
  assert(bus(&m,11,15)==2);
  assert(bus(&m,15,0)==2 && m.input==9 && t.position==sizeof bytes);
  assert(bus(&m,15,0)==2 && m.input==3 && !t.position);
  assert(bus(&m,11,12)==2 && bus(&m,12,0)==1);
  assert(bus(&m,4,0)==1 && bus(&m,4,0)==2 && !t.position);
  for (unsigned i=0;i<sizeof bytes;i++) {
    assert(bus(&m,13,0)==1);
    assert(bus(&m,15,0)==2 && m.input==9);
    assert(bus(&m,4,0)==1 && t.position==i);
    assert(bus(&m,4,0)==2 && m.input==bytes[i] && t.position==i+1);
    assert(bus(&m,4,0)==2 && m.input==bytes[i] && t.position==i+1);
  }
  assert(bus(&m,11,8)==2 && !t.reading);
  p=(iskra_p12){.protected_media=true,.bad_frame=2};
  t.position=0;
  assert(bus(&m,15,0)==2 && m.input==17);
  assert(bus(&m,11,4)==2 && !t.writing);
  assert(bus(&m,11,12)==2 && bus(&m,12,0)==1 && bus(&m,4,0)==2);
  assert(bus(&m,13,0)==1 && bus(&m,4,0)==3 && !t.position);
  p=(iskra_p12){.bad_frame=1};
  assert(bus(&m,12,0)==1 && bus(&m,4,0)==3 && !t.position);
  p=(iskra_p12){.loss_at=1,.disconnect_after=2};
  assert(bus(&m,13,0)==1);
  assert(bus(&m,15,0)==2 && m.w1 && !m.input);
  assert(bus(&m,4,0)==0 && !m.w1 && !t.position);
}

static void cassette_test(void) {
  uint8_t bytes[256]={0}, input=0;
  iskra_transport d={0};
  iskra_tape t={.data=bytes,.capacity=256,.drive=&d};
  assert(!iskra_tape_command(&t,8,7,&input));
  d.inserted=true;
  assert(iskra_transport_move(&d,ISKRA_REVERSE,0));
  iskra_transport_advance(&d,39999);
  assert(!iskra_transport_ready(&d));
  iskra_transport_advance(&d,1);
  assert(iskra_transport_ready(&d));
  assert(iskra_transport_move(&d,ISKRA_STOP,0));
  iskra_transport_advance(&d,20000);
  d.protected_media=true;
  assert(!iskra_tape_command(&t,8,7,&input));
  d.protected_media=false;
  assert(iskra_tape_command(&t,8,7,&input)==2);
  assert(iskra_tape_command(&t,1,0,&input)==2 && !t.length && !bytes[0]);
  uint64_t before=d.elapsed_us;
  for(unsigned i=0;i<256;i++) assert(iskra_tape_command(&t,i ? 9 : 8,i,&input)==2);
  assert(d.elapsed_us-before==1340500 && iskra_tape_eot(&t));
  assert(!iskra_tape_command(&t,12,0,&input));
  assert(iskra_tape_command(&t,11,15,&input)==2 && iskra_tape_bot(&t));
  assert(iskra_tape_command(&t,12,0,&input)==2);
  for(unsigned i=0;i<256;i++) assert(iskra_tape_command(&t,13,0,&input)==2 && input==i);
  assert(iskra_tape_command(&t,11,14,&input)==2 && iskra_tape_eot(&t));
  for(unsigned i=0;i<1024;i++) {
    iskra_crb_format fmt={i&256,i&512};
    uint8_t cells[10], byte;
    iskra_crb_encode(fmt,i,cells);
    assert(iskra_crb_decode(fmt,cells,&byte) && byte==(i&255));
    for(unsigned k=0;k<10;k++) {
      cells[k]^=3;
      assert(!iskra_crb_decode(fmt,cells,&byte));
      cells[k]^=3;
    }
  }
}

/* Values on either side of the raw carry boundary. Branch consumes W2
 * even if W1 is also set. No other instruction should be needed. */
static void logical_carry(void) {
  uint8_t rom[16384]={0,0x80,0x2e,0x20};
  iskra_functional m;
  iskra_functional_init(&m,rom,NULL);
  const uint8_t vectors[][4]={
    {0x20,0x7f,0x80,0},{0x20,0x80,0x80,1},{0x20,0x81,0x80,1},
    {0x21,0xff,0xff,0},{0x21,0x80,0x00,1},{0x21,0x7f,0x00,0},
    {0x22,0xff,0xff,0},{0x22,0,0,0}
  };
  for(unsigned i=0;i<sizeof vectors/sizeof vectors[0];++i) {
    const uint8_t *v=vectors[i];
    rom[0]=v[0]; rom[1]=v[2];
    m.pc=0; m.acc=v[1]; m.w2=!v[3];
    assert(iskra_functional_step(&m)==ISKRA_F_STEP);
    assert(m.w2==v[3] && m.w1==!m.acc);
    assert(iskra_functional_step(&m)==ISKRA_F_STEP);
    assert(m.pc==(v[3]?0x20:4));
  }
}

static void continuous_clock(void) {
  uint8_t rom[16384] = {0x29, 0x28, 0x28, 0x29, 0x35, 0x36, 0x29, 0x29, 0x32};
  iskra_functional m;
  iskra_functional_init(&m, rom, NULL);
  m.device = 1;
  m.keys.selected = m.keys.armed = m.keys.irq_enable = true;
  m.acc = 4;
  assert(iskra_functional_step(&m) == ISKRA_F_WAIT && !m.ticks && !m.pc);
  assert(iskra_run_until(&m, 1) == ISKRA_F_LIMIT);
  assert(m.ticks == 16 && m.acc == 1 && m.keys.armed && m.pc == 1);
  assert(iskra_run_until(&m, 29) == ISKRA_F_LIMIT && !m.w2);
  assert(iskra_tap(&m, 0x86) && !iskra_tap(&m, 4));
  assert(iskra_run_until(&m, 42) == ISKRA_F_LIMIT && m.w2);
  m.acc = 4;
  assert(iskra_run_until(&m, 58) == ISKRA_F_LIMIT && m.input == 0x86);
  m.acc = 7;
  assert(iskra_run_until(&m, 121) == ISKRA_F_LIMIT && m.pc == 5);
  assert(iskra_run_until(&m, 621) == ISKRA_F_LIMIT && m.pc == 6);
  m.keys.selected = false;
  m.device = 5;
  m.acc = 9;
  assert(iskra_run_until(&m, 687) == ISKRA_F_DISPLAY && m.ticks == 637);
  m.device = 63;
  m.acc = 4;
  assert(iskra_run_until(&m, 687) == ISKRA_F_LIMIT && !m.w1);
  assert(iskra_run_until(&m, 700) == ISKRA_F_OPCODE && m.ticks == 687);
}

static void card_test(void) {
  uint8_t rom[16384]={0x31,0,7};
  iskra_functional m;
  iskra_functional_init(&m,rom,NULL);
  iskra_unharvard card={0};
  m.card=&card;
  assert(!iskra_program_present(&m,8192));
  unsigned tokens[]={0xf1,0xf2,0xa7,0xb0,0xc0,0x83,0x92,0x8a,0x92,0xf5,0x8b,0x93,0xf3};
  for (unsigned i=0;i<sizeof tokens/sizeof *tokens;i++) {
    assert(iskra_unharvard_call(&card,0x700));
    assert(iskra_unharvard_call(&card,0x700+tokens[i]));
    if (tokens[i]==0xf5) assert(card.response==42);
  }
  assert(iskra_functional_run(&m,4)==ISKRA_F_LIMIT);
  assert(m.pc==3 && !m.sp && m.acc==42 && !m.bank);
  assert(!m.ram[8] && !iskra_program_present(&m,12288));
  iskra_unharvard saved=card;
  card.bytes[8]=1;
  m.pc=0x2007;
  assert(iskra_functional_step(&m)==ISKRA_F_STEP && m.acc==43);
  card=saved;
  assert(iskra_program_byte(&m,0x2008)==42);
  /* Dz reaches the upper half, and the last byte is followed by the first. */
  unsigned upper[]={0xf1,0xf2,0xaf,0xbf,0xdf,0x85,0x9a,0x86,0x9b,0xf5,0xa0,0xb0,0xd0,0x87,0x9c,0xf3};
  for (unsigned i=0;i<sizeof upper/sizeof *upper;i++) {
    assert(iskra_unharvard_call(&card,0x700));
    assert(iskra_unharvard_call(&card,0x700+upper[i]));
    if (upper[i]==0xf5) assert(card.response==0xb6);
  }
  assert(iskra_program_byte(&m,0x3fff)==0xa5 && iskra_program_byte(&m,0x2000)==0xb6);
  assert(iskra_program_byte(&m,0x3000)==0xc7 && !iskra_program_present(&m,0x3001));
  card=saved;
  m.pc=0x2000;
  assert(iskra_functional_step(&m)==ISKRA_F_HOLE);
  iskra_functional_init(&m,rom,NULL);
  assert(!m.card);
}

int main(void) {
  card_test();
  continuous_clock();
  logical_carry();
  cassette_test();
  p12_test();
  observations();
  acquisition();
  printer();
  display();
  guarded_reads();
  decimal_call();
  decimal_fields();
  latched_store();
  return 0;
}
