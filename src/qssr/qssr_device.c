/* PSML 2b accepts the game's native AGC command buffer directly. The Pro
   wrapper instead reserves a command span and submits it in two calls.
   Never use that wrapper, or the Pro shared-block allocator, for 2b. */
#include "qssr.h"
#define QS_GAME extern __attribute__((visibility("hidden")))
QS_GAME struct qs_state qs;
QS_GAME uint32_t qs_canvas_width, qs_canvas_height;
QS_GAME int qs_allocate(uint64_t bytes,uint64_t align,int kind,uint64_t *address);
QS_GAME int qs_free(uint64_t address,uint64_t bytes);
QS_GAME int qs_is_pro(void);
QS_GAME uint8_t qs_selected;
QS_GAME uint32_t qs_default_scale, qs_lod;
QS_GAME uint8_t qs_lod_mode;
QS_GAME uintptr_t qs_provider;
QS_GAME uint16_t qs_mask_slot;
QS_GAME void qs_continue_startup(void);
QS_GAME uintptr_t qs_update_dimensions(void *settings);

/* A normal Off/On rebuild keeps the input latched by qs_begin.
   Only experimental builds can change that size in a running game. */
uintptr_t qs_resize(void *settings) {
    if (qs.report.enabled) {
#ifdef VI_QSSR_LIVE_INPUT
        qs.report.input_pair=__atomic_load_n(&qs.input_request,__ATOMIC_ACQUIRE);
#endif
        qs.report.active=__atomic_load_n(&qs.report.requested,__ATOMIC_ACQUIRE);
        qs.report.phase=qs.report.active ? QS_BOUND : QS_STANDBY;
        qs.report.stage=0;
        ++qs.report.rebuilds;
    }
    return qs_update_dimensions(settings);
}

/* Load only after the main graphics pool has been allocated. The
   controller callback is not running at this point. Bound the wait for
   VI.QSSR to check the PSML exports and hand back the eight addresses. */
static int qs_module_ready(void) {
    if (qs.api.initialize) return 1;
    if (!qs.start_module || !qs.sleep_us) return 0;
    qs.report.phase=QS_LOADING;
    int result=0;
    int module=qs.start_module(qs.module,0,NULL,0,NULL,&result);
    if (module<=0 || result<0) {
        qs.report.error=module<=0 ? module : result;
        return 0;
    }
    qs.report.module=module;
    __atomic_store_n(&qs.report.phase,QS_LINKING,__ATOMIC_RELEASE);
    for (unsigned i=0;i<300;i++) {
        unsigned linked=__atomic_load_n(&qs.report.linked,__ATOMIC_ACQUIRE);
        if (linked) return linked==1 && qs.api.initialize;
        if (qs.sleep_us(1000)<0) break;
    }
    qs.report.error=-1;
    return 0;
}

static int qs_drop(void) {
    int rc;
    if (qs.context) {
        rc=qs.api.context_release(qs.context);
        if (rc) return rc; /* don't free a region still owned by PSML */
        qs.context=NULL;
    }
    if (qs.region.bytes) {
        rc=qs_free(qs.region.address,qs.region.bytes);
        if (rc) return rc;
        qs.region.bytes=0;
    }
    if (qs.shared) {
        rc=qs.api.shared_release(qs.shared);
        if (rc) return rc;
        qs.shared=NULL;
    }
    return 0;
}

static int qs_prepare(uint32_t w,uint32_t h) {
    struct qs_report *r=&qs.report;
    /* Only qs_begin's one-time startup path can reach this point.
       Live switches reuse the existing context. */
    r->phase=QS_DIMENSIONS;
    if (!w || !h || w>3840 || h>2160) return 0;
    r->width=w;
    r->height=h;
    r->bytes=0;
    r->phase=QS_INIT;
    if ((r->error=qs.api.initialize())) return 0;

    struct qs_shared sh={.width=w,.height=h};
    struct qs_requirement need={0};
    r->phase=QS_SHARED_SIZE;
    if ((r->error=qs.api.shared_size(&need,&sh))) return 0;
    r->phase=QS_SHARED_LAYOUT;
    if (need.count || need.bytes) return 0;
    r->phase=QS_SHARED_CREATE;
    if ((r->error=qs.api.shared_create(&qs.shared,&sh))) return 0;
    /* This version returns success and a null shared handle. */
    struct qs_params p={.shared=qs.shared,.label=qs.label,.width=w,.height=h};
    r->phase=QS_CONTEXT_SIZE;
    if ((r->error=qs.api.context_size(&need,&p))) goto fail;
    r->phase=QS_CONTEXT_LAYOUT;
    r->bytes=need.bytes;
    if (need.count!=1 || !need.bytes || need.bytes>(256ull<<20) ||
        !need.alignment || (need.alignment & (need.alignment-1))) goto fail;
    /* Direct memory is page-based even for smaller PSML alignments. */
    uint64_t pages=(need.bytes+0x3fff)&~0x3fffull;
    uint64_t align=need.alignment<0x4000 ? 0x4000 : need.alignment;
    r->phase=QS_ALLOCATE;
    if ((r->error=qs_allocate(pages,align,11,&qs.region.address))) goto fail;
    qs.region.bytes=pages;
    p.regions=&qs.region;
    p.count=1;
    r->phase=QS_CONTEXT_CREATE;
    void *context=NULL;
    r->error=qs.api.context_create(&context,&p);
    if (r->error || !context) goto fail;
    qs.context=context;
    r->phase=QS_READY;
    return 1;
fail:
    qs_drop();
    return 0;
}

/* GTA's TAA renderer has separate render and resolve scales. Off reads
   the very same constant as the original two-field broadcast, or the
   input size beside FGNG. */
void qs_scale(uint32_t *view) {
    uint32_t input=qs.report.input_scale, output=input;
    if (qs.report.active) output=qs.output_scale;
    else if (!qs.report.low_off || !input) input=output=qs_default_scale;
    view[36]=input;
    view[37]=output;
}

/* GTA picks the texture bias during apply. Request Auto for this call only, and
   only for a scene below the output size. As in VI.QSSR b12. */
void *qs_apply_upscaled(qs_pass native,uintptr_t *out,union qs_view *view,uintptr_t *scene) {
    uint32_t mode=view->w[42]; /* +0xa8: 0 off, 1 auto, 2 manual */
    int adjust=qs.report.sharp && mode<=2 && view->w[17] && view->w[17]<view->w[19];
    if (adjust) view->w[42]=1;
    void *result=native(out,view,scene);
    if (adjust) view->w[42]=mode;
    return result;
}

static void qs_begin(void) {
    uint8_t expected=QS_IDLE;
    if (__atomic_compare_exchange_n(&qs.report.phase,&expected,QS_PROBING,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) {
        if (qs_is_pro() || qs_selected || qs_provider) {
            qs.report.phase=QS_SELECTED_EARLY;
            return;
        }
        qs.report.phase=QS_DIMENSIONS;
        /* Canvas values can be zero until video setup. Validate again at draw. */
        uint32_t cw=qs_canvas_width,ch=qs_canvas_height;
        uint32_t h=qs.output_lines, w=h*16u/9u;
        qs.report.canvas_w=cw; qs.report.canvas_h=ch;
        qs.report.input_pair=qs.input_request;
        if (qs.input_lines<480 || qs.input_lines>1440 || !qs.input_scale ||
            h<1440 || h>2160 || !qs.output_scale || ch>2160 || cw>3840 ||
            (ch && ch<h) || (cw && cw<w)) {
            qs.report.error=-2;
            return;
        }
        if (!qs_module_ready()) {
            qs.report.phase=QS_UNAVAILABLE;
            return;
        }
        if (!qs_prepare(w,h)) {
            if (!qs.report.error) qs.report.error=-3;
            return;
        }
        qs.report.requested=qs.report.active=!qs.start_disabled;
        qs.report.phase=qs.report.active ? QS_BOUND : QS_STANDBY;
        __atomic_store_n(&qs.report.enabled,1,__ATOMIC_RELEASE);
    }
}

__attribute__((section(".entry"))) void qs_after_pool(void) {
    qs_begin();
    qs_continue_startup();
}

/* GTA passes seven output handles to the rest of the frame. The TAA
   object also owns the temporal history. Keep both intact and record
   against the current colour destination with a separate stack view. */
QS_GAME void *qs_record(uintptr_t *out,union qs_view *view,uintptr_t *in);
static int qs_skip(void) {
    ++qs.report.skipped;
    qs.report.phase=QS_SKIPPED;
    return -1;
}

/* The native recorder follows handle+8 -> resource+40 -> view+24
   before our dispatch callback can reject a missing texture. */
static const uint32_t *qs_surface(uintptr_t handle) {
    const uintptr_t *p=(const uintptr_t *)handle;
    return p && (p=(const uintptr_t *)p[1]) &&
           (p=(const uintptr_t *)p[5]) ? (const uint32_t *)p[3] : NULL;
}
/* The native pass has finished recording. Use a private view and the
   original scene inputs, never the pixels just resolved by GTA. */
void qs_attempt(union qs_view *view,uintptr_t *in,uintptr_t dest) {
    struct qs_report *r=&qs.report;
    /* GTA truncates each scaled dimension, including 1706 and 853 pixels. */
    r->view_w=view->w[17];
    r->view_h=view->w[18];
    if (!qs_surface(dest) || !qs_surface(in[0]) || !qs_surface(in[1]) || !qs_surface(in[5]) ||
        dest==in[0] || dest==in[1] || dest==in[5] ||
        r->view_h!=r->input || r->view_w!=r->input*16/9 ||
        view->w[19]!=r->width || view->w[20]!=r->height) {
        qs_skip();
        return;
    }
    union qs_view pass;
    uintptr_t unused[7];
    for (int i=0;i<85;i++) ((volatile uintptr_t *)pass.q)[i]=0;
    pass.q[11]=dest;
    pass.q[18]=(uintptr_t)qs.context;
    /* Match camera displacement. Projection uses (+2,-2) for TAA
       and (-2,+2) in the PSML recorder. Both jitter slots use the current
       sample so no thread-local frame index is cached here. */
    pass.w[56]=pass.w[57]=view->w[62]^0x80000000u;
    pass.w[58]=pass.w[59]=view->w[63]^0x80000000u;
    pass.w[66]=r->phase==QS_DRAWING;
    for (int i=0;i<4;i++) pass.w[68+i]=view->w[17+i];
    pass.w[72]=3;
    pass.w[73]=qs_lod;
    pass.b[300]=qs_lod_mode;
    /* With masks requested, the stock resolve also writes two auxiliary
       images. Let the native PSML recorder handle them, including the
       input-to-output conversion and history update. It uses the same
       TAA2 constants slot as the base renderer. Never reuse a frame's
       texture handles. */
    if (((const uint8_t *)in)[96]==1) {
        if (!qs_mask_slot || !in[14] || !in[17]) {
            qs_skip();
            return;
        }
        pass.b[332]=1;
        pass.w[140]=qs_mask_slot;
        pass.w[111]=3;
        /* The two constructors use the same 40 bytes of shader defaults
           at offset 144 in the 208-byte constant block. */
        for (int i=0;i<5;i++) pass.q[62+i]=view->q[41+i];
        /* The native view has already advanced its two selectors. Only
           carry a selector forward if GTA accepted its previous value. */
        for (int i=0;i<2;i++)
            pass.w[107+i]=view->w[67+i] ? view->w[65+i] : UINT32_MAX;
    }
    uint32_t before=r->frames;
    r->stage=1; /* entering the game recorder */
    qs_record(unused,&pass,in);
    r->stage=5;
    if (r->frames==before && (r->phase==QS_DRAWING || r->phase==QS_BOUND)) qs_skip();
}

/* The map restores slot 465, which GTA sets to the last slot 464 at
   the frame boundary. Native TAA would have filled that image along
   with scene colour. Use the same native copy with reversed endpoints
   and a private view. Never publish or retain either resource pointer. */
QS_GAME void qs_copy(union qs_view *);
void qs_snapshot(const union qs_view *view,uintptr_t scene) {
    struct qs_report *r=&qs.report;
    r->snapshot_status=1;
    unsigned index=view->b[464];
    if (view->w[39] || index>1 || view->b[465]!=(index^1)) return;
    uintptr_t history=view->q[79+index];
    const uint32_t *from=qs_surface(scene), *to=qs_surface(history);
    r->snapshot_status=2;
    if (!to || !from || !to[0] || from[0]==to[0] ||
        ((to[1]^from[1])&0xdff00000u) || to[2]!=from[2]) return;
    union qs_view copy;
    copy.q[11]=history;
    copy.q[17]=0;
    copy.w[39]=0;
    copy.b[465]=0;
    copy.q[79]=scene;
    qs_copy(&copy);
    ++r->snapshots;
    r->snapshot_status=0;
}

struct qs_frame {
    const uint32_t *texture[6];
    uint32_t constants[15];
    uint32_t sharpness;
};
_Static_assert(offsetof(struct qs_frame,sharpness)==108 && offsetof(struct qs_frame,constants)==48,"PSML frame constants");
int qs_draw(void *context,void *commands,const void *parameters) {
    qs.report.stage=2; /* descriptors prepared */
    if (!context || context!=qs.context || !commands || !parameters) return qs_skip();
    /* No Pro exposure handle is required. Request 2b's own
       scene measurement while preserving the reversed-depth flag, the
       current frame's textures and GTA's history-reset decision. */
    const struct qs_frame *native=parameters;
    struct qs_frame frame;
    for (int i=0;i<6;i++) frame.texture[i]=native->texture[i];
    for (int i=0;i<15;i++) frame.constants[i]=native->constants[i];
    /* PSML 2b reads the enable bit at +104 and strength at +108. */
    frame.sharpness=__atomic_load_n(&qs.report.sharpness,__ATOMIC_RELAXED);
    frame.constants[14]=(frame.constants[14]&~8u) | (frame.sharpness ? 10u : 2u);
    const struct qs_frame *f=&frame;
#ifdef VI_QSSR_DEBUG
    /* Record values only. GTA owns the descriptors and the command buffer.
       No retained frame pointers or GPU readback. */
    for (int i=0;i<15;i++) qs.report.constants[i]=f->constants[i];
#endif
    /* Refuse aliased targets, a smaller allocation or a compressed
       destination. Leave these frames to the native pass. */
    for (int i=0;i<4;i++) {
        const uint32_t *t=f->texture[i];
        if (!t || !t[0] || (i && t[0]==f->texture[0][0]) ||
            ((t[1]>>30)|((t[2]&4095)<<2))+1!=(i?qs.report.view_w:qs.report.width) ||
            ((t[2]>>14)&16383)+1!=(i?qs.report.view_h:qs.report.height) ||
            (i<2 && ((t[1]>>20)&511)!=71)) return qs_skip();
#ifdef VI_QSSR_DEBUG
        for (int j=0;j<8;j++) qs.report.textures[i][j]=t[j];
#endif
    }
    if (f->texture[0][6] || f->texture[0][7]) return qs_skip();
    uintptr_t before=((const uintptr_t *)commands)[2];
    qs.report.command_offset=(uint32_t)(before-((const uintptr_t *)commands)[0]);
    qs.report.stage=3;
    int rc=qs.api.dispatch(context,commands,f);
    qs.report.stage=4;
    /* A success code alone cannot justify skipping the native dispatches. */
    uintptr_t span=((const uintptr_t *)commands)[2]-before;
    qs.report.command_bytes=span<=0x100000 ? (uint32_t)span : 0;
    if (!rc && !qs.report.command_bytes) return qs_skip();
    if (rc) {
        qs.report.error=rc;
        qs.report.phase=QS_DISPATCH;
    } else if (qs.report.phase!=QS_DISPATCH) {
        ++qs.report.frames;
        qs.report.phase=QS_DRAWING;
    }
    return rc;
}
