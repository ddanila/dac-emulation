/* A single in-process teacher station. Bytes travel through D11, including
 * the loader, with timing set by the guest's D57. No guest-memory shortcuts.
 * Protocol reference: ddanila/8080-cosim host/src at c5f8f766. */
typedef struct {
  uint8_t input[262], output[10244];
  unsigned used, pos, end, frame, waiting, probe;
  unsigned long reply_at;
} teacher_state;

typedef struct teacher {
  /* Immutable media is kept outside the snapshot. */
  teacher_state wire;
  uint8_t system[10240], volume[409600];
  unsigned size, fast, mounted;
} teacher;

static unsigned wire_xor(const uint8_t *p, unsigned n) {
  unsigned x = 0;
  while (n--) x ^= *p++;
  return x;
}

static uint16_t wire_crc(const uint8_t *p, unsigned n) {
  uint16_t crc = 0;
  while (n--) {
    crc ^= *p++;
    for (int i=0; i<8; ++i) crc = (crc>>1) ^ ((crc&1) ? 0xa001 : 0);
  }
  return crc;
}

static int teacher_load(teacher **host, unsigned slot, const uint8_t *p, size_t n) {
  if (slot == 2) {
    if (!*host || n != sizeof((*host)->volume)) return -EINVAL;
    memcpy((*host)->volume,p,n);
    (*host)->mounted = 1;
    return 0;
  }
  int fast = n >= 136 && !memcmp(p+3,"JF16",4);
  if (fast) {
    if (n > 10240 || memcmp(p+128,"ZG",2) || n != 136u + p[132]*256u + p[133] ||
        wire_crc(p+136,n-136) != p[134]*256u + p[135]) return -EINVAL;
  } else if (n != 10240) return -EINVAL;
  teacher *h = calloc(1,sizeof(*h));
  if (!h) return -ENOMEM;
  memcpy(h->system,p,n);
  h->size=n;
  h->fast=fast;
  free(*host);
  *host=h;
  return 0;
}

static void janet(teacher_state *w, uint8_t dest, uint8_t control,
                  const uint8_t *data, unsigned count) {
  uint8_t *p=w->output+w->end;
  p[0]=p[1]=0xe4;
  p[2]=dest; p[3]=2; p[4]=control;
  if (count) { p[5]=count; memcpy(p+6,data,count); }
  unsigned len=count ? count+6 : 5;
  p[len]=wire_xor(p,len);
  w->end+=len+1;
}

static void janet_transfer(teacher *h) {
  /* First send a 0100h relocator, then the 52 system records from the
   * archive. Each record occupies three Janet fragments (56/63/9). */
  static const uint8_t loader[128]={
    0x21,0x80,1,0x11,0,0xb4,1,0,0x1a,0x7e,0x12,0x23,0x13,0x0b,
    0x78,0xb1,0xc2,9,1,0xc3,0,0xca
  };
  teacher_state *w=&h->wire;
  unsigned i=w->frame++;
  if (i) janet(w,0,0,NULL,0);
  if (i==0 || i==160) {
    uint8_t marker[8]={3,i?6:5,0,0,1};
    janet(w,1,7,marker,8);
  } else if (i<=159) {
    unsigned record=(i-1)/3, frag=(i-1)%3, addr=0x100+128*record;
    const uint8_t *src=record ? h->system+512+128*(record-1) : loader;
    uint8_t data[64]={2,2,0,addr&255,addr>>8};
    if (!frag) memcpy(data+8,src,56);
    else {
      data[0]=frag==1?4:9;
      memcpy(data+1,src+(frag==1?56:119),frag==1?63:9);
    }
    janet(w,1,7,data,frag==2?10:64);
  } else {
    uint8_t execute[]={3,15};
    janet(w,1,7,execute,2);
    janet(w,0,0,NULL,0);
  }
}

static void stock_request(teacher *h) {
  teacher_state *w=&h->wire;
  uint8_t *p=w->input;
  if (p[3]!=1 || (p[2]!=2 && p[2]!=0)) return;
  if ((p[4]&12)==4 && p[5]>=2 && p[6]==3 && p[7]==4) {
    w->frame=0; w->waiting=1;
    janet(w,1,8,NULL,0);
  } else if (p[4]==12 || (!p[2] && !p[4])) {
    if (w->waiting) { w->waiting=0; janet_transfer(h); }
    else if (!w->frame && p[4]==12) janet(w,1,12,NULL,0);
  } else if (p[4]==8 && w->frame && w->frame<=161) {
    if (w->frame==161 || (w->frame>1 && w->frame%3==1)) janet_transfer(h);
    else w->waiting=1;
  } else if (p[4]==9 && w->frame && w->frame<=161) {
    --w->frame;
    janet_transfer(h);
  }
}

static void netdisk(teacher *h) {
  teacher_state *w=&h->wire;
  uint8_t *p=w->input, *q=w->output;
  unsigned op=p[2], track=p[5]+256u*p[6], sector=p[7], n=4;
  q[0]='D'; q[1]='J'; q[2]=p[3]; q[3]=1;
  if (op==0x14 || op==0x15) {
    /* V3 raw record descriptors, up to 8 in CP/M skew order. Reject writes. */
    q[4]=0; n=5;
    if (op==0x14 && !p[4] && track<80 && sector && sector<=40) {
      q[3]=0;
      for (; q[4]<8 && track<80; ++q[4]) {
        q[n++]=track; q[n++]=0; q[n++]=sector; q[n++]=0;
        memcpy(q+n,h->volume+128*(track*40+sector-1),128);
        n+=128;
        if (sector==40) { sector=1; ++track; }
        else if (sector==36) sector=5;
        else sector+=sector%4 ? 1 : 5;
      }
    }
    uint16_t crc=wire_crc(q,n);
    q[n++]=crc>>8; q[n++]=crc&255;
  } else {
    if (op==0x26) {
      q[3]=0; q[n++]=3; q[n++]=8; q[n++]=12; q[n++]=1;
    } else if (op==0x24 || op==0x25 || op==0x27) q[3]=0;
    else if ((op==0x11 || op==0x13) && !p[4] && track<80 && sector && sector<=40) {
      q[3]=0;
      memcpy(q+n,h->volume+128*(track*40+sector-1),128);
      n+=128;
    }
    q[n]=wire_xor(q,n); ++n;
  }
  w->end=n;
}

static int teacher_tx(void *user, uint8_t b) {
  dac_session *s=user;
  juku *j=s->j;
  teacher *h=s->host;
  teacher_state *w=&h->wire;
  uint8_t *p=w->input;
  if (w->pos<w->end && !(w->frame==162 && !w->probe && b=='J')) return 1;
  w->pos=w->end=0;
  w->reply_at=j->cpu.cyc+2*j->usart.byte_cycles;
  if (h->fast && w->probe && b==0xc6 && !w->used) {
    unsigned size=h->size-136;
    memcpy(w->output,h->system+132,2);
    memcpy(w->output+2,h->system+136,size);
    memcpy(w->output+2+size,h->system+134,2);
    w->end=size+4; w->probe=0;
    return 1;
  }
  int streaming=h->fast || w->frame==162;
  if (!w->used && b!=(streaming?'J':0xe4)) return 1;
  p[w->used++]=b;
  if (w->used<2) return 1;
  unsigned len;
  if (streaming) {
    if (w->used<3) return 1;
    len=p[1]!='D'?5:(p[2]==0x15 || p[2]==0x12)?137:9;
  } else {
    if (p[1]!=0xe4) { w->used=0; return 1; }
    if (w->used<6) return 1;
    len=(p[4]&12)==4 ? p[5]+7u : 6u;
  }
  if (w->used<len) return 1;
  w->used=0;
  if (wire_xor(p,len)) return 1;
  if (!streaming) stock_request(h);
  else if (p[1]=='R' && p[2]==16 && p[3]==1) {
    w->probe=1;
    memcpy(w->output,"JZ",2); w->end=2;
  } else if (p[1]=='D') { w->probe=1; netdisk(h); if (!h->fast) w->reply_at=j->cpu.cyc+12000; }
  return 1;
}

static int teacher_rx(void *user, void *dest, size_t capacity) {
  dac_session *s=user;
  teacher_state *w=&s->host->wire;
  /* Repeat NR after Janet until the resident BIOS begins disk service. */
  if (w->frame==162 && !w->probe && w->pos==w->end && s->j->usart.command==0x34) {
    memcpy(w->output,"NR",2);
    w->pos=0; w->end=2;
  }
  if (!capacity || w->pos>=w->end || s->j->cpu.cyc-w->reply_at>ULONG_MAX/2) return 0;
  *(uint8_t *)dest=w->output[w->pos++];
  return 1;
}

static void teacher_attach(dac_session *s) {
  s->j->hooks.user=s;
  s->j->hooks.serial_read=teacher_rx;
  s->j->hooks.serial_write=teacher_tx;
}
