/* Keeps lit places steady at night while QSSR is on.

   Adapted from "Keep night scenes steady with GTA's own exposure on 01.003.001" by Gaarasu,
   https://github.com/Clippy95/VI.QSSR/pull/35 (GPL-3.0). Gaarasu found where GTA keeps the two
   values, and that PSML follows an exposure slowly unless one byte in its context is cleared.
   Changed for this fork in January 2027: one function that can be placed anywhere beside FGNG,
   its words in its own page, the map call handed in by the host, and counters for payload.log.

   GTA stores the scene divided by its own brightness A, which moves a few percent per frame
   with a lamp in view. PSML multiplies the scene by an exposure and keeps its history that way,
   so the exposure has to be the A of the same frame, and at once. */
#include "qssr.h"
#include "night.h"
#define QS_GAME extern __attribute__((visibility("hidden")))
#define PART static inline __attribute__((always_inline))
QS_GAME struct qs_state qs;
QS_GAME uint32_t qs_light_index;
QS_GAME uintptr_t qs_light_buffers[2];
QS_GAME int qs_allocate(uint64_t bytes,uint64_t align,int kind,uint64_t *address);
QS_GAME int qs_free(uint64_t address,uint64_t bytes);

#if __STDC_HOSTED__
extern uintptr_t qs_night_context(void);
#endif
/* Once, with a new context. Without the page PSML measures the scene itself, as before. */
PART int night_setup(void) {
    int (*map)(void **,uint64_t,int,int,uint64_t,uint64_t)=(__typeof__(map))(uintptr_t)qs.night_page;
    uint64_t address;
    void *page=NULL;
    qs.night_page=0;
    if (!map || qs.report.bytes<=QS_FOLLOW_BYTE || ((const uint8_t *)qs.context)[QS_FOLLOW_BYTE]!=1) return 0;
    /* 12 and 0x33: memory that the CPU and the GPU both read and write */
    if (qs_allocate(QS_NIGHT_PAGE,QS_NIGHT_PAGE,12,&address)) return 0;
    if (map(&page,QS_NIGHT_PAGE,0x33,0,address,QS_NIGHT_PAGE) || !page) {
        qs_free(address,QS_NIGHT_PAGE);
        return 0;
    }
    for (unsigned i=0;i<QS_NIGHT_PAGE/8;i++) ((volatile uint64_t *)page)[i]=0;
    qs.night_page=(uintptr_t)page;
    return 1;
}
/* A and 1/A are the first two floats of a small buffer. The index names the one this frame is
   stored with. The other one is for the next frame. */
PART uintptr_t night_scene(void) {
    const uint32_t i=qs_light_index;
    const uintptr_t *b=i<2 ? (const uintptr_t *)qs_light_buffers[i] : NULL;
    if (!b) return 0;
    const uint32_t bytes=(((const uint16_t *)b)[6]&4095)*((const uint32_t *)b)[2];
    return bytes<16 || bytes>4096 || b[3]&3 || b[3]>>44 ? 0 : b[3];
}
/* The exposure GTA applies for the screen, a texture of one RGBA32F pixel. Unlike the other
   inputs this is not a handle but the texture itself. */
PART uintptr_t night_screen(uintptr_t p) {
    for (int i=0;i<2;i++) {
        if (p<0x10000 || p>>47 || p&7) return 0;
        p=((const uintptr_t *)p)[i ? 3 : 5];
    }
    if (p<0x10000 || p>>47 || p&3) return 0;
    const uint32_t *t=(const uint32_t *)p;
    if (((t[1]>>20)&511)!=77 || t[1]>>30 || t[2]&0x0fffffff || t[3]>>28!=9 || (t[3]>>20)&31) return 0;
    return (uintptr_t)(((uint64_t)(t[1]&255)<<32 | t[0])<<8);
}
/* 16 bytes on the GPU, with the packet GTA uses for its own copies */
PART void night_copy(volatile uintptr_t *cb,uintptr_t from,uintptr_t to) {
    volatile uint32_t *p=(volatile uint32_t *)cb[2];
    p[0]=0xc0055000; p[1]=0xe0302000;
    p[2]=(uint32_t)from; p[3]=(uint32_t)((uint64_t)from>>32);
    p[4]=(uint32_t)to; p[5]=(uint32_t)((uint64_t)to>>32);
    p[6]=0x40000010;
    cb[2]+=28;
}
/* The screen exposure of an earlier frame, or 0 if the GPU has not written it yet or it is not
   what we expect. Floats are compared as integers. */
PART uint32_t night_seen(const volatile struct qs_night_slot *s) {
    const uint32_t a=s->scene[0],b=s->scene[1],screen=s->screen[0];
    if (a-0x30000000u>=0x20000000u || a+b-0x7eea0000u>=23u<<16) return 0;  /* a*b is 1 */
    return screen-0x33800000u>0x12000000u ? 0 : screen;
}
/* Record the copies for this frame ahead of PSML. 1 = the history still fits. PSML also wants the
   scene near its final brightness, so pre is about 1/screen. It is part of the history's
   brightness as well: keep it within a factor of 2, then follow by 1/256 a frame, and start over
   beyond a factor of 8. */
PART int night_history(const uintptr_t *in) {
    enum { STOP=1<<23, STEP=STOP/178 };
    volatile struct qs_night_slot *slots=(volatile struct qs_night_slot *)(uintptr_t)qs.night_page;
    volatile struct qs_night_words *words=&slots->words;
    uintptr_t ctx;
#if __STDC_HOSTED__
    ctx=qs_night_context();
#else
    __asm__ volatile("movq %%fs:0,%0\n\tmovq -40(%0),%0" : "=r"(ctx) :: "memory");
#endif
    volatile uintptr_t *cb=(volatile uintptr_t *)(ctx+QS_AGC_COMMANDS);
    const uintptr_t scene=night_scene(),screen=night_screen(in[6]);
    const uint32_t n=qs.report.frames,was=words->lit;
    uint32_t seen=0;
    if (scene && screen && !(cb[2]&3) && cb[2]<=cb[3] && cb[3]-cb[2]>=0x1000+4*(uint64_t)(uint32_t)cb[6]) {
        volatile struct qs_night_slot *now=slots+n%QS_NIGHT_SLOTS;
        for (uint32_t k=1;k<8 && !seen;k++) seen=night_seen(slots+(n-k)%QS_NIGHT_SLOTS);
        for (int i=0;i<4;i++) now->scene[i]=now->screen[i]=0;
        night_copy(cb,scene,(uintptr_t)now->scene);
        night_copy(cb,screen,(uintptr_t)now->screen);
    }
    words->lit=seen!=0;
    if (!seen) return !was;
    const uint32_t want=0x7ef311c7u-seen;   /* close to 1/seen */
    const int32_t off=(int32_t)(want-words->pre);
    if (!was || off>3*STOP || off<-3*STOP) {
        words->pre=want;
        ++words->starts;
        return 0;
    }
    if (off>STOP) words->pre+=STEP;
    if (off<-STOP) words->pre-=STEP;
    return 1;
}
/* Give PSML this frame's exposure as it is. Otherwise leave its own measurement and the slow
   follower exactly as they were. */
PART void night_frame(struct qs_frame *f) {
    struct qs_night_slot *slots=(struct qs_night_slot *)(uintptr_t)qs.night_page,*now=slots+qs.report.frames%QS_NIGHT_SLOTS;
    volatile struct qs_night_words *words=&slots->words;
    const uint32_t lit=words->lit;
    ((volatile uint8_t *)qs.context)[QS_FOLLOW_BYTE]=!lit;
    if (!lit) return;
    const uint64_t at=(uintptr_t)now->scene;
    volatile uint32_t *pixel=now->pixel;
    pixel[0]=(uint32_t)(at>>8);
    pixel[1]=0x04d00000u | (uint32_t)(at>>40); /* 1x1 RGBA32F, as GTA describes its own */
    pixel[2]=0;
    pixel[3]=0x90000fac;
    for (int i=4;i<8;i++) pixel[i]=0;
    f->texture[4]=now->pixel;
    f->constants[0]=words->pre;
    f->constants[14]&=~2u;
    ++words->used;
}
/* f: PSML is about to draw it. in: the scene inputs, before that. Neither: the start. */
__attribute__((section(".entry"))) int qs_night(const uintptr_t *in,struct qs_frame *f) {
    if (f) night_frame(f);
    else if (in) return night_history(in);
    else if (!night_setup()) qs.night=NULL;
    return 1;
}
