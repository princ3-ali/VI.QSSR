/* CPU-side tests of the renderer lifecycle with a mock PSML implementation.
   Does not load a PRX, execute PS5 code or require either game. */
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "qssr/qssr_device.c"
#include "qssr/qssr_pm4_device.c"
#include "qssr/qssr_night_device.c"

struct qs_state qs;
uint32_t qs_output_width,qs_output_height;
uint32_t qs_canvas_width,qs_canvas_height;
static int pro, failure, init_count, allocations, releases, submits, pad_only;
static uintptr_t commands[8];
uintptr_t *qs_commands(void) { return commands; }
static uint32_t words[2048];
static uint32_t stock[]={
    0xc0017602,0x35,0x999,
    0xc0031502,240,135,1,1,
    0xc0064902,0,0x20000000,0xfe00,1,7,0,0,
    0xc0053c02,0x113,0xfe00,1,7,0xffffffff,0,
    0xc0031502,320,180,1,1,0xffff1000
};
static uint32_t tex[4][8]={
    {12,0xc4700000,0x167c27f,0x91b00fac,0,0x700000},
    {23,0xc4700000,0x10dc1df,0x91b00fac,0,0x700000},
    {34,0xc1d00000,0x10dc1df,0x91b0022c},
    {45,0xc1600000,0x10dc1df,0x91800204}
};
union qs_view qs_taa;
uint16_t qs_mask_slot;
uint32_t qs_lod=0x3e800000, qs_default_scale=0x3f2aaaab;
uint8_t qs_lod_mode=1;
#define FRAME(n) { .texture={tex[0],tex[1],tex[2],tex[3]},.constants={[0]=(n),[3]=1920,[4]=1080,[14]=1} }
static struct qs_frame parameters=FRAME(42);
static int resized;
uintptr_t qs_update_dimensions(void *arg) {
    assert(qs.report.active==*(int *)arg);
    ++resized;
    return 123;
}
static _Alignas(16) uint8_t context[0x10000];
static uint64_t context_bytes=0x4100;
static int night_pages,night_refused;
uint8_t qs_selected;
uintptr_t qs_provider;
uint32_t qs_caps;
static int continued;
void qs_continue_startup(void) { ++continued; }
int qs_is_pro(void) { return pro; }
int qs_allocate(uint64_t len,uint64_t align,int kind,uint64_t *address) {
    if (kind==12) {                     /* the night fix's page */
        assert(len==0x4000 && align==0x4000 && qs.report.phase==QS_READY && !night_pages);
        if (night_refused==1) return -1;
        ++night_pages;
        *address=0x20000;
        return 0;
    }
    assert(qs.report.phase==QS_ALLOCATE);
    assert(len==((context_bytes+0x3fff)&~0x3fffull) && align==0x4000 && kind==11);
    if (failure==QS_ALLOCATE) return -1;
    *address=0x4000;
    ++allocations;
    return 0;
}
int qs_free(uint64_t address,uint64_t len) {
    if (address==0x20000) { assert(len==0x4000 && night_pages==1); --night_pages; return 0; }
    assert(address==0x4000 && len==((context_bytes+0x3fff)&~0x3fffull) && releases<allocations);
    ++releases;
    return 0;
}
static int init(void) { ++init_count; return failure==QS_INIT ? -1 : 0; }
static int shared_size(struct qs_requirement *req,const struct qs_shared *p) {
    assert(!p->regions && !p->count && p->width==qs_output_width && p->height==qs_output_height);
    *req=(struct qs_requirement){0,256,failure==QS_SHARED_LAYOUT};
    return failure==QS_SHARED_SIZE ? -1 : 0;
}
static int shared_create(void **out,const struct qs_shared *p) {
    assert(!p->regions && !p->count);
    *out=NULL;
    return failure==QS_SHARED_CREATE ? -1 : 0;
}
static int shared_release(void *p) { (void)p; assert(0); return -1; }
static int context_size(struct qs_requirement *req,const struct qs_params *p) {
    assert(!p->shared && !p->regions && !p->count && !p->flags);
    *req=(struct qs_requirement){context_bytes,256,failure==QS_CONTEXT_LAYOUT ? 2 : 1};
    return failure==QS_CONTEXT_SIZE ? -1 : 0;
}
static int context_create(void **out,const struct qs_params *p) {
    assert(p->count==1 && p->regions->bytes==((context_bytes+0x3fff)&~0x3fffull) && p->regions->address==0x4000);
    assert(p->width==qs_output_width && p->height==qs_output_height && !p->shared);
    if (failure==QS_CONTEXT_CREATE) return -1;
    *out=context;
    return 0;
}
static int context_release(void *p) { assert(p==context); return failure==QS_RELEASE ? -1 : 0; }
static int dispatch(void *p,void *cmd,const void *params) {
    assert(p==context && cmd==&commands && params!=&parameters);
    const struct qs_frame *f=params;
    assert(!memcmp(f,&parameters,104) && parameters.constants[14]==1);
    assert(f->sharpness==qs.report.sharpness && f->constants[14]==(f->sharpness ? 11u : 3u));
    if (failure!=QS_SKIPPED) {
        uint32_t *program=(uint32_t *)commands[2];
        program[0]=pad_only ? 0xc0031000 : 0xc0031502;
        program[1]=program[2]=program[3]=program[4]=1;
        program[5]=0xc3f91000; /* pad the rest of 1024 words */
        commands[2]+=4096;
    }
    ++submits;
    return failure==QS_DISPATCH ? -1 : 0;
}
/* Simulate a gap in renderer submissions. Opaque markers stand in for
   different command buffers and parameter blocks on either side of it. */
static uintptr_t buffers[3][4];
static struct qs_frame frame_data[3]={FRAME(11),FRAME(22),FRAME(33)};
static int check_frame(void *p,void *cmd,const void *params) {
    assert(p==context && submits<3);
    assert(cmd==&buffers[submits] && !memcmp(params,&frame_data[submits],104));
    assert(((const struct qs_frame *)params)->constants[14]==3);
    assert(((const struct qs_frame *)params)->constants[0]==11u*(submits+1));
    buffers[submits][2]+=49152;
    ++submits;
    return 0;
}
static void setup(int fail) {
    qs=(struct qs_state){.api={init,shared_size,shared_create,shared_release,context_size,
                               context_create,context_release,dispatch}};
    qs_canvas_width=3840; qs_canvas_height=2160;
    qs.input_lines=1080; qs.input_scale=0x3f000000; qs.output_lines=1440;
    qs.output_scale=0x3f2aaaab;
    qs_output_width=2560; qs_output_height=1440;
    init_count=allocations=releases=submits=pro=0;
    failure=fail;
    qs_caps=0x120;
    continued=qs_provider=qs_selected=0;
}
static int load_count, delays, mode;
static int mock_load(const char *path,size_t n,const void *args,uint32_t fl,const void *opt,int *result) {
    assert(!strcmp(path,QS_MODULE_PATH) && !n && !args && !fl && !opt);
    load_count++;
    *result=0;
    return mode==1 ? -17 : 3;
}
static int mock_sleep(unsigned us) {
    assert(us==1000 && qs.report.phase==QS_LINKING && qs.report.module==3);
    if (++delays==3 && mode!=2) {
        qs.api.initialize=init;
        qs.report.linked=mode==3 ? 2 : 1;
    }
    return 0;
}
/* Model the TAA provider just after camera setup, with a private copy of
   the scene inputs. Its seven handles must survive both return paths. */
static uintptr_t stack_frame[160];
static uintptr_t handles[9][6];
static uintptr_t handle(int n) { return (uintptr_t)handles[n]; }
static uintptr_t *const raw=stack_frame+0x3d0/8;
static int records, fresh, override, no_callback;
static int reset_expected, native_calls, copies;
static uint32_t applied_mode;
static uint32_t history[2][8];
void qs_copy(union qs_view *view) {
    assert(view!=&qs_taa && !view->w[39] && !view->b[465]);
    assert(!view->q[17] && view->q[11]==handle(7+qs_taa.b[464]));
    assert(view->q[79]==handle(override?6:0));
    assert(words[3]==0xc0031000 && words[23]==0xc0031000);
    ++copies;
}
static void *native_pass(uintptr_t *out,union qs_view *v,uintptr_t *in) {
    assert(v==&qs_taa && out==stack_frame && ((uint8_t *)in)[61]==reset_expected);
    applied_mode=v->w[42];
    ++native_calls;
    memcpy(out,v->q+11,7*sizeof(uintptr_t));
    memcpy(words,stock,sizeof stock);
    commands[2]+=sizeof stock;
    return out;
}
static const qs_pass methods[14]={[13]=native_pass};
void *qs_record(uintptr_t *out,union qs_view *v,uintptr_t *in) {
    assert(in==raw && v!=&qs_taa);
    ++records;
    if (no_callback) return out;
    assert(v->q[11]==handle(override?6:0) && !v->q[17] && !v->q[42]);
    assert(v->q[18]==(uintptr_t)context);
    assert(v->b[332]==((const uint8_t *)in)[96]);
    if (v->b[332]) {
        assert(v->w[140]==qs_mask_slot && qs_mask_slot && in[14] && in[17]);
        assert(v->w[111]==3 && !memcmp(v->q+62,qs_taa.q+41,40));
        assert(v->w[107]==2 && v->w[108]==UINT32_MAX);
    } else assert(!v->w[140]);
    assert(v->w[56]==0xbe800000 && v->w[56]==v->w[57]);
    assert(v->w[58]==0x3f000000 && v->w[58]==v->w[59]);
    assert(v->w[66]==(unsigned)!fresh && !memcmp(v->w+68,qs_taa.w+17,16));
    assert(v->w[72]==3 && v->w[73]==qs_lod && v->b[300]==qs_lod_mode);
    for (int i=0;i<7;i++) out[i]=0;
    qs_draw((void *)v->q[18],&commands,&parameters);
    /* The recorder appends its own mask dispatch after the PSML callback. */
    if (v->b[332]) {
        memcpy((void *)commands[2],stock+3,20);
        commands[2]+=20;
    }
    return out;
}
static void render(int record, int bypass) {
    for (int i=0;i<7;i++) qs_taa.q[11+i]=handle(i);
    if (!override) qs_taa.q[17]=0;
    qs_taa.w[62]=0x3e800000;
    qs_taa.w[63]=0xbf000000;
    commands[0]=commands[2]=(uintptr_t)words;
    commands[1]=commands[3]=(uintptr_t)(words+2048);
    qs_taa.q[0]=(uintptr_t)methods;
    reset_expected=qs.report.dirty;
    int prev_records=records, prev_native=native_calls;
    qs_taa.b[464]=native_calls&1;
    qs_taa.b[465]=qs_taa.b[464]^1;
    unsigned count=qs.report.bypasses;
    int saved=copies;
    const uint32_t mode=native_calls%4;
    qs.report.sharp=native_calls/4%2;
    const int adjust=qs.report.sharp && qs.report.active && !qs.report.error && !qs_taa.b[152] &&
                     mode<=2 && qs_taa.w[17]<qs_taa.w[19];
    qs_taa.w[42]=mode;
    assert(qs_apply(stack_frame,&qs_taa)==stack_frame);
    assert(applied_mode==(adjust ? 1 : mode) && qs_taa.w[42]==mode);
    assert(native_calls==prev_native+1 && !memcmp(stack_frame,qs_taa.q+11,56));
    for (unsigned i=0;i<sizeof stock/4;i++)
        assert(words[i]==(bypass && (i==3 || i==23)?0xc0031000:stock[i]));
    assert(qs.report.bypasses==count+bypass && qs.report.dirty==bypass);
    assert(copies==saved+bypass && qs.report.snapshots==(unsigned)copies);
    assert(!((uint8_t *)raw)[61]);
    assert(records==prev_records+record);
    for (int i=0;i<6;i++) assert(qs_taa.q[11+i]==handle(i));
    assert(qs_taa.q[17]==(override?handle(6):0));
}
static uint32_t lines(uint32_t bits) {
    float scale;
    memcpy(&scale,&bits,4);
    return (uint32_t)(2160*scale);
}
static void packets_test(void) {
    struct qs_report r={.view_w=1920,.view_h=1080,.width=2560,.height=1440};
    uint32_t *pair[2],*end=words+sizeof stock/4;
    memcpy(words,stock,sizeof stock);
    assert(!qs_pair(&r,words,end,pair) && pair[0]==words+3 && pair[1]==words+23);
    for (unsigned i=0;i<28;i++) assert(qs_pair(&r,words,words+i,pair));
    words[17]=0x10; assert(qs_pair(&r,words,end,pair)); words[17]=0x113;
    words[20]++; assert(qs_pair(&r,words,end,pair)); words[20]--;
    words[18]++; assert(qs_pair(&r,words,end,pair)); words[18]--;
    words[10]=0x63000000; assert(qs_pair(&r,words,end,pair)); words[10]=0x20000000;
    words[4]++; assert(qs_pair(&r,words,end,pair)); words[4]--;
    words[0]=0xc0013f00; assert(qs_pair(&r,words,end,pair)); words[0]=stock[0];
    memcpy(end,stock+3,20); assert(qs_pair(&r,words,end+5,pair));
    assert(qs_launches(words,end)==2 && qs_launches(words,words+3)==0);
    assert(!memcmp(stock,words,sizeof stock));
}
/* The night fix against a small model of what the GPU and PSML do. The screen shows the scene:
   stored by GTA as scene/A, sent through PSML's history, and multiplied by A again. */
uint32_t qs_light_index;
uintptr_t qs_light_buffers[2];
uintptr_t qs_night_context(void) { return (uintptr_t)commands-QS_AGC_COMMANDS; }
enum { SCENE_AT=0x300000 };
static _Alignas(0x4000) uint8_t night_memory[0x4000];
static _Alignas(256) float night_screen_light[4];
static float night_scene_light[2][4],measured,history_light,shown,history_exposure,history_pre;
static int night_drawn,night_has_history,night_expected,copies_late;
static int night_map(void **to,uint64_t n,int access,int flags,uint64_t address,uint64_t align) {
    assert(!*to && n==0x4000 && access==0x33 && !flags && address==0x20000 && align==0x4000);
    if (night_refused==2) return -1;
    memset(night_memory,0xa5,sizeof night_memory);
    *to=night_memory;
    return 0;
}
static float as_number(uint32_t v) { float f; memcpy(&f,&v,4); return f; }
static uint32_t as_word(float v) { uint32_t u; memcpy(&u,&v,4); return u; }
static int night_dispatch(void *p,void *cmd,const void *params) {
    const struct qs_frame *f=params;
    assert(p==context && cmd==commands);
    /* the GPU comes to the copies first */
    for (const uint32_t *w=words;w<(const uint32_t *)commands[2];w+=7) {
        assert(w[0]==0xc0055000 && w[1]==0xe0302000 && w[6]==0x40000010);
        uintptr_t from=(uintptr_t)w[3]<<32|w[2],to=(uintptr_t)w[5]<<32|w[4];
        if (from-SCENE_AT<sizeof night_scene_light) from=(uintptr_t)night_scene_light+from-SCENE_AT;
        assert(to>=(uintptr_t)night_memory && to+16<=(uintptr_t)night_memory+0x4000);
        if (!copies_late) memcpy((void *)to,(const void *)from,16);
    }
    const float a=night_scene_light[qs_light_index&1][0],stored=0.18f/a,pre=as_number(f->constants[0]);
    float exposure;
    if (f->texture[4]) {
        const uint32_t *t=f->texture[4];
        assert(f->constants[14]==1 && t[1]>>20==0x4d && !t[2] && t[3]==0x90000fac && !t[4] && !t[5] && !t[6] && !t[7]);
        const float *at=(const float *)((((uintptr_t)(t[1]&255)<<32)|t[0])<<8);
        assert((const uint8_t *)at>=night_memory && (const uint8_t *)at<night_memory+0x4000 && !((uintptr_t)at&255));
        exposure=at[0];
    } else {
        assert(f->constants[14]==3 && f->constants[0]==parameters.constants[0]);
        exposure=0.18f/0.18f;                      /* PSML's own: the scene did not change */
    }
    assert(!!f->texture[4]==night_expected && context[QS_FOLLOW_BYTE]==!night_expected);
    if (context[QS_FOLLOW_BYTE] && night_drawn) exposure=measured+0.077f*(exposure-measured);
    measured=exposure;
    const float now=stored*exposure/pre;
    history_light=night_has_history ? history_light+0.1f*(now-history_light) : now;
    history_exposure=exposure; history_pre=pre;
    shown=history_light*history_pre/history_exposure*a;
    ++night_drawn;
    commands[2]+=64;
    return 0;
}
static uintptr_t night_in[22];
static uint32_t night_pixel[4];
static struct qs_night_words night_words(void) { struct qs_night_words w; memcpy(&w,&((struct qs_night_slot *)night_memory)->words,sizeof w); return w; }
/* One frame: GTA's two values, the recorder's way to our code, then PSML. 1 = history kept. */
static int night_frame_of(float a,float screen,int expected) {
    static uint32_t *view[4]={0,0,0,night_pixel};
    static uintptr_t texture[6],buffers[2][4];
    const uintptr_t at=(uintptr_t)night_screen_light;
    night_pixel[0]=(uint32_t)(at>>8); night_pixel[1]=0x04d00000|(uint32_t)(at>>40); night_pixel[2]=0; night_pixel[3]=0x90000fac;
    texture[5]=(uintptr_t)view;
    night_in[6]=(uintptr_t)texture;
    for (int i=0;i<2;i++) {
        ((uint32_t *)buffers[i])[2]=1; ((uint16_t *)buffers[i])[6]=16;
        buffers[i][3]=SCENE_AT+i*sizeof night_scene_light[i];
        qs_light_buffers[i]=(uintptr_t)buffers[i];
    }
    if (qs_light_index<2) qs_light_index^=1;
    for (int i=0;i<2;i++) {
        const float v=i==(int)(qs_light_index&1) ? a : a*3;    /* the other one is for the next frame */
        night_scene_light[i][0]=v; night_scene_light[i][1]=1/v;
    }
    night_screen_light[0]=screen;
    commands[0]=commands[2]=(uintptr_t)words; commands[1]=commands[3]=(uintptr_t)(words+2048); commands[6]=0;
    const int kept=!qs.night || qs.night(night_in,NULL);
    night_expected=expected<0 ? (int)night_words().lit : expected;      /* -1: whatever it is */
    night_has_history=kept && night_drawn;
    assert(!qs_draw(context,commands,&parameters));
    return kept;
}
static void night_setup_of(uint64_t map,uint8_t follow) {
    setup(0);
    context_bytes=0xc000; night_pages=0; night_drawn=0; measured=1; copies_late=0;
    memset(context,0,sizeof context);
    context[QS_FOLLOW_BYTE]=follow;
    parameters.constants[0]=as_word(1);
    qs.night=qs_night; qs.night_page=map;
    qs.api.dispatch=night_dispatch;
    qs_after_pool();
    assert(qs.report.enabled && allocations==1);
    qs.report.view_w=1920; qs.report.view_h=1080;
    qs_light_index=0;
}
/* How much the lit ground pulses on the screen, in percent, after the start. */
static float night_pulse(int fixed,float *worst) {
    float low=1e9f,high=0;
    for (int i=0;i<300;i++) {
        const float a=i%18<9 ? (i%3 ? 1.1f : 0.85f) : i%2 ? 0.95f : 1.2f;    /* a lamp: -15 to +20% */
        night_frame_of(a,0.8f,fixed && i>0);
        if (i<60) continue;
        if (shown<low) low=shown;
        if (shown>high) high=shown;
    }
    *worst=high/0.18f-1;
    return 100*(high-low)/0.18f;
}
static void night_test(void) {
    const uint64_t map=(uint64_t)(uintptr_t)night_map;
    const uint32_t kept=parameters.constants[0];
    float worst;
    /* Without it the picture pulses, with it the picture stands still. */
    night_setup_of(map,1); qs.night=NULL;
    const float before=night_pulse(0,&worst);
    night_setup_of(map,1);
    assert(night_pages==1 && qs.night_page==(uintptr_t)night_memory && context[QS_FOLLOW_BYTE]==1);
    const float after=night_pulse(1,&worst);
    assert(before>25 && after<0.01f && worst<0.001f && worst>-0.001f);
    assert(night_words().lit==1 && night_words().used==299 && night_words().starts==1);
    /* The screen's exposure follows slowly, or starts over after a cut, and the picture stays. */
    for (int i=0;i<400;i++) {
        const uint32_t last=night_words().pre;
        assert(night_frame_of(1,0.125f,1) && night_words().pre>=last && night_words().pre-last<=(1u<<23)/178);
        assert(shown>0.18f*0.95f && shown<0.18f*1.05f);      /* a slow drift while it follows, no pulse */
    }
    assert(night_frame_of(1,8,1) && !night_frame_of(1,8,1) && night_frame_of(1,8,1) && night_words().starts==2);
    /* One value is gone for a frame, or nonsense: PSML measures, and its follower is back. */
    for (int k=0;k<6;k++) {
        uint32_t *const view3=night_pixel;
        uintptr_t *b;
        assert(night_frame_of(1,8,1));
        if (k==0) qs_light_index=7;
        if (k==1) { copies_late=1; for (int i=0;i<9;i++) night_frame_of(1,8,-1); assert(!night_words().lit); copies_late=0; }
        if (k>1) {
            b=(uintptr_t *)qs_light_buffers[(qs_light_index&1)^1];
            commands[0]=commands[2]=(uintptr_t)words; commands[3]=(uintptr_t)(words+2048);
            if (k==2) b[3]|=2;
            if (k==3) b[3]=1ull<<44;
            if (k==4) view3[3]=0x80000fac;
            if (k==5) commands[3]=commands[2]+0xffc;
            qs_light_index^=1;
            const int kept_it=qs.night(night_in,NULL);
            assert(!kept_it && commands[2]==(uintptr_t)words && !night_words().lit);
            if (k==2 || k==3) b[3]=SCENE_AT;
        }
        if (!k) { assert(!night_frame_of(1,8,0) && night_frame_of(1,8,0)); qs_light_index=0; }
        for (int i=0;i<8;i++) night_frame_of(1,8,-1);
        assert(night_words().lit);
    }
    assert(!qs_drop() && releases==1);
    /* Nothing of it without the page, the call or the byte we know. */
    for (int k=0;k<5;k++) {
        night_refused=k==0 ? 1 : k==1 ? 2 : 0;
        night_setup_of(k==2 ? 0 : map,k==3 ? 0 : k==4 ? 2 : 1);
        assert(!qs.night && !qs.night_page && !night_pages && context[QS_FOLLOW_BYTE]==(k==3 ? 0 : k==4 ? 2 : 1));
        context[QS_FOLLOW_BYTE]=1;
        for (int i=0;i<3;i++) assert(night_frame_of(1,8,0) && commands[2]==(uintptr_t)words+64);
        assert(!qs_drop());
    }
    night_refused=0;
    context_bytes=0x4100; parameters.constants[0]=kept;
    setup(0); qs.night=qs_night; qs.night_page=map; qs_after_pool();       /* a context without that byte */
    assert(!qs.night && !night_pages && !qs_drop());
    printf("Night fix: the lit ground pulses by %.0f%% without it, %.3f%% with it. Cuts, gaps and refusals passed\n",before,after);
}
int main(void) {
    packets_test();
    night_test();
    for (int problem=0;problem<5;problem++) {
        setup(problem==1 ? QS_ALLOCATE : problem==4 ? QS_CONTEXT_CREATE : 0);
        qs_selected=problem==2; qs_provider=problem==3;
        qs_after_pool();
        assert(continued==1 && qs_caps==0x120);
        if (!problem) {
            assert(qs.report.enabled && allocations==1 && !qs_drop());
        } else {
            assert(!qs.report.enabled && allocations==releases);
            if (problem==2 || problem==3) assert(!init_count && qs.report.phase==QS_SELECTED_EARLY);
            qs_begin();
            assert(allocations==releases);
        }
    }
    for (int partial=0;partial<3;partial++) {
        setup(0);
        qs_canvas_height=partial==1 ? 2160 : 0;
        qs_canvas_width=partial==2 ? 3840 : 0;
        qs_after_pool();
        assert(qs.report.width==2560 && qs.report.height==1440 && !qs_drop());
    }
    setup(0);
    qs_canvas_height=1080;
    qs_after_pool();
    assert(!allocations && qs.report.error);
    for (mode=0;mode<=3;mode++) {
        setup(0);
        load_count=delays=0;
        qs.api.initialize=NULL;
        qs.start_module=mock_load; qs.sleep_us=mock_sleep;
        memcpy(qs.module,QS_MODULE_PATH,sizeof QS_MODULE_PATH);
        qs_begin();
        qs_begin();
        assert(load_count==1 && delays==(mode==1 ? 0 : mode==2 ? 300 : 3));
        if (!mode) {
            assert(qs.report.enabled);
            assert(!qs_drop());
        } else assert(!allocations && qs.report.phase==QS_UNAVAILABLE);
    }
    setup(0);

    pro=1;
    qs_begin();
    assert(!init_count);
    for (int fail=QS_DIMENSIONS;fail<=QS_CONTEXT_CREATE;fail++) {
        setup(fail);
        if (fail==QS_DIMENSIONS) qs_canvas_height=2161;
        qs_begin();
        qs_begin();
        assert(qs.report.phase==fail && !qs.report.enabled);
        assert(allocations==releases && init_count<=1);
    }
    setup(0);
    qs_begin();
    qs_begin();
    assert(init_count==1 && allocations==1 && qs.report.enabled);
    assert(!qs_drop());
    const unsigned choices[]={1440,1112,1080,1008,960,900,846,720,480};
    /* A display reset picks up the new input and keeps the context. */
    setup(0);
    qs_after_pool();
    int enabled=1;
    unsigned old=1080;
    for (unsigned i=0;i<sizeof choices/sizeof *choices;i++) {
        float scale=choices[i]/2160.0f;
        memcpy(&qs.input_scale,&scale,sizeof scale);
        qs.input_lines=choices[i];
        qs_scale(qs_taa.w);
        assert(lines(qs_taa.w[36])==old && qs.report.input==old);
        assert(qs_resize(&enabled)==123);
        qs_scale(qs_taa.w);
        old=choices[i];
        assert(lines(qs_taa.w[36])==old && qs.report.input==old);
        assert(qs.report.phase==QS_BOUND && qs.context==context && allocations==1 && !releases);
        assert(lines(qs_taa.w[37])==1440);
    }
    assert(!qs_drop());
    resized=0;
    for (unsigned i=0;i<sizeof choices/sizeof *choices;i++) for (unsigned out=1440;out<=2160;out+=360) {
        setup(0);
        unsigned in=choices[i];
        float scale=in/2160.0f;
        memcpy(&qs.input_scale,&scale,sizeof scale);
        qs.input_lines=in; qs.output_lines=out;
        qs.output_scale=out==1440 ? 0x3f2aaaab : out==1800 ? 0x3f555556 : 0x3f800000;
        qs_output_width=out*16/9; qs_output_height=out;
        qs_after_pool();
        qs_scale(qs_taa.w);
        assert(lines(qs_taa.w[36])==in && lines(qs_taa.w[37])==out);
        assert(qs.report.width==qs_output_width && qs.report.height==out && !qs_drop());
    }
    setup(0);
    qs.start_disabled=1;
    qs_after_pool();
    qs_provider=(uintptr_t)&qs_taa;
    qs_taa.w[17]=1920; qs_taa.w[18]=1080; qs_taa.w[19]=2560; qs_taa.w[20]=1440;
    for (int i=0;i<9;i++) handles[i][1]=handles[i][5]=handles[i][3]=handle(i);
    handles[6][3]=handles[0][3]=(uintptr_t)tex[0];
    for (unsigned i=0;i<2;i++) {
        qs_taa.q[79+i]=handle(7+i);
        memcpy(history[i],tex[0],32);
        history[i][0]=76+i;
        handles[7+i][3]=(uintptr_t)history[i];
    }
    qs_taa.b[465]=1;
    qs_taa.w[39]=1;
    qs_snapshot(&qs_taa,handle(0)); qs_taa.w[39]=0;
    qs_taa.b[464]=2; qs_snapshot(&qs_taa,handle(0)); qs_taa.b[464]=0;
    history[0][2]++; qs_snapshot(&qs_taa,handle(0)); history[0][2]--;
    history[0][1]^=1<<20; qs_snapshot(&qs_taa,handle(0)); history[0][1]^=1<<20;
    qs_snapshot(&qs_taa,handle(7));
    qs_taa.q[79]=0; qs_snapshot(&qs_taa,handle(0)); qs_taa.q[79]=handle(7);
    assert(!copies && qs.report.snapshot_status==2);
    raw[0]=handle(1); raw[1]=handle(2); raw[5]=handle(3);
    assert(qs.report.phase==QS_STANDBY && allocations==1);
    int off=0,on=1;
    _Static_assert(offsetof(struct qs_frame,constants)+14*4==104,"PSML option bits");
    for (int i=0;i<4;i++) {
        override=i&1;
        qs.report.requested=1;
        qs_scale(qs_taa.w);
        assert(qs_taa.w[36]==qs_default_scale && qs_taa.w[37]==qs_default_scale);
        render(0,0);
        assert(!qs.report.active && qs_resize(&on)==123 && qs.report.active);
        assert(qs.context==context && allocations==1 && qs.report.phase==QS_BOUND);
        qs_scale(qs_taa.w);
        assert(lines(qs_taa.w[36])==1080 && lines(qs_taa.w[37])==1440);
        fresh=1;
        qs.report.sharpness=i&1?0x3f800000:0x3f000000;
        render(1,1);
        fresh=0;
        qs.report.sharpness=0;
        render(1,1);
        assert(qs.report.frames==2u*(i+1) && qs.report.command_bytes==4096);
        assert(qs.report.phase==QS_DRAWING);
#ifdef VI_QSSR_DEBUG
        assert(qs.report.textures[3][0]==45);
#else
        assert(!qs.report.textures[3][0]);
#endif
        qs.report.requested=0;
        assert(qs_resize(&off)==123 && !qs.report.active);
        assert(qs.context && !releases && qs.report.phase==QS_STANDBY);
        render(0,0);
    }
    assert(resized==8 && qs.report.rebuilds==8 && submits==8);
    qs.report.requested=1;
    qs_resize(&on);
    fresh=1;
    raw[0]=handle(6); render(0,0);
    raw[0]=handle(1); raw[5]=0; render(0,0); raw[5]=handle(3);
    for (int i=1;i<=5;i+=2) {
        handles[3][i]=0; render(0,0); handles[3][i]=handle(3);
    }
    qs_taa.w[19]=1920; render(0,0); qs_taa.w[19]=2560;
    tex[0][0]=23; render(1,0); tex[0][0]=12;
    tex[0][6]=1; render(1,0); tex[0][6]=0;
    tex[1][2]--; render(1,0); tex[1][2]++;
    tex[1][1]=0xc1600000; render(1,0); tex[1][1]=0xc4700000;
    assert(qs.report.phase==QS_SKIPPED && qs.report.skipped==10 && submits==8);
    render(1,1);
    qs_taa.b[152]=1;
    render(0,0); render(0,0);
    assert(qs.report.phase==QS_AUX && qs.report.aux_frames==2);
    qs_taa.b[152]=0;
    render(1,1);
    no_callback=1;
    render(1,0);
    no_callback=0;
    assert(qs.report.phase==QS_SKIPPED);
    render(1,1);
    fresh=0;
    failure=QS_SKIPPED; /* rc=0 but no command advance */
    render(1,0);
    assert(!qs.report.command_bytes && qs.report.phase==QS_SKIPPED);
    fresh=1;
    failure=0;
    render(1,1);
    fresh=0;
    /* Simulate an overlay entering, stale selector in channel two, missing
       bindings, PSML padding only, and leaving while the picture is live. */
    ((uint8_t *)raw)[96]=1;
    qs_taa.w[65]=2; qs_taa.w[66]=0; qs_taa.w[67]=0x3f666666; qs_taa.w[68]=0;
    for (int n=0;n<5;n++) qs_taa.q[41+n]=n+1;
    render(0,0);
    qs_mask_slot=0x334;
    render(0,0);
    raw[14]=handle(4);
    render(0,0);
    raw[17]=handle(5);
    fresh=1;
    render(1,1);
    assert(qs.report.launches==1);
    fresh=0;
    pad_only=1;
    render(1,0);
    assert(qs.report.launches==0 && qs.report.reason==7);
    pad_only=0;
    render(1,1);
    ((uint8_t *)raw)[96]=0;
    render(1,1);
    failure=QS_DISPATCH;
    render(1,0); render(0,0);
    /* Texture bias: not after an error, in a pause, at equal sizes or with the row off. */
    {
        const struct qs_state kept=qs;
        const union qs_view view=qs_taa;
        static const struct { int sharp,active,error,aux; uint32_t w,want; } bias[]={
            {1,1,0,0,1920,1},{0,1,0,0,1920,0},{1,0,0,0,1920,0},{1,1,5,0,1920,0},{1,1,0,1,1920,0},
            {1,1,0,0,2560,0},{1,1,0,0,0,0}};
        failure=0;
        for (unsigned i=0;i<sizeof bias/sizeof *bias;i++) {
            qs.report.sharp=(uint8_t)bias[i].sharp; qs.report.active=(uint8_t)bias[i].active;
            qs.report.error=bias[i].error; qs_taa.b[152]=(uint8_t)bias[i].aux;
            qs_taa.w[17]=bias[i].w; qs_taa.w[42]=0;
            reset_expected=qs.report.dirty;
            qs.api.dispatch=NULL; raw[5]=0;
            qs_apply(stack_frame,&qs_taa);
            assert(applied_mode==bias[i].want && !qs_taa.w[42]);
            raw[5]=handle(3);
        }
        qs=kept; qs_taa=view;
        failure=QS_DISPATCH;
    }
    assert(qs.report.frames==16 && submits==18 && qs.report.phase==QS_DISPATCH);
    assert(qs.report.bypasses==15 && qs.report.skipped==15);
    failure=QS_RELEASE;
    assert(qs_drop() && !releases && qs.context==context);
    failure=0;
    assert(!qs_drop() && releases==1);
    setup(0);
    qs.api.dispatch=check_frame;
    qs_after_pool();
    qs.report.view_w=1920; qs.report.view_h=1080;
    for (int i=0;i<3;++i) {
        if (i==2) {
            assert(qs_draw(qs.context,NULL,&frame_data[i])<0);
            assert(qs_draw(qs.context,&buffers[i],NULL)<0);
            assert(submits==2 && qs.report.frames==2);
        }
        assert(!qs_draw(qs.context,&buffers[i],&frame_data[i]));
        assert(submits==i+1 && qs.report.frames==(unsigned)submits);
    }
    assert(!qs_drop() && releases==1);
    puts("QSSR exclusive pass, overlay masks, both outputs, missing/empty dispatch, reset, standby, sizes and live switching passed");
}
