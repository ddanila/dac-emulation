#include "machines/iskra1256/machine.h"
#include "machines/iskra1256/alu.h"
#include "machines/iskra1256/ram.h"
#include <assert.h>

static uint8_t rom[ISKRA_ROM_SIZE];

static void memory_test(iskra_machine *m) {
  iskra_memory_bus *bus = &m->state.memory;
  assert(iskra_p2_load(&m->state.p2, ISKRA_FROM_M4, ISKRA_KEEP,
                       (iskra_byte){0xfb,0xff}, (iskra_word){0}));
  assert(iskra_p2_load(&m->state.p2, ISKRA_KEEP, ISKRA_FROM_MP,
                       (iskra_byte){0}, (iskra_word){0x80cc,0xf0ff}));
  assert(!iskra_p2_load(&m->state.p2, ISKRA_FROM_MP, (iskra_p2_source)3,
                        (iskra_byte){0}, (iskra_word){0}));
  iskra_word raw = iskra_p2_output(m->state.p2);
  assert(raw.data==0x80fb && raw.known==0xf0ff);
  iskra_memory_request req = {.address=0x420, .wide=true, .write=true,
                              .data={0x0180,0xffff}};
  assert(!iskra_memory_begin(bus,(iskra_memory_request){.address=2048}));
  assert(iskra_memory_begin(bus,req));
  assert(!iskra_memory_release(bus) && !iskra_memory_begin(bus,req));
  assert(iskra_machine_tick(m)==ISKRA_MEMORY_WAIT && m->state.edges==0);
  iskra_state pending = iskra_machine_save(m);
  assert(iskra_memory_answer(bus,&m->state.ram));
  assert(!iskra_memory_answer(bus,&m->state.ram));
  assert(m->state.ram.cells[1][128].data==0x8001);
  assert(iskra_machine_load(m,&pending));
  assert(!m->state.ram.cells[1][128].known);
  assert(iskra_memory_answer(bus,&m->state.ram) && iskra_memory_release(bus));
  req.upper=true;
  req.wide=false;
  req.data=(iskra_word){0x47,0xff};
  assert(iskra_memory_begin(bus,req) && iskra_memory_answer(bus,&m->state.ram));
  iskra_machine_reset(m,true);
  assert(!bus->pending);
  iskra_machine_reset(m,false);
  req.wide=true;
  req.write=false;
  assert(iskra_memory_begin(bus,req) && iskra_memory_answer(bus,&m->state.ram));
  assert(bus->response.known==0xffff && bus->response.data==0x4780);
  iskra_machine_power(m);
  assert(!m->state.ram.cells[1][128].known);
}

static void datapath_test(void) {
  iskra_registers r = {.rgcm={0xfe,255}, .w0=ISKRA_HIGH};
  iskra_byte unknown = {0};
  iskra_datapath bus = iskra_p3(r, 0x3d, 0, (iskra_byte){1,255}, unknown);
  assert(bus.f.value==255 && bus.equal==ISKRA_HIGH);
  iskra_p3_write(&r,bus,false,true,true);
  assert(r.rgcm.value==0xfe && r.w1==ISKRA_HIGH && r.w2==ISKRA_HIGH);
  assert(iskra_p4_condition(r,0x2d)==ISKRA_HIGH);
  bus = iskra_p3(r, 0x3d, 0, (iskra_byte){2,255}, unknown);
  iskra_p3_write(&r,bus,true,true,true);
  assert(!r.rgcm.value && r.w1==ISKRA_LOW && r.w2==ISKRA_LOW);
  assert(iskra_p4_condition(r,0x2c)==ISKRA_HIGH);
  bus = iskra_p3((iskra_registers){0},0x3d,0,unknown,unknown);
  assert(!bus.f.known && !bus.c8_n && !bus.equal);
  /* A masked-off bit must not become a known zero on the shift path. */
  iskra_route route = iskra_route_bus(0x1ff ^ ISKRA_SHIFT_N, (iskra_sources){0});
  assert(route.p3_select==3);
}

static void cpu_memory_test(iskra_machine *m) {
  m->profile.strict_data = true;
  rom[0]=0x25; rom[1]=0x20;
  rom[2]=0x24; rom[3]=0x20;
  for (int bank=0; bank<2; ++bank) {
    for (int lane=0; lane<3; ++lane) {
      iskra_machine_power(m);
      iskra_state *s = &m->state;
      s->regs.rgcm=(iskra_byte){0xa0,0xf7};
      s->p2.rso=(iskra_byte){0x41,255};
      assert(iskra_machine_run(m,30,ISKRA_ROM_SIZE)==ISKRA_NEED_MEMORY_CONTROL);
      assert(s->p2.rio.value==0xa0 && s->p2.rio.known==0xf7);
      s->amp_high_n=(iskra_byte){0xf7,255};
      s->wide_n=ISKRA_HIGH;
      assert(iskra_machine_tick(m)==ISKRA_NEED_MEMORY_CONTROL);
      s->upper_n=ISKRA_LOW;
      assert(iskra_machine_tick(m)==ISKRA_NEED_MEMORY_CONTROL); /* nonlocal */
      s->amp_high_n=(iskra_byte){255-bank*4,254};
      assert(iskra_machine_tick(m)==ISKRA_NEED_MEMORY_CONTROL);
      s->amp_high_n.known=255;
      s->upper_n=lane==2 ? ISKRA_X : lane ? ISKRA_LOW : ISKRA_HIGH;
      s->wide_n=lane==2 ? ISKRA_LOW : ISKRA_HIGH;
      s->memory_ready=false;
      assert(iskra_machine_tick(m)==ISKRA_PROGRESS && s->events==ISKRA_EV_CALL);
      assert(s->memory.request.address==bank*1024+32 && s->memory.request.write);
      iskra_state held=iskra_machine_save(m);
      s->amp_high_n.value ^= 4;
      assert(iskra_machine_tick(m)==ISKRA_MEMORY_WAIT && s->edges==held.edges);
      iskra_machine_reset(m,true);
      assert(!s->cpu_call && !s->memory.pending && !s->ram.cells[bank][128].known);
      assert(iskra_machine_load(m,&held));
      s->memory_ready=true;
      s->amp_high_n.value ^= 4;
      assert(iskra_machine_tick(m)==ISKRA_PROGRESS && s->events==ISKRA_EV_ANSWER);
      assert(s->ram.cells[bank][128].known==(lane==2 ? 0xffef : lane ? 0xef00 : 0xef));
      assert(!s->ram.cells[!bank][128].known);
      s->amp_high_n.value ^= 4;
      iskra_state answered=iskra_machine_save(m);
      for (int replay=0; replay<2; ++replay) {
        assert(iskra_machine_load(m,&answered));
        assert(iskra_machine_tick(m)==ISKRA_PROGRESS && s->events==ISKRA_EV_DROP_CALL);
        assert(s->call_withdrawn && s->memory.answered);
        iskra_state dropped=iskra_machine_save(m);
        dropped.memory.answered=false;
        assert(!iskra_machine_load(m,&dropped));
        dropped.memory.answered=true;
        iskra_machine_reset(m,true);
        assert(!s->call_withdrawn && iskra_machine_load(m,&dropped));
        assert(iskra_machine_tick(m)==ISKRA_PROGRESS && s->events==ISKRA_EV_RELEASE);
        s->p2=(iskra_p2_registers){0};
        assert(iskra_machine_run(m,40,ISKRA_ROM_SIZE)==ISKRA_NEED_READ_PATH);
        assert(!s->memory.pending && s->p2.rio.value==0xa0 && s->p2.rio.known==0xf7);
        assert(s->p2.rso.known==(lane==2 ? 255 : 0));
        if (lane==2) assert(s->p2.rso.value==0x41);
      }
    }
  }
}

static void rso_test(iskra_machine *m) {
  m->profile.strict_data=true;
  rom[0]=0x21; rom[1]=0; rom[2]=0x23;
  rom[5]=0x25; rom[6]=0x45; rom[7]=0x24; rom[8]=0x45;
  for (unsigned i=0; i<256; ++i) {
    rom[3]=i;
    rom[4]=i&1 ? 0x37 : 0x3f;
    iskra_machine_power(m);
    iskra_state *s=&m->state;
    assert(iskra_machine_run(m,100,ISKRA_ROM_SIZE)==ISKRA_NEED_MEMORY_CONTROL);
    iskra_memory_controls p=iskra_machine_memory_controls(s);
    assert(p.access && !p.call && !p.answer && p.write==ISKRA_HIGH && !p.wide_n);
    assert(p.drive==255 && p.address.amp_n.known==127 && p.address.upper_n==ISKRA_LOW);
    assert(s->p2.rso.known==255 && s->p2.rso.value==255-i);
    s->wide_n=ISKRA_HIGH;
    assert(iskra_machine_tick(m)==ISKRA_NEED_MEMORY_CONTROL);
    s->experiment.released_high=true;
    assert(iskra_machine_tick(m)==ISKRA_PROGRESS && s->memory.request.address==34);
    assert(iskra_machine_memory_controls(s).call);
    s->p2.rio=(iskra_byte){0};
    assert(iskra_machine_run(m,40,ISKRA_ROM_SIZE)==ISKRA_NEED_READ_PATH);
    assert(s->p2.rio.known==255 && s->p2.rio.value==255-i);
  }
  rom[2]=rom[3]=rom[4]=rom[5]=rom[6]=rom[7]=rom[8]=0;
}

static void short_address_test(iskra_machine *m) {
  for (int i=0; i<8; ++i) {
    rom[0]=0xf0+i;
    iskra_machine_power(m);
    m->profile.strict_data=true;
    m->state.amp_high_n=(iskra_byte){255,255};
    m->state.wide_n=m->state.upper_n=ISKRA_HIGH;
    assert(iskra_machine_run(m,6,ISKRA_ROM_SIZE)==ISKRA_BUDGET);
    assert(m->state.events==ISKRA_EV_AO && m->state.ao_n.known==15);
    assert(m->state.ao_n.value==(7-i));
    assert(iskra_machine_run(m,12,ISKRA_ROM_SIZE)==ISKRA_NEED_SHORT_ACCESS);
    iskra_memory_controls p=iskra_machine_memory_controls(&m->state);
    assert(p.access && !p.write && !p.wide_n && p.drive==255 && p.address.amp_n.known==7);
    assert(m->state.rso_enable==ISKRA_LOW);
    assert(m->state.events==ISKRA_EV_ACCESS_SET && !m->state.memory.pending);
    assert(iskra_machine_tick(m)==ISKRA_NEED_SHORT_ACCESS && m->state.edges==10);
  }
  rom[0]=0x25;
  rom[1]=0x45;
  iskra_machine_power(m);
  m->state.wide_n=ISKRA_HIGH;
  assert(iskra_machine_run(m,25,ISKRA_ROM_SIZE)==ISKRA_NEED_MEMORY_CONTROL);
  /* Isolate the high address drivers after checking the direct access. */
  assert(m->state.rso_enable==ISKRA_LOW);
  m->state.rso_enable=ISKRA_HIGH;
  m->state.p2.rso=(iskra_byte){0xf7,0x7f};
  assert(iskra_machine_tick(m)==ISKRA_NEED_MEMORY_CONTROL);
  m->state.p2.rso=(iskra_byte){0xef,255};
  assert(iskra_machine_tick(m)==ISKRA_NEED_MEMORY_CONTROL);
  m->state.p2.rso=(iskra_byte){0xf7,255};
  iskra_state ready=iskra_machine_save(m);
  assert(iskra_machine_tick(m)==ISKRA_PROGRESS);
  assert(m->state.memory.request.address==0x422 && m->state.memory.request.upper);
  assert(iskra_machine_load(m,&ready));
  m->state.upper_n=ISKRA_LOW;
  assert(iskra_machine_tick(m)==ISKRA_NEED_MEMORY_CONTROL);
  for (unsigned a=0; a<65536; ++a) {
    iskra_address_pins p=iskra_p2_direct_address((iskra_byte){~a,255},
                                                 (iskra_byte){~(a>>8),255});
    assert(p.amp_n.known==32767 && (p.amp_n.data^32767)==a/2);
    assert(p.upper_n==((a&1) ? ISKRA_LOW : ISKRA_HIGH));
  }
  iskra_address_pins p=iskra_p2_direct_address((iskra_byte){255,0xfe},(iskra_byte){255,0});
  assert(p.upper_n==ISKRA_X && p.amp_n.known==127 && p.amp_n.data==127);
}

static void electrical_test(void) {
  /* Pulls cannot override known or unknown enabled drivers. */
  iskra_word p=iskra_resolve_pins((iskra_word){0x03,0x05},0x07,0x2e,0x30);
  assert(p.known==0x1d && p.data==9);
  static uint8_t image[ISKRA_ROM_SIZE]={0xf0,0x58};
  iskra_machine trial,plain;
  iskra_profile profile={.strict_data=true};
  assert(iskra_machine_init(&plain,image,sizeof image,profile));
  assert(iskra_machine_run(&plain,20,ISKRA_ROM_SIZE)==ISKRA_NEED_SHORT_ACCESS);
  iskra_memory_controls pins=iskra_machine_memory_controls(&plain.state);
  assert(!pins.eligible && pins.resolved_n.known==(ISKRA_P2_PULLS|15));
  profile.experiment=(iskra_experiment){.local_cpu_byte=true,.released_high=true,
                                      .select5={240,240},.read=ISKRA_READ_PLUS};
  assert(iskra_machine_init(&trial,image,sizeof image,profile));
  assert(iskra_machine_run(&trial,10,ISKRA_ROM_SIZE)==ISKRA_BUDGET);
  assert(iskra_machine_memory_controls(&trial.state).eligible);
  iskra_state ready=iskra_machine_save(&trial);
  assert(!iskra_machine_load(&plain,&ready));
  trial.state.upper_n=ISKRA_HIGH;
  assert(!iskra_machine_memory_controls(&trial.state).eligible);
  assert(iskra_machine_tick(&trial)==ISKRA_NEED_SHORT_ACCESS);
  assert(iskra_machine_load(&trial,&ready));
  assert(iskra_machine_tick(&trial)==ISKRA_PROGRESS);
  assert(trial.state.memory.request.address==4 && !trial.state.memory.request.upper);
  assert(iskra_machine_run(&trial,3,ISKRA_ROM_SIZE)==ISKRA_BUDGET);
  iskra_state released=iskra_machine_save(&trial);
  for (int repeat=0;repeat<2;++repeat) {
    assert(iskra_machine_load(&trial,&released));
    assert(iskra_machine_tick(&trial)==ISKRA_PROGRESS && trial.state.events==ISKRA_EV_READ_ACC);
    assert(!trial.state.regs.rgcm.known && !trial.state.read_unrouted);
    assert(iskra_machine_tick(&trial)==ISKRA_PROGRESS && trial.state.events!=ISKRA_EV_READ_ACC);
  }
  profile.experiment.select5.known=255;
  assert(!iskra_machine_init(&trial,image,sizeof image,profile));
  image[0]=0x21; image[1]=0; image[2]=0x3f; image[3]=0x25; image[4]=0x45;
  profile.experiment=(iskra_experiment){.local_cpu_byte=true,.released_high=true};
  assert(iskra_machine_init(&trial,image,sizeof image,profile));
  trial.state.memory_ready=false;
  assert(iskra_machine_run(&trial,80,ISKRA_ROM_SIZE)==ISKRA_MEMORY_WAIT);
  iskra_machine_reset(&trial,true);
  assert(!trial.state.memory.pending && trial.state.p2.rio.known==255 &&
         trial.state.p2.rso.known==255);
  iskra_machine_reset(&trial,false);
  assert(trial.state.p2.rso.value==255 && trial.state.p2.rio.value==255);
  iskra_machine_power(&trial);
  assert(!trial.state.p2.rso.known && !trial.state.p2.rio.known);
}

static void control_test(iskra_machine *m) {
  for (int branch=0x2c; branch<=0x2f; ++branch) {
    for (int high=0; high<=1; ++high) {
      iskra_machine_power(m);
      m->state.regs.w1=m->state.regs.w2=high ? ISKRA_HIGH : ISKRA_LOW;
      rom[0]=branch;
      rom[1]=0x72;
      bool take=branch==0x2f || (branch==0x2c ? !high : high);
      assert(iskra_machine_run(m,25,take ? 0x72 : 2)==ISKRA_BREAK);
      assert(m->state.edges==24 && !m->state.seq.written);
    }
  }
  rom[0]=0x30;
  iskra_machine_power(m);
  assert(iskra_machine_run(m,30,ISKRA_ROM_SIZE)==ISKRA_NEED_M2);
  assert(m->state.edges==5);
  rom[0]=0x21;
  rom[1]=1;
  iskra_machine_power(m);
  m->profile.strict_data=true;
  assert(iskra_machine_run(m,14,ISKRA_ROM_SIZE)==ISKRA_BUDGET);
  assert(m->state.sampled && m->state.sample.m2.value==0xfe);
  assert(m->state.sample.f.known==0xfe && m->state.sample.f.value==0xfe);
  assert(!m->state.regs.rgcm.known);
  iskra_state before_write=iskra_machine_save(m);
  for (int replay=0; replay<2; ++replay) {
    assert(iskra_machine_load(m,&before_write));
    assert(iskra_machine_tick(m)==ISKRA_PROGRESS);
    assert(m->state.events==ISKRA_EV_WRITE);
    assert(m->state.regs.rgcm.known==0xfe && m->state.regs.w1==ISKRA_X);
  }
  assert(iskra_machine_run(m,20,2)==ISKRA_BREAK);
  /* Mask one register bit and let the following conditional choose its own AP. */
  rom[2]=0x2c;
  rom[3]=0x91;
  for (int bit=0; bit<2; ++bit) {
    iskra_machine_power(m);
    m->state.regs.rgcm=(iskra_byte){bit,1};
    assert(iskra_machine_run(m,49,bit ? 4 : 0x91)==ISKRA_BREAK);
    assert(m->state.regs.w1==(bit ? ISKRA_HIGH : ISKRA_LOW));
  }
  /* A known accumulator alone cannot establish the first PK source. */
  rom[0]=0x30;
  iskra_machine_power(m);
  m->state.regs.rgcm=(iskra_byte){0xa5,0xff};
  assert(iskra_machine_run(m,6,ISKRA_ROM_SIZE)==ISKRA_NEED_M2);
  assert(iskra_machine_observe(m).address==1);
  for (int op=0x24; op<=0x25; ++op) {
    rom[0]=op;
    rom[1]=0x45;
    iskra_machine_power(m);
    assert(iskra_machine_run(m,25,ISKRA_ROM_SIZE)==ISKRA_NEED_MEMORY_CONTROL);
    assert(m->state.ao_n.value==0xba && m->state.ao_n.known==255);
    assert(!m->state.memory.pending && (m->state.events & ISKRA_EV_ACCESS_SET));
    assert(iskra_machine_tick(m)==ISKRA_NEED_MEMORY_CONTROL && m->state.edges==22);
  }
  for (unsigned op=0x20; op<=0x23; ++op) {
    for (unsigned a=0; a<256; ++a) {
      iskra_machine_power(m);
      m->state.regs.rgcm=(iskra_byte){a,255};
      rom[0]=op;
      rom[1]=0x69;
      unsigned b=0x96;
      uint8_t expected[]={(uint8_t)~(a^b), a|b, a&b, a+b+1};
      assert(iskra_machine_run(m,15,ISKRA_ROM_SIZE)==ISKRA_BUDGET);
      assert(m->state.regs.rgcm.known==255 && m->state.regs.rgcm.value==expected[op-0x20]);
      assert(m->state.regs.w1==((op!=0x23 && expected[op-0x20]==255) ? ISKRA_HIGH : ISKRA_LOW));
      if (op==0x23) assert(m->state.regs.w2==(a+b+1>255 ? ISKRA_LOW : ISKRA_HIGH));
    }
  }
  m->profile.strict_data=false;
  iskra_machine_power(m);
}

static void flag_trials(void) {
  /* Write 1 to 66, SUBK 1 from zero, then ADD [66] and BW2. */
  static const uint8_t image[ISKRA_ROM_SIZE]={0x23,1,0x25,0x66,0x68,0x24,0x66,0x2e,0x10};
  iskra_machine m;
  iskra_profile p={.strict_data=true,.experiment={.writeback=true,.local_cpu_byte=true,
    .select4={252,252},.released_high=true,.read=ISKRA_READ_PLUS,.group_k=ISKRA_K_PRESET_PLUS}};
  for (int i=0;i<4;i++) {
    p.experiment.read_w=i&1;
    p.experiment.arithmetic_c4=i&2;
    assert(iskra_machine_init(&m,image,sizeof image,p));
    assert(iskra_machine_run(&m,200,7)==ISKRA_BREAK);
    assert(m.state.regs.rgcm.value==255);
    assert(m.state.regs.w1==(i==3 ? ISKRA_HIGH : ISKRA_LOW));
    assert(m.state.regs.w2==(i&1 ? ISKRA_HIGH : ISKRA_LOW));
    iskra_state saved=iskra_machine_save(&m);
    saved.experiment.read_w=!saved.experiment.read_w;
    assert(!iskra_machine_load(&m,&saved));
    assert(iskra_machine_run(&m,100,i&1 ? 16 : 9)==ISKRA_BREAK);
  }
  p.experiment.read=ISKRA_READ_IDLE;
  assert(!iskra_machine_init(&m,image,sizeof image,p));
}

static void writeback_test(void) {
  /* Store 0x41 in a short cell, decrement in place, store through the
   * pointer on page 2 and read back. Then probe an absent high page. */
  static const uint8_t image[ISKRA_ROM_SIZE]={
    0x23,0x41,0xf2,0xb2,0x58,0x23,2,0x3f,0x23,0x9a,0xfa,0xba,
    0x25,0x40,0x23,0x82,0x3f,0x23,0xbb,0xfa,0xba,0x24,0x40
  };
  iskra_machine m;
  iskra_profile p={.strict_data=true,.experiment={.writeback=true,.local_cpu_byte=true,
    .select4={252,252},.select5={240,240},.released_high=true,
    .read=ISKRA_READ_PLUS,.group_k=ISKRA_K_PRESET_PLUS}};
  assert(iskra_machine_init(&m,image,sizeof image,p));
  assert(iskra_machine_run(&m,500,12)==ISKRA_BREAK);
  assert(m.state.regs.rgcm.known==255 && m.state.regs.rgcm.value==0x65);
  assert(m.state.ao_n.value==0xbf && m.state.p2.rso.value==0xfd);
  assert(iskra_machine_run(&m,500,ISKRA_ROM_SIZE)==ISKRA_NEED_MEMORY_CONTROL);
  assert(m.state.seq.rgm==0xfa && !m.state.cpu_call);
  iskra_state saved=iskra_machine_save(&m);
  p.experiment.empty_expansion=true;
  assert(iskra_machine_init(&m,image,sizeof image,p));
  assert(!iskra_machine_load(&m,&saved));
  unsigned timeouts=0;
  for (int i=0;i<500;++i) {
    iskra_result result=iskra_machine_run(&m,1,23);
    if (result==ISKRA_BREAK) break;
    assert(result==ISKRA_BUDGET);
    if (m.state.events==ISKRA_EV_TIMEOUT) ++timeouts;
  }
  assert(iskra_machine_observe(&m).address==23 && timeouts==2);
  assert(m.state.regs.rgcm.known==255 && m.state.regs.rgcm.value==0x65);
  iskra_machine_power(&m);
  assert(iskra_machine_run(&m,500,11)==ISKRA_BREAK);
  assert(iskra_machine_run(&m,10,ISKRA_ROM_SIZE)==ISKRA_BUDGET);
  m.state.memory_ready=false;
  assert(iskra_machine_tick(&m)==ISKRA_PROGRESS && m.state.cpu_call);
  assert(iskra_machine_tick(&m)==ISKRA_MEMORY_WAIT);
  saved=iskra_machine_save(&m);
  for (int i=0;i<2;++i) {
    assert(iskra_machine_load(&m,&saved));
    m.state.memory_ready=true;
    assert(iskra_machine_run(&m,60,12)==ISKRA_BREAK && m.state.regs.rgcm.value==0x65);
  }
  p.experiment.local_cpu_byte=false;
  assert(!iskra_machine_init(&m,image,sizeof image,p));
}

static void constant_test(void) {
  static uint8_t image[ISKRA_ROM_SIZE];
  iskra_machine m;
  iskra_profile p = {.strict_data=true};
  image[0] = 0x58;
  assert(iskra_machine_init(&m,image,sizeof image,p));
  assert(iskra_machine_run(&m,12,ISKRA_ROM_SIZE)==ISKRA_NEED_BUS);
  iskra_state strict = iskra_machine_save(&m);
  p.experiment.group_k = ISKRA_K_PRESET_PLUS;
  assert(iskra_machine_init(&m,image,sizeof image,p));
  assert(!iskra_machine_load(&m,&strict));
  m.state.regs.rgcm = (iskra_byte){255,255};
  assert(iskra_machine_run(&m,6,ISKRA_ROM_SIZE)==ISKRA_BUDGET);
  assert(m.state.events & ISKRA_EV_K_BUS);
  assert(m.state.route.m1.known==3 && m.state.route.m1.value==3);
  assert(iskra_machine_tick(&m)==ISKRA_PROGRESS);
  assert((m.state.events & ISKRA_EV_WRITE) && m.state.regs.rgcm.known!=255);
  iskra_state partial = iskra_machine_save(&m);
  p.experiment.select4 = (iskra_byte){252,252};
  assert(iskra_machine_init(&m,image,sizeof image,p));
  assert(!iskra_machine_load(&m,&partial));
  for (unsigned i=0x50;i<0x58;++i) {
    image[0]=i;
    iskra_machine_power(&m);
    assert(iskra_machine_run(&m,12,ISKRA_ROM_SIZE)==ISKRA_NEED_BUS);
  }
  p.experiment.select4.known=255;
  assert(!iskra_machine_init(&m,image,sizeof image,p));
}

static void circuit_test(void) {
  static uint8_t valid[ISKRA_ROM_SIZE];
  static uint8_t code[ISKRA_ROM_SIZE] = {0x30, 0x21, 0xfe, [0x21fe]=0x29};
  iskra_machine m;
  assert(iskra_machine_init(&m,code,sizeof code,iskra_circuit_boot()));
  m.valid=valid;
  for (int i=0;i<3;i++) {
    assert(iskra_machine_run(&m,100,ISKRA_ROM_SIZE)==ISKRA_ROM_HOLE);
    assert(iskra_machine_observe(&m).address==i);
    valid[i]=1;
  }
  valid[0x21fe]=1;
  assert(iskra_machine_run(&m,100,ISKRA_ROM_SIZE)==ISKRA_IO_WAIT);
  iskra_state saved=iskra_machine_save(&m);
  assert(saved.io.pending && !iskra_machine_reply(&m,(iskra_reply){.status=16}));
  assert(iskra_machine_tick(&m)==ISKRA_IO_WAIT && m.state.edges==saved.edges);
  assert(iskra_machine_reply(&m,(iskra_reply){.status=-1}));
  assert(m.state.regs.w1==ISKRA_LOW && !iskra_machine_reply(&m,(iskra_reply){0}));
  assert(iskra_machine_load(&m,&saved));
  assert(iskra_machine_reply(&m,(iskra_reply){0}) && m.state.regs.w1==ISKRA_HIGH);
  saved.experiment.fields=false;
  assert(!iskra_machine_load(&m,&saved));
  for (unsigned i=0;i<4;i++) {
    iskra_memory_bus bus={0};
    iskra_memory_request w={.write=true,.wide=true,.data={0x1234,65535}};
    assert(iskra_memory_begin(&bus,w) && iskra_memory_answer(&bus,&m.state.ram));
    assert(iskra_memory_release(&bus));
    w.wide=false; w.upper=i>=2; w.field=1+i%2; w.data.data=255;
    assert(iskra_memory_begin(&bus,w) && iskra_memory_answer(&bus,&m.state.ram));
    assert(iskra_memory_release(&bus));
    assert(iskra_memory_begin(&bus,(iskra_memory_request){.wide=true}));
    assert(iskra_memory_answer(&bus,&m.state.ram));
    assert(bus.response.data==(0x1234|(15<<(4*i))) && bus.response.known==65535);
  }
}

static void library_test(void) {
  static uint8_t code[ISKRA_ROM_SIZE];
  iskra_profile p=iskra_circuit_boot();
  p.experiment.decimal=true;
  iskra_machine m;
  for (int sub=0;sub<2;sub++) for (int reg=0;reg<2;reg++)
  for (int a=0;a<10;a++) for (int b=0;b<10;b++) for (int extra=0;extra<2;extra++) {
    code[0]=sub ? 0x36 : 0x35;
    assert(iskra_machine_init(&m,code,sizeof code,p));
    m.state.regs.rgcm=(iskra_byte){255-(7+8*reg+128*extra),255};
    iskra_memory_bus bus={0};
    for (int src=0;src<2;src++) {
      iskra_memory_request w={.address=src ? (reg ? 7 : 11) : 0,.upper=src,
        .write=true,.data={src ? b : a,255}};
      assert(iskra_memory_begin(&bus,w) && iskra_memory_answer(&bus,&m.state.ram));
      assert(iskra_memory_release(&bus));
    }
    assert(iskra_machine_run(&m,100,1)==ISKRA_BREAK);
    int val=sub ? a-b-extra : a+b+extra;
    int dec=(val+100)%100;
    assert(iskra_memory_begin(&bus,(iskra_memory_request){0}));
    assert(iskra_memory_answer(&bus,&m.state.ram));
    assert(bus.response.data==16*(dec/10)+dec%10 && bus.response.known==255);
    assert(m.state.regs.w1==1+(sub ? val>=0 : val>=10));
    assert(m.state.regs.w2==1+(sub && val>=0));
  }
  assert(iskra_machine_init(&m,code,sizeof code,p));
  assert(iskra_machine_run(&m,100,1)==ISKRA_UNKNOWN_INPUT);
  /* A bad final source byte must not allow earlier destination writes. */
  iskra_machine_power(&m);
  for(unsigned i=0;i<12;i++) m.state.ram.cells[0][i]=(iskra_word){0,65535};
  m.state.ram.cells[0][8].data=128; /* logical 01 */
  m.state.ram.cells[0][11].data=0xff00;
  assert(iskra_machine_run(&m,500,1)==ISKRA_NEED_ALU);
  assert(!m.state.ram.cells[0][0].data && !m.state.bcd.phase);
  /* A restored transaction still checks its live RAM response. */
  iskra_machine_power(&m);
  m.state.memory_ready=false;
  for(unsigned i=0;i<12;i++) m.state.ram.cells[0][i]=(iskra_word){0,65535};
  assert(iskra_machine_run(&m,100,1)==ISKRA_MEMORY_WAIT);
  iskra_state saved=iskra_machine_save(&m);
  assert(saved.bcd.phase==1 && iskra_machine_load(&m,&saved));
  m.state.ram.cells[0][0].data=255;
  m.state.memory_ready=true;
  assert(iskra_machine_run(&m,100,1)==ISKRA_NEED_ALU);
  saved.experiment.decimal=false;
  assert(!iskra_machine_load(&m,&saved));
  /* Point R0 to offset 0, select page 10, write and read back 5A.
   * The same address in the base bank remains unknown. */
  static const uint8_t image[ISKRA_ROM_SIZE]={0xf0,0x23,0x10,0x3f,0x23,0x5a,0xf8,0xb8};
  for (int bank=0;bank<2;bank++) {
    p.experiment.expansion=bank;
    assert(iskra_machine_init(&m,image,sizeof image,p));
    assert(iskra_machine_run(&m,500,8)==ISKRA_BREAK);
    assert(m.state.regs.rgcm.value==(bank ? 0xa5 : 255));
    assert(!m.state.ram.cells[0][0].known);
  }
}

static void unlisted_test(void) {
  static uint8_t bytes[ISKRA_ROM_SIZE];
  static const uint8_t holes[]={0x2a,0x2b,0x32,0x34,0x3a,0x3c};
  iskra_machine m;
  iskra_profile p=iskra_circuit_boot();
  for(unsigned i=0;i<sizeof holes;i++) {
    bytes[0]=holes[i];
    assert(iskra_machine_init(&m,bytes,sizeof bytes,p));
    assert(iskra_machine_tick(&m)==ISKRA_UNLISTED && !m.state.edges);
  }
  iskra_state saved=iskra_machine_save(&m);
  p.experiment.probe_unlisted=true;
  bytes[0]=0x37;
  assert(iskra_machine_init(&m,bytes,sizeof bytes,p));
  assert(!iskra_machine_load(&m,&saved));
  assert(iskra_machine_run(&m,50,1)==ISKRA_BREAK && m.state.seq.rgm==0x37);
  bytes[0]=0x2a;
  iskra_machine_power(&m);
  assert(iskra_machine_run(&m,50,1)==ISKRA_NEED_BUS);
  saved=iskra_machine_save(&m);
  p.experiment.probe_common=true;
  assert(iskra_machine_init(&m,bytes,sizeof bytes,p));
  assert(!iskra_machine_load(&m,&saved));
  assert(iskra_machine_run(&m,50,1)==ISKRA_BREAK && m.state.seq.rgm==0x2a);
  p.experiment.probe_unlisted=false;
  assert(!iskra_machine_init(&m,bytes,sizeof bytes,p));
  p.experiment.probe_unlisted=true;
  p.strict_data=false;
  assert(!iskra_machine_init(&m,bytes,sizeof bytes,p));
  p.strict_data=true; p.experiment.retire=false;
  assert(!iskra_machine_init(&m,bytes,sizeof bytes,p));
}

int main(void) {
  unlisted_test();
  library_test();
  circuit_test();
  constant_test();
  flag_trials();
  writeback_test();
  /* Select 6 bias is a profile choice, including the unknown case. */
  {
    static const uint8_t trainer[ISKRA_ROM_SIZE]={0xc0,0x25,0x86,0x30,0x16,0x40};
    iskra_machine cpu;
    iskra_profile profile={.strict_data=true,.experiment={.writeback=true,.local_cpu_byte=true,
      .explicit_b=true,.select6={0xd0,0xf0},.released_high=true,
      .read=ISKRA_READ_PLUS,.group_k=ISKRA_K_PRESET_PLUS}};
    assert(iskra_machine_init(&cpu,trainer,sizeof trainer,profile));
    assert(iskra_machine_run(&cpu,100,1)==ISKRA_BREAK);
    assert(cpu.state.address_latch.value==0xdf && cpu.state.address_latch.known==255);
    iskra_state saved=iskra_machine_save(&cpu);
    profile.experiment.select6=(iskra_byte){0};
    assert(iskra_machine_init(&cpu,trainer,sizeof trainer,profile));
    assert(!iskra_machine_load(&cpu,&saved));
    assert(iskra_machine_run(&cpu,100,1)!=ISKRA_BREAK);
  }
  for (unsigned a = 0; a < 256; ++a) {
    for (unsigned b = 0; b < 256; ++b) {
      iskra_alu_output add = iskra_alu(a, b, 9, false, true);
      assert(add.f == (uint8_t)(a + b) && add.carry8_n == (a + b < 256));
      assert(add.carry4_n == ((a & 15) + (b & 15) < 16));
      iskra_alu_output sub = iskra_alu(a, b, 6, false, false);
      assert(sub.f == (uint8_t)(a - b) && sub.carry8_n == (a < b));
      assert(iskra_alu(a, b, 6, true, true).f == (a ^ b));
    }
  }
  iskra_ram ram = {0};
  iskra_word in = {0xabcd, 0xffff}, out;
  assert(iskra_ram_cycle(&ram, 1023, 2, 5, in, &out) && !out.known);
  assert(!iskra_ram_cycle(&ram, 1023, 0, 0, in, &out));
  assert(!iskra_ram_cycle(&ram, 1024, 2, 0, in, &out));
  assert(iskra_ram_cycle(&ram, 1023, 1, 15, in, &out) && !out.known);
  assert(iskra_ram_cycle(&ram, 1023, 2, 15, in, &out));
  assert(out.known == 0xf0f0 && out.data == 0xa0c0);
  iskra_machine m;
  iskra_profile p = {0};
  assert(!iskra_machine_init(&m, rom, sizeof rom - 1, p));
  assert(iskra_machine_init(&m, rom, sizeof rom, p));
  electrical_test();
  datapath_test();
  memory_test(&m);
  cpu_memory_test(&m);
  rso_test(&m);
  short_address_test(&m);
  control_test(&m);
  assert(iskra_machine_run(&m, 1, 0) == ISKRA_BREAK);
  m.state.ready = false;
  assert(iskra_machine_tick(&m) == ISKRA_ROM_WAIT && !m.state.edges);
  m.state.ready = true;
  assert(iskra_machine_contact(&m, ISKRA_RESET, true));
  assert(iskra_machine_tick(&m) == ISKRA_HELD_RESET);
  assert(iskra_machine_contact(&m, ISKRA_RESET, false));
  assert(iskra_machine_observe(&m).address == 0x100);
  rom[0x100] = 0x23;
  rom[0x101] = 0x3b;
  rom[0x102] = 0x25;
  assert(iskra_machine_run(&m, 25, 0x102) == ISKRA_BREAK);
  assert(m.state.edges == 24 && m.state.seq.rgm == 0x23);
  rom[0x104] = 0x2e;
  assert(iskra_machine_run(&m, 100, 0x104) == ISKRA_BREAK);
  assert(iskra_machine_run(&m, 100, ISKRA_ROM_SIZE) == ISKRA_NEED_CONDITION);
  uint64_t stopped = m.state.edges;
  assert(iskra_machine_tick(&m) == ISKRA_NEED_CONDITION && m.state.edges == stopped);

  /* Nested calls, page carry and return, including saved operand address. */
  rom[0] = 0x31;
  rom[1] = 0x03;
  rom[2] = 0x55;
  rom[0x2355] = 0x04;
  rom[0x2356] = 0x10;
  rom[0x2410] = 0x3b;
  rom[0x2357] = 0x3b;
  rom[3] = 0x33;
  iskra_machine_power(&m);
  assert(iskra_machine_run(&m, 100, 0x2410) == ISKRA_BREAK);
  assert(m.state.seq.sp == 2 && m.state.seq.stack[2] == 0x2356);
  iskra_state saved = iskra_machine_save(&m);
  for (int i = 0; i < 2; ++i) {
    assert(iskra_machine_run(&m, 100, 3) == ISKRA_BREAK);
    assert(m.state.seq.sp == 0 && !m.state.seq.usp);
    assert(iskra_machine_run(&m, 100, ISKRA_ROM_SIZE) == ISKRA_NEED_STACK);
    assert(iskra_machine_load(&m, &saved));
  }
  saved.seq.sp = 16;
  assert(!iskra_machine_load(&m, &saved));
  rom[0] = 0x2e;
  iskra_machine_power(&m);
  assert(iskra_machine_run(&m, 12, ISKRA_ROM_SIZE) == ISKRA_BUDGET);
  assert(iskra_machine_tick(&m) == ISKRA_NEED_CONDITION);
  iskra_profile modified=iskra_circuit_boot();
  modified.experiment.ram_exec=true;
  assert(iskra_machine_init(&m,rom,sizeof rom,modified));
  m.state.seq.page=32;
  m.state.seq.ap.low=0;
  m.state.program[8192]=0x23;
  m.state.program[8193]=42;
  assert(iskra_machine_run(&m,500,8194)==ISKRA_BREAK);
  assert(m.state.regs.rgcm.value==213);
  saved=iskra_machine_save(&m);
  iskra_machine_power(&m);
  assert(!m.state.program[8193]);
  assert(iskra_machine_load(&m,&saved) && m.state.program[8193]==42);
  return 0;
}
