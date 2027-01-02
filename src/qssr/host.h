/* Base PS5 renderer, compiled once per supported GTA VI version. */
#include "game_build.h"
#include "qssr.h"
#include "exports.h"
#include "night.h"
#include "data_qssr.h"
struct qs_route { uint32_t site; uint8_t size,before[19],after[19]; };
#include "qssr_code.h"
#include "qssr_sizes.h"
#include "../padding.h"
#ifdef VI_QSSR_DEBUG
#define QS_TRACE(...) lg(__VA_ARGS__)
#else
#define QS_TRACE(...) ((void)0)
#endif
_Static_assert(sizeof qs_code <= QS_LIMIT-QS_CODE,"QSSR code exceeds reservation");
_Static_assert(sizeof qs_packets <= QS_PM4_END-QS_PM4,"QSSR frame code exceeds reservation");
static int qs_installed, qs_waiting;
#ifdef FG_PAD
static enum { FAR_NO, FAR_WAITING, FAR_IN_BLOCK, FAR_PROVEN } qs_far_state;
#endif
static const char *qs_module_path;
static struct qs_offsets qs_selected_offsets;
/* The night fix. Anything in doubt turns only this off: qs_night_why then says what it was. */
static const char *qs_night_why;
static uint32_t qs_night_at,qs_night_module;
static uint64_t qs_night_map;
static int qs_night_logged;
static uint32_t qs_module_sdk[2],qs_copy_sdk[2];
static uint64_t qs_sdk_at;
static const char *qs_own_path;
static int qs_wrong_firmware,qs_copy_there,qs_uses_copy;
static int64_t qs_launched;
static int64_t qs_say_again;   /* when to show the message about the matched file once more */
static int qs_fgng_absent;     /* FGNG is loaded, but left this launch alone */
static struct qs_report qs_last_report;
static int qs_last_phase;
static int64_t qs_next_check;
static int qs_announced;
static int64_t qs_no_menu_until;   /* the menu could not be added: say so, once QSSR's state is known */
static int64_t qs_change_until;
static int qs_change_target;
static const uint16_t qs_lines[]={QS_INPUT_LINES};
static int qs_input_choice,qs_sharpness;
static int qs_input_sent;
static int64_t qs_input_due,qs_input_until;
static uint64_t qs_prior_input;
static uint32_t qs_input_frames;
static void qs_restore_choice(int index);
static uint32_t qs_float_bits(float v) {
    uint32_t bits;
    memcpy(&bits,&v,sizeof v);
    return bits;
}
/* Rounded up like the game's own 2/3, because it truncates the resulting size. */
static uint32_t qs_output_bits(int lines) {
    return qs_float_bits(lines/2160.0f)+(lines==1800);
}
static uint64_t qs_size(int index) {
    uint32_t h=qs_lines[index];
    return ((uint64_t)qs_float_bits(h/2160.0f)<<32) | h;
}
static int qs_write_input(uint64_t size,uint64_t old) {
    uint64_t at=g_base+QS_STATE+offsetof(struct qs_state,input_request);
    if (qs_put(at,&size,sizeof size)) return 1;
    if (!g_own_gone) qs_put(at,&old,sizeof old);
    return 0;
}

static void qs_log_module(const char *path,const uint8_t digest[32]) {
    char hash[65];
    qs_hex(digest,hash);
    const struct qs_file *known=qs_known_file(hash);
    lg("Selected %s (%s) SHA-256 %s",path,known ? known->name : "not a file we know",hash);
    const uint32_t fw=kernel_get_fw_version();
    qs_wrong_firmware=known && fw && fw<known->from;
    if (qs_wrong_firmware)
        notify("This " QS_MODULE " is %s. It cannot load on firmware %x.%02x. Convert it for your firmware.",
               known->name,fw>>24,fw>>16&255);
}

/* Before the game loads the module: see that it may. */
static void qs_allow_module(const char *module) {
    char folder[64];
    const char *const paths[]={module,folder};
    snprintf(folder,sizeof folder,"%.*s",(int)(strrchr(module,'/')-module),module);
    for (int i=0;i<2;i++) {
        unsigned was;
        const enum qs_access now=qs_open_up(paths[i],&was);
        if (now==QS_ACCESS_UNKNOWN) lg("Permissions of %s: could not be read",paths[i]);
        else lg("Permissions of %s: %03o%s",paths[i],was,now==QS_ACCESS_FIXED ? ", changed to 777" :
                now==QS_ACCESS_FAILED ? ", could not be changed to 777" : "");
    }
}

/* Check the separate file once per game launch, including when a module of
   the same name is already loaded. Missing files are a normal stock launch. */
static void qs_begin_launch(const char *title) {
    qs_installed=qs_announced=qs_waiting=0;
#ifdef FG_PAD
    qs_far_state=FAR_NO;
#endif
    qs_last_phase=-1;
    qs_change_until=0;
    qs_next_check=0;
    qs_available=0;
    qs_night_why=NULL;
    qs_night_at=qs_night_module=0;
    qs_night_map=0;
    qs_night_logged=0;
    qs_module_path=NULL;
    qs_copy_there=qs_uses_copy=qs_fgng_absent=0;
    qs_say_again=qs_no_menu_until=0;
    qs_launched=now_ms();
    memset(&qs_last_report,0,sizeof qs_last_report);
    qs_selected_offsets=(struct qs_offsets){0};
    if (!game_title_known(title)) return;
    const char *selected=QS_MODULE_PATH;
    struct qs_module_info file;
    enum qs_module_result result=qs_verify_module(selected,QS_MODULE_BYTES,qs_module_sha256,&file);
    if (result!=QS_FILE_OK) {
        struct qs_module_info other;
        enum qs_module_result alt=qs_verify_module(QS_ALT_MODULE_PATH,QS_MODULE_BYTES,qs_module_sha256,&other);
        /* Prefer a tested revision in either folder. Break ties in favour of VI-QSSR. */
        if (alt==QS_FILE_OK || (alt==QS_FILE_UNTESTED && result!=QS_FILE_UNTESTED) ||
            result==QS_FILE_MISSING) {
            selected=QS_ALT_MODULE_PATH;
            file=other;
            result=alt;
        }
    }
    switch (result) {
    case QS_FILE_OK:
    case QS_FILE_UNTESTED:
        qs_module_path=selected;
        qs_selected_offsets=file.offsets;
        qs_available=1;
        qs_log_module(selected,file.sha256);
        qs_allow_module(selected);
        char label[48];
        memcpy(qs_module_sdk,file.sdk,sizeof qs_module_sdk);
        lg("Module label: %s",qs_sdk_text(qs_module_sdk,label));
        qs_own_path=selected;
        qs_sdk_at=file.sdk_at;
        qs_copy_there=qs_same_but_label(selected,QS_MATCH_PATH,qs_sdk_at,qs_copy_sdk);
        break;
    case QS_FILE_MISSING:
        notify("Missing " QS_MODULE ". Place it in " QS_DATA_DIR "/ or " QS_ALT_DIR "/.");
        break;
    case QS_FILE_UNREADABLE:
        notify("Cannot read %s. QSSR skipped.",selected);
        break;
    case QS_FILE_INVALID:
        notify("Incompatible %s. QSSR skipped.",selected);
        break;
    }
}

/* Install the adapter only before GTA builds its first graph. The game caches its provider
   separately from the capability mask, including during resolution changes. */
static int qs_early(void) {
    uint8_t pro, known, selected;
    uint32_t mask;
    uint64_t provider;
    return !g_late && !qs_read(g_base+QS_MODEL_KNOWN,&known,1) && known==1 &&
           !qs_read(g_base+QS_IS_PRO,&pro,1) && !pro &&
           !qs_read(g_base+QS_SELECTED,&selected,1) && !selected &&
           !qs_read(g_base+QS_CAPS,&mask,4) && !mask &&
           !qs_read(g_base+QS_PROVIDER,&provider,8) && !provider;
}

/* FGNG lowers the same ten budget values and expects to find them unchanged.
   It goes first, and our share comes off what it left. */
static int qs_beside_fgng;
static uint64_t qs_budget;
static int qs_is_pool(size_t i) { return i>=QS_POOL_START && i<QS_POOL_START+QS_POOL_COUNT; }
static uint64_t qs_stock_budget(void) {
    uint64_t v;
    memcpy(&v,qs_routes[QS_POOL_START].before,sizeof v);
    return v;
}
static const void *qs_expected(size_t i) {
    return qs_is_pool(i) ? (const void *)&qs_budget : qs_routes[i].before;
}
static int qs_read_budget(void) {
    const uint64_t stock=qs_stock_budget();
    if (qs_read(g_base+qs_routes[QS_POOL_START].site,&qs_budget,sizeof qs_budget)) return 0;
    if (qs_budget==stock) return 1;
    /* FGNG takes 1 GiB at most, in whole 2 MiB pages. */
    if (qs_beside_fgng && qs_budget<stock && stock-qs_budget<=(1ull<<30) && !(qs_budget&((2u<<20)-1))) return 1;
    lg("QSSR: unknown memory budget %llx",(unsigned long long)qs_budget);
    return 0;
}

static int qs_original(void) {
    if (!qs_read_budget()) return 0;
    for (size_t i=0;i<sizeof qs_routes/sizeof *qs_routes;i++) {
        const struct qs_route *r=&qs_routes[i];
        if (!qs_matches(g_base+r->site,qs_expected(i),r->size)) {
            lg("QSSR: incompatible renderer at %x",r->site);
            /* Only the render size route starts with a jump. */
            if (r->after[0]==0xe9 && qs_beside_fgng)
                notify("QSSR skipped: set FGNG's Launch Render Size to As shipped (render=0).");
            return 0;
        }
    }
    return 1;
}

/* The output is fixed at launch. Keep the same budget through live Off/On. */
static unsigned qs_pool_mib(const struct qs_state *state) {
    return state->output_lines==1440 ? QS_POOL_MIB : QS_POOL_4K_MIB;
}

#define QS_PIECES (sizeof qs_pieces/sizeof *qs_pieces)
static uint32_t qs_where[QS_PIECES];
static uint32_t qs_moved(unsigned p) { return qs_where[p]-qs_pieces[p].home; }
static void qs_shift(uint8_t *rel,uint32_t by) {
    uint32_t v;
    memcpy(&v,rel,4);
    v+=by;
    memcpy(rel,&v,4);
}
static int qs_put_piece(unsigned p) {
    uint8_t data[2048];
    const uint32_t home=qs_pieces[p].home;
    const size_t size=qs_pieces[p].size;
    if (size>sizeof data) return 0;
    memcpy(data,home>=QS_CODE && home<QS_CODE+sizeof qs_code ? qs_code+(home-QS_CODE) : qs_packets+(home-QS_PM4),size);
    for (size_t i=0;i<sizeof qs_fixups/sizeof *qs_fixups;i++)
        if (qs_fixups[i].piece==p)
            qs_shift(data+qs_fixups[i].at,(qs_fixups[i].to==255 ? 0 : qs_moved(qs_fixups[i].to))-qs_moved(p));
    return qs_put(g_base+qs_where[p],data,size);
}
#ifdef FG_PAD
/* Largest function first, each into the smallest gap that holds it. */
static int qs_fit(const uint8_t *used,int caves_too,unsigned margin) {
    static const struct { uint32_t at,size; } caves[]={FG_CAVES};
    enum { PAD=FG_PAD_END-FG_PAD };
    static uint8_t taken[PAD];
    uint8_t done[QS_PIECES]={0};
    memset(taken,0,sizeof taken);
    for (unsigned i=0;i<PAD;i++) if (used[i])
        for (unsigned j=i>margin?i-margin:0;j<=i+margin && j<PAD;j++) taken[j]=1;
    if (caves_too) for (unsigned i=0;i<sizeof caves/sizeof *caves;i++)
        memset(taken+(caves[i].at-FG_PAD),1,caves[i].size);
    for (unsigned n=0;n<QS_PIECES;n++) {
        unsigned p=QS_PIECES,best=0,room=0;
        for (unsigned i=0;i<QS_PIECES;i++)
            if (!done[i] && (p==QS_PIECES || qs_pieces[i].size>qs_pieces[p].size)) p=i;
        const unsigned size=qs_pieces[p].size;
        for (unsigned a=0,b;a<PAD;a=b+1) {
            for (b=a;b<PAD && !taken[b];b++) {}
            const unsigned from=(a+15)&~15u;
            if (from<b && b-from>=size && (!room || b-from<room)) best=from,room=b-from;
        }
        if (!room) return 0;
        memset(taken+best,1,size);
        qs_where[p]=FG_PAD+best;
        done[p]=1;
    }
    return 1;
}
#endif
/* Beside FGNG and its patches the padding can be too full for all of the adapter. Then
   only a short function goes there. It maps a block when the game starts up and holds
   the game until the adapter is in it. */
static int qs_with_leonida;             /* Leonida makes and fills the same block */
#ifdef FG_PAD
static uint32_t qs_wait_at;
static uint64_t qs_far_map;
#define QS_NEAR_TRIES 4
static int qs_fit_try(const uint8_t *used,unsigned from,unsigned to) {
    static const struct { uint8_t caves,margin; } tries[QS_NEAR_TRIES]={{1,16},{1,0},{0,16},{0,0}};
    for (unsigned t=from;t<to;t++)
        if (qs_fit(used,tries[t].caves,tries[t].margin)) return 1;
    return 0;
}
static int qs_far_room(const uint8_t *used) {
    static const struct qs_far blank={0};
    return !qs_with_leonida && own_absent() && qs_matches(g_base+QS_FAR,&blank,sizeof blank) &&
           (qs_far_map=own_mmap(g_pid))!=0 && pad_gap(used,sizeof qs_wait_code,&qs_wait_at);
}
static void qs_log_gaps(const uint8_t *used) {
    char text[256];
    size_t n=0;
    unsigned total=0,b;
    text[0]=0;
    for (unsigned a=0;a<FG_PAD_END-FG_PAD;a=b+1) {
        for (b=a;b<FG_PAD_END-FG_PAD && !used[b];b++) {}
        total+=b-a;
        if (b-a>=64 && n+20<sizeof text) n+=(size_t)snprintf(text+n,sizeof text-n," %x+%u",FG_PAD+a,b-a);
    }
    lg("QSSR: %u bytes free in the padding:%s",total,text);
}
#endif
static int qs_block_proven(void) {
#ifdef FG_PAD
    return qs_far_state==FAR_PROVEN;
#else
    return 0;
#endif
}
/* Before its place is looked for: is this the code whose two values it reads? */
static void qs_night_check(void) {
    for (size_t i=0;i<sizeof qs_night_checks/sizeof *qs_night_checks;i++)
        if (!qs_matches(g_base+qs_night_checks[i].site,qs_night_checks[i].bytes,qs_night_checks[i].size))
            qs_night_why="the game's code is different";
    if (!qs_night_map) qs_night_why="a function of the game was not found";
}
/* A free place in the padding that the adapter leaves, never one of a patch that is off now. */
static int qs_night_fit(void) {
    static const struct { uint32_t at,size; } caves[]={FG_CAVES};
    static uint8_t used[FG_PAD_END-FG_PAD];
    const unsigned size=sizeof qs_night_code;
    uint32_t at;
    if (qs_night_why) return 1;             /* nothing to place */
    if (qs_read(g_base+FG_PAD,used,sizeof used)) return 0;
    for (unsigned p=0;p<QS_PIECES;p++) memset(used+(qs_where[p]-FG_PAD),1,qs_pieces[p].size);
    if (!pad_gap(used,size,&at)) return 0;
    for (size_t i=0;i<sizeof caves/sizeof *caves;i++)
        if (caves[i].at<at+size && at<caves[i].at+caves[i].size) return 0;
    qs_night_at=at;
    return 1;
}
static void qs_night_put(void) {
    uint8_t code[sizeof qs_night_code];
    if (!qs_night_at) return;
    memcpy(code,qs_night_code,sizeof code);
    for (size_t i=0;i<sizeof qs_night_fixups/sizeof *qs_night_fixups;i++) qs_shift(code+qs_night_fixups[i],QS_NIGHT-qs_night_at);
    if (qs_put(g_base+qs_night_at,code,sizeof code)) return;
    qs_night_at=0;
    qs_night_why="its code could not be written";
}
/* Once the module is in the game, and before QSSR starts. */
static void qs_night_arm(void) {
    if (!qs_night_at || !qs_night_module) return;
    const intptr_t base=kernel_dynlib_mapbase_addr(g_pid,qs_night_module);
    if (base<=0 || !qs_matches((uint64_t)base+QS_FOLLOW_SITE,qs_follow_code,sizeof qs_follow_code)) {
        qs_night_why="this QSSR file is a different one";
        return;
    }
    const uint64_t page=qs_night_map,entry=g_base+qs_night_at;
    if (!qs_put(g_base+QS_STATE+offsetof(struct qs_state,night_page),&page,sizeof page) ||
        !qs_put(g_base+QS_STATE+offsetof(struct qs_state,night),&entry,sizeof entry)) qs_night_why="it could not be switched on";
}
/* 1 = QSSR has the page. words: what it did so far. */
static int qs_night_words(struct qs_night_words *words) {
    uint64_t at[2];
    _Static_assert(offsetof(struct qs_state,night_page)==offsetof(struct qs_state,night)+8,"the night fix's words");
    return !qs_read(g_base+QS_STATE+offsetof(struct qs_state,night),at,sizeof at) && at[0] && at[1] &&
           !qs_read(at[1]+offsetof(struct qs_night_slot,words),words,sizeof *words);
}
static void qs_night_log(const struct qs_report *r) {
    struct qs_night_words words;
    if (qs_night_logged || r->phase!=QS_DRAWING || r->frames<120) return;
    qs_night_logged=1;
    if (qs_night_why) lg("Night flicker fix: off, %s",qs_night_why);
    else if (!qs_night_words(&words)) lg("Night flicker fix: off, no memory for it, or this QSSR file is a different one");
    else if (!words.lit) lg("Night flicker fix: on, but the game's brightness was not found. QSSR measures it");
    else lg("Night flicker fix: on, QSSR uses the game's own brightness");
}
static void qs_night_note(void) {
    struct qs_night_words words;
    if (!qs_night_why && qs_night_words(&words))
        lg("Night flicker fix: used in %u frames, %u fresh starts, now %s",words.used,words.starts,words.lit ? "in use" : "not in use");
}
#define QS_NIGHT_NO_ROOM "there is no room for its code"
/* The adapter's usual place, or beside FGNG the free padding or a block. */
static int qs_place(void) {
    static const uint8_t blank_packets[sizeof qs_packets]={0};
    static const uint8_t blank_code[sizeof qs_code]={0};
    for (unsigned p=0;p<QS_PIECES;p++) qs_where[p]=qs_pieces[p].home;
    if (qs_matches(g_base+QS_PM4,blank_packets,sizeof blank_packets) &&
        qs_matches(g_base+QS_CODE,blank_code,sizeof blank_code)) {
        if (!qs_night_fit()) qs_night_why=QS_NIGHT_NO_ROOM;
        return 1;
    }
#ifdef FG_PAD
    static uint8_t used[FG_PAD_END-FG_PAD];
    if (!qs_beside_fgng || qs_read(g_base+FG_PAD,used,sizeof used)) return 0;
    /* Places of patches that are off now stay free if there is another way. */
    const int near=qs_fit_try(used,0,2);
    if (near && qs_night_fit()) return 1;
    if (qs_far_room(used)) {
        qs_far_state=FAR_WAITING;
        return 1;
    }
    if (!qs_night_why) qs_night_why=QS_NIGHT_NO_ROOM;
    if (near || qs_fit_try(used,2,QS_NEAR_TRIES)) return 1;
    lg("QSSR: no free place for its code");
    qs_log_gaps(used);
#endif
    return 0;
}

/* Refuse an FGNG version whose code uses our words. */
static int qs_fgng_overlaps(void) {
#ifdef FG_PAD
    static uint8_t code[FG_PAD_END-FG_PAD];
    if (!qs_beside_fgng || qs_read(g_base+FG_PAD,code,sizeof code)) return 0;
    for (uint32_t i=2;i+4<=sizeof code;i++) {
        int32_t rel;
        memcpy(&rel,code+i,4);
        const uint32_t to=FG_PAD+i+4+(uint32_t)rel;
        if ((code[i-1]&0xc7)==5 && to+4>=QS_STATE && to<QS_FAR+sizeof(struct qs_far)) {
            lg("QSSR: code at %x uses QSSR's place %x",FG_PAD+i,to);
            return 1;
        }
    }
#endif
    return 0;
}

#define QS_ROUTES (sizeof qs_routes/sizeof *qs_routes)
static int qs_put_pieces(void) {
    unsigned placed=0;
    while (placed<QS_PIECES && qs_put_piece(placed)) placed++;
    return placed==QS_PIECES;
}
/* Writes the routes from..to-1, or leaves all of them as they were. */
static int qs_put_routes(size_t from,size_t to,uint64_t budget) {
    for (size_t i=from;i<to;i++) {
        const struct qs_route *r=&qs_routes[i];
        uint8_t next[sizeof r->after];
        const void *value=next;
        memcpy(next,r->after,sizeof next);
        for (size_t f=0;f<sizeof qs_route_fixups/sizeof *qs_route_fixups;f++)
            if (qs_route_fixups[f].route==i) {
                const unsigned p=qs_route_fixups[f].piece;
                uint32_t by=qs_moved(p);
#ifdef FG_PAD
                if (qs_far_state==FAR_WAITING && i==QS_ROUTES-1) by=qs_wait_at-qs_pieces[p].home;
#endif
                qs_shift(next+qs_route_fixups[f].at,by);
            }
        if (qs_is_pool(i)) value=&budget;
        if ((!qs_is_pool(i) || r->size==sizeof budget) && qs_put(g_base+r->site,value,r->size)) continue;
        /* Include the attempted write: its readback may have failed. */
        for (size_t j=i+1;j>from && !g_own_gone;j--) {
            const struct qs_route *back=&qs_routes[j-1];
            if (!qs_put(g_base+back->site,qs_expected(j-1),back->size))
                lg("QSSR: failed restoring %x",back->site);
        }
        return 0;
    }
    return 1;
}
#ifdef FG_PAD
static int qs_put_waiting(void) {
    uint8_t code[sizeof qs_wait_code];
    struct qs_far words={0};
    memcpy(&words.map,&qs_far_map,sizeof words.map);
    memcpy(code,qs_wait_code,sizeof code);
    for (size_t i=0;i<sizeof qs_wait_fixups/sizeof *qs_wait_fixups;i++)
        qs_shift(code+qs_wait_fixups[i],QS_PM4-qs_wait_at);
    return qs_put(g_base+QS_FAR,&words,sizeof words) && qs_put(g_base+qs_wait_at,code,sizeof code);
}
#endif
static int qs_publish(const struct qs_state *state) {
    static const uint8_t blank_state[sizeof *state]={0};
    if (!qs_available || output_index((int)state->output_lines)<0) return 0;
    const uint64_t share=qs_stock_budget()-((uint64_t)qs_pool_mib(state)<<20);
    if (game_stop()) return 0;
    int ok=0;
    qs_night_check();
    if (qs_early() && qs_original() &&
        qs_matches(g_base+QS_STATE,blank_state,sizeof blank_state) && !qs_fgng_overlaps() && qs_place() &&
        qs_put(g_base+QS_STATE,state,sizeof *state)) {
#ifdef FG_PAD
        /* The memory budget has to be lowered now. The rest follows with the adapter. */
        if (qs_far_state==FAR_WAITING)
            ok=qs_put_waiting() && qs_put_routes(QS_POOL_START,QS_ROUTES,qs_budget-share);
        else
#endif
        {
            qs_night_put();
            qs_night_arm();
            ok=qs_put_pieces() && qs_put_routes(0,QS_ROUTES,qs_budget-share);
        }
    }
    game_cont();
    return ok;
}

#ifdef FG_PAD
/* The game is in the waiting code. Put the adapter in the block, or where it still fits,
   and let the game go on. Without a place for it the game starts as if QSSR was not there. */
static void qs_far_tick(void) {
    struct qs_far words;
    if (qs_read(g_base+QS_FAR,&words,sizeof words) || !words.mapped) return;
    const int block=words.mapped==g_base+QS_BLOCK && own_take();
    int placed=0,ok=0;
    if (!block) lg("QSSR: no block for its code (%llx)",(unsigned long long)words.mapped);
    if (game_stop()) return;
    if (block) {
        uint32_t at=QS_BLOCK_CODE;
        for (unsigned p=0;p<QS_PIECES;p++) {
            qs_where[p]=at;
            at=(at+qs_pieces[p].size+15)&~15u;
        }
        if (!qs_night_why) qs_night_at=at;
        placed=1;
    } else {
        static uint8_t used[FG_PAD_END-FG_PAD];
        placed=!qs_read(g_base+FG_PAD,used,sizeof used) && qs_fit_try(used,0,QS_NEAR_TRIES);
        if (!placed) qs_log_gaps(used);
        else if (!qs_night_fit()) qs_night_why=QS_NIGHT_NO_ROOM;
    }
    if (placed) {
        qs_night_put();
        qs_night_arm();
        size_t i=0;
        while (i<QS_POOL_START && qs_matches(g_base+qs_routes[i].site,qs_routes[i].before,qs_routes[i].size)) i++;
        if (i<QS_POOL_START) lg("QSSR: renderer changed at %x",qs_routes[i].site);
        else ok=qs_put_pieces() && qs_put_routes(0,QS_POOL_START,0);
    }
    /* The startup route is the last one. */
    const struct qs_route *start=&qs_routes[QS_ROUTES-1];
    uint32_t to;
    memcpy(&to,start->before+1,4);
    to+=start->site+5;
    for (size_t f=0;ok && f<sizeof qs_route_fixups/sizeof *qs_route_fixups;f++)
        if (qs_route_fixups[f].route==QS_ROUTES-1) to=qs_where[qs_route_fixups[f].piece];
    const uint64_t go=g_base+to;
    qs_put(g_base+QS_FAR+offsetof(struct qs_far,go),&go,sizeof go);
    game_cont();
    qs_far_state=ok && block ? FAR_IN_BLOCK : FAR_NO;
    if (ok) {
        lg("QSSR: its code is in %s",block ? "a block of its own" : "the padding");
        return;
    }
    qs_installed=qs_waiting=0;
    lg("QSSR: not activated, the game starts without it");
    notify("QSSR skipped. No room for its code beside FGNG. See payload.log.");
}
#endif

static int qs_exports(uint32_t module,struct qs_api *api) {
    /* Confirm the loader resolved the same eight functions we inspected. */
    intptr_t base=kernel_dynlib_mapbase_addr(g_pid,module);
    if (base<=0) return 0;
#define QS_BIND(name,nid,off) do { \
    intptr_t fn=kernel_dynlib_resolve(g_pid,module,nid); \
    if (fn<=base || fn-base!=qs_selected_offsets.rva[QS_IDX_##name]) { \
        lg("QSSR: unexpected export " #name); return 0; \
    } \
    api->name=(__typeof__(api->name))fn; \
} while (0);
    QS_PSML_EXPORTS(QS_BIND)
#undef QS_BIND
    return 1;
}

/* FGNG stops the game for its launch writes. Wait until they are done and the
   game runs again, so our own SIGCONT does not come first. */
#ifndef FG_WAIT_MS
#define FG_WAIT_MS 3000
#endif
static void qs_after_fgng(void) {
#ifdef FG_LAUNCH
    static const uint64_t magic=0x32484e55414c474eull; /* "NGLAUNH2" */
    qs_beside_fgng=fgng_running();
    if (!qs_beside_fgng) return;
    for (int64_t until=now_ms()+FG_WAIT_MS;now_ms()<until && !own_gone(g_pid);usleep(1000)) {
        uint64_t seen=0,slot=0;
        if (!qs_read(g_base+FG_LAUNCH,&seen,sizeof seen) && seen==magic &&
            !qs_read(g_base+FG_SLOT,&slot,sizeof slot) &&
            slot>=g_base+FG_PAD && slot<g_base+FG_PAD_END && game_running(g_pid)) {
            lg("FGNG is in this game. QSSR goes in after it");
            return;
        }
        if (!qs_early()) break;
    }
    qs_fgng_absent=1;
    lg("FGNG is loaded but not in this game");
#endif
}

#define FG_STATUS "/data/ps5-fg-ng/status.txt"
/* For payload.log, once the module is settled, so that it cannot hold up the start. */
static void qs_log_fgng(void) {
    if (!fgng_running()) {
        lg("FGNG is not loaded");
        return;
    }
    char version[48];
    FILE *f=fopen(FG_STATUS,"r");
    lg("FGNG version %s",qs_fgng_version(f,version) ? version : "unknown");
    if (f) fclose(f);
}

/* The game's own SDK version is in its process parameters: a size, "ORBI", a count, then the same
   pair as in a module. They are at the end of the read-only data that starts with the imports, where
   FGNG's slot is. 01.002.001 has them at a3ed980. Only that area is read, never code. */
static int qs_game_label(uint32_t out[2]) {
    static uint32_t page[1024];
    for (uint32_t at=FG_SLOT&~4095u;at<(FG_SLOT&~4095u)+0x10000;at+=sizeof page) {
        if (qs_read(g_base+at,page,sizeof page)) continue;
        for (unsigned i=0;i+6<=sizeof page/sizeof *page;i+=2) {
            if (page[i+2]!=0x4942524f || page[i+1] || page[i]<0x20 || page[i]>0x200 || !page[i+5]) continue;
            out[0]=page[i+4];
            out[1]=page[i+5];
            return 1;
        }
    }
    return 0;
}
static int qs_same_label(const uint32_t a[2],const uint32_t b[2]) { return a[0]==b[0] && a[1]==b[1]; }
/* Before the start: take the copy made for this game, if there is one. When the game's label
   cannot be read yet, the copy is still the better guess, because the own file was refused. */
static void qs_choose_copy(void) {
    uint32_t sdk[2]={0};
    char copy[48],game[48];
    if (!qs_copy_there) return;
    if (qs_game_label(sdk) && !qs_same_label(sdk,qs_copy_sdk)) {
        lg("Not using " QS_MATCH_PATH ": its label is %s, the game's is %s",qs_sdk_text(qs_copy_sdk,copy),qs_sdk_text(sdk,game));
        return;
    }
    qs_uses_copy=1;
    qs_module_path=QS_MATCH_PATH;
    lg("Using " QS_MATCH_PATH " (your file with the label %s)",qs_sdk_text(qs_copy_sdk,copy));
}
#define QS_MATCHED_WORDS "QSSR file matched to your game. Let GTA VI load fully, then restart it."
/* Once the module is settled. If only the label kept it out, make the copy for the next launch. */
static void qs_check_labels(void) {
    uint32_t sdk[2]={0};
    char game[48],module[48];
    struct qs_report r;
    const uint32_t *used=qs_uses_copy ? qs_copy_sdk : qs_module_sdk;
    const int found=qs_game_label(sdk);
    lg("Game label: %s",qs_sdk_text(sdk,game));
    if (qs_read(g_base+QS_STATE,&r,sizeof r) || (uint32_t)r.error!=0x80020063) return;
    lg("QSSR: the PS5 refused the module's label. Module: %s. Game: %s",qs_sdk_text(used,module),game);
    if (!found || !qs_sdk_at) lg("No matched copy made: a label could not be read");
    else if (qs_same_label(used,sdk)) {
        lg("No matched copy made: the labels are the same already");
        if (qs_uses_copy) notify("The PS5 refused the matched QSSR file too. See payload.log.");
    } else if (qs_wrong_firmware) lg("No matched copy made: this file is for a newer firmware");
    else if (qs_make_matched(qs_own_path,qs_sdk_at,sdk)) {
        lg("Made " QS_MATCH_PATH " from %s with the label %s",qs_own_path,game);
        notify(QS_MATCHED_WORDS);
        qs_say_again=now_ms()+20000;
    } else notify("Could not write " QS_MATCH_PATH ".");
}
/* Now and then, so that a log which ends suddenly still says how it was going. */
#define QS_NOTE_MS 300000
static int64_t qs_next_note,qs_next_look;
static void qs_say_report(const char *what,int64_t now) {
    const struct qs_report *r=&qs_last_report;
    lg("%s %lld min %lld s. QSSR %s, %ux%u to %ux%u, %u frames drawn, %u kept TAA, %u display rebuilds, %u MiB, rc %x",what,
       (long long)((now-qs_launched)/60000),(long long)((now-qs_launched)/1000%60),r->active ? "on" : "off",r->view_w,r->view_h,r->width,r->height,
       r->frames,r->skipped,r->rebuilds,(unsigned)((r->bytes+0xfffff)>>20),(unsigned)r->error);
}
static void qs_log_fgng_state(void) {
    char text[512];
    FILE *f=fgng_running() ? fopen(FG_STATUS,"r") : NULL;
    if (f && qs_fgng_state(f,text,sizeof text)) lg("FGNG: %s",text);
    if (f) fclose(f);
}
/* FGNG skips one launch after a game that ended before it had shown 300 frames. */
static void qs_say_skipped(void) {
    if (!qs_fgng_absent) {
        notify("QSSR skipped. Start before GTA VI with stock resolution.");
        return;
    }
    notify("FGNG skipped this launch, so QSSR is off too. Close GTA VI and start it again.");
    usleep(2000000);                     /* FGNG writes its reason meanwhile */
    qs_log_fgng_state();
}
static void qs_note(int64_t now) {
    if (qs_say_again && now>=qs_say_again) {
        qs_say_again=0;
        notify(QS_MATCHED_WORDS);
    }
    if (now<qs_next_look) return;
    qs_next_look=now+5000;
    struct qs_report r;
    if (qs_read(g_base+QS_STATE,&r,sizeof r)) return;
    qs_last_report=r;
    if (now<qs_next_note) return;
    qs_next_note=now+QS_NOTE_MS;
    qs_say_report("Running",now);
    qs_night_note();
    qs_log_fgng_state();
}
/* What the game and FGNG left, and what QSSR took. */
static void qs_log_memory(void) {
    const uint64_t stock=qs_stock_budget()>>20,left=qs_budget>>20;
    const uint64_t share=stock-(settings.output==1440 ? QS_POOL_MIB : QS_POOL_4K_MIB);
    lg("Graphics memory budget: %llu MiB, %llu after other mods, %llu after QSSR",
       (unsigned long long)stock,(unsigned long long)left,(unsigned long long)(left-share));
}
static void qs_settled(int64_t now) {
    qs_log_fgng();
    qs_log_memory();
    qs_check_labels();
    qs_next_look=now;
    qs_next_note=now+60000;
}

/* A function of the game's libkernel, whichever of the three it has. */
static intptr_t qs_game_call(const char *name) {
    static const char *const libs[]={"libkernel.sprx","libkernel_web.sprx","libkernel_sys.sprx"};
    intptr_t at=0;
    for (size_t i=0;at<=0 && i<sizeof libs/sizeof *libs;i++) {
        uint32_t kernel=0;
        if (!kernel_dynlib_handle(g_pid,libs[i],&kernel) && kernel) at=kernel_dynlib_dlsym(g_pid,kernel,name);
    }
    return at;
}
static int64_t qs_sizes_at;
/* Which of the conditions of qs_early was not met. */
static void qs_say_why(void) {
    uint8_t known=0,pro=0,selected=0;
    uint32_t mask=0;
    uint64_t provider=0;
    if (qs_read(g_base+QS_MODEL_KNOWN,&known,1) || qs_read(g_base+QS_IS_PRO,&pro,1) || qs_read(g_base+QS_SELECTED,&selected,1) ||
        qs_read(g_base+QS_CAPS,&mask,4) || qs_read(g_base+QS_PROVIDER,&provider,8)) {
        lg("Reason: the game's memory could not be read");
        return;
    }
    lg("Reason: %s (late %d, model known %u, Pro %u, upscaler chosen %u, mask %x, provider %s)",
       known==1 && pro ? "this is a PS5 Pro" : g_late ? "VI.QSSR was loaded too long after the game started" :
       known!=1 ? "the game did not get far enough in time" : "the game had already chosen its upscaler, or another mod did",
       g_late,known,pro,selected,mask,provider ? "set" : "empty");
}
static void qs_start(void) {
    if (!qs_available) return;
    qs_choose_copy();
    struct qs_state state={.label="MainCTX"};
    memcpy(state.module,qs_module_path,strlen(qs_module_path)+1);
    state.start_disabled=!settings.enabled;
    qs_input_choice=input_index(settings.input);
    if (qs_input_choice<0) return;
    qs_sharpness=settings.sharpness;
    qs_sizes_at=0;
    qs_input_due=qs_input_sent=0;
    state.input_request=qs_size(qs_input_choice);
    state.report.sharpness=qs_float_bits(qs_sharpness/100.0f);
    state.output_lines=settings.output;
    state.output_scale=qs_output_bits(settings.output);
    state.report.sharp=(uint8_t)settings.textures;
    QS_TRACE("QSSR: %up to %up, start %s",state.input_lines,state.output_lines,state.start_disabled?"TAA":"QSSR");
    if (!qs_early()) {
        lg("QSSR: requires base PS5 before renderer selection, leaving game settings unchanged");
        qs_say_why();
        return;
    }
    uint32_t module=0;
    const intptr_t sleep=qs_game_call("sceKernelUsleep");
    if (sleep<=0) { lg("QSSR: timer unavailable"); return; }
    state.sleep_us=(__typeof__(state.sleep_us))sleep;
    int loaded=!kernel_dynlib_handle(g_pid,QS_MODULE,&module) && module;
    if (!loaded) {
        QS_TRACE("QSSR: loading %s",state.module);
        const intptr_t start=qs_game_call("sceKernelLoadStartModule");
        if (start<=0) {
            lg("QSSR: game module API unavailable");
            return;
        }
        state.start_module=(__typeof__(state.start_module))start;
    } else {
        if (!qs_exports(module,&state.api)) {
            qs_available=0;
            notify("Loaded QSSR exports differ from the selected PRX. QSSR skipped.");
            return;
        }
        state.report.module=module;
        state.report.linked=1;
        qs_night_module=module;
    }
    const intptr_t map=qs_game_call("sceKernelMapDirectMemory");
    qs_night_map=map>0 ? (uint64_t)map : 0;
    /* Last: the game must not read its budget between FGNG's writes and ours. */
    qs_after_fgng();
    qs_installed=qs_publish(&state);
    if (qs_installed)
        QS_TRACE("QSSR: %up graphics pool %u MiB, %u budget sites verified",
           state.output_lines,qs_pool_mib(&state)-(unsigned)((qs_stock_budget()-qs_budget)>>20),QS_POOL_COUNT);
    qs_waiting=qs_installed && !loaded;
#ifdef FG_PAD
    if (qs_installed && qs_far_state==FAR_WAITING) {
        lg("QSSR: its code gets a block of its own when the game starts up");
        qs_waiting=1;
    }
#endif
    if (!qs_installed) lg("QSSR: renderer busy or changed, no activation");
}

/* Only a settled TAA provider can accept a display rebuild. */
static int qs_provider_mode(void) {
    uint8_t selected, ready, flags[3];
    uint32_t current;
    uint8_t active;
    uint64_t provider;
    if (qs_read(g_base+QS_REFRESH,flags,sizeof flags) || flags[0] || flags[1] || flags[2] ||
        qs_read(g_base+QS_RENDER_READY,&ready,1) || ready!=1 ||
        qs_read(g_base+QS_SELECTED,&selected,1) || selected!=1 ||
        qs_read(g_base+QS_STATE+offsetof(struct qs_report,active),&active,1) ||
        qs_read(g_base+QS_CURRENT,&current,4) ||
        qs_read(g_base+QS_PROVIDER,&provider,8)) return -1;
    if (current==6 && provider==g_base+QS_TAA && active<=1) return active;
    return -1;
}

static int qs_set_textures(int on) {
    const uint8_t want=(uint8_t)on;
    return qs_installed && !qs_put(g_base+QS_STATE+offsetof(struct qs_report,sharp),&want,1) ? -1 : 0;
}

static int qs_set_sharpness(int value) {
    if ((unsigned)value>100) return -1;
    uint32_t bits=qs_float_bits(value/100.0f);
    uint64_t at=g_base+QS_STATE+offsetof(struct qs_report,sharpness);
    if (qs_installed && !qs_put(at,&bits,sizeof bits)) {
        uint32_t old=qs_float_bits(qs_sharpness/100.0f);
        if (!g_own_gone) qs_put(at,&old,sizeof old);
        return -1;
    }
    qs_sharpness=value;
    return 0;
}

/* A resolution request never modifies the active view. GTA latches the
   pair at its normal resize callback, just before recalculating sizes. */
static int qs_stage_input(int index,int64_t now) {
    if ((unsigned)index>=QS_INPUT_COUNT) return -1;
    if (!qs_installed || qs_waiting) return -1;
    struct qs_report r;
    if (qs_read(g_base+QS_STATE,&r,sizeof r)) return -1;
    if (!r.enabled || r.error) {
        qs_input_choice=index;
        notify("QSSR unavailable this session (%u, %x). Input applies on restart.",r.phase,(unsigned)r.error);
        return 0;
    }
    if (qs_input_sent || qs_change_until || r.active!=r.requested) {
        notify("QSSR input busy. Try again after resuming.");
        return -2;
    }
    uint64_t pending=qs_size(index);
    if (!qs_write_input(pending,qs_size(qs_input_choice))) return -1;
    qs_input_choice=index;
    /* No display reset on TAA. The next On picks up the latest choice. */
    qs_input_due=r.active && pending!=r.input_pair ? now+1300 : 0;
    qs_input_until=qs_input_due ? qs_input_due+12000 : 0;
    qs_prior_input=r.input_pair;
    qs_input_frames=r.frames;
    qs_next_check=0;
    return 0;
}
static void qs_size_tick(const struct qs_report *r,int64_t now) {
    if (!qs_input_due || now<qs_input_due || qs_change_until) return;
    uint64_t wanted=qs_size(qs_input_choice);
    int mode=qs_provider_mode();
    if (mode==0 || (mode==1 && r->input_pair==wanted && r->phase==QS_DRAWING &&
        r->view_h==r->input && r->view_w==r->input*16/9 && r->frames!=qs_input_frames)) {
        if (mode) lg("QSSR: input active at %ux%u to %ux%u",r->view_w,r->view_h,r->width,r->height);
        qs_input_sent=0;
        qs_input_due=0;
        return;
    }
    /* Pause-only passes don't produce a new scene to confirm. */
    if (qs_input_sent && !r->error && (r->phase==QS_AUX ||
        (r->phase==QS_BOUND && r->input_pair==wanted && !r->stage))) {
        qs_input_until=now+12000;
        return;
    }
    if (now<qs_input_until && !r->error) {
        if (mode!=1 || qs_input_sent || r->input_pair==wanted) return;
        qs_input_frames=r->frames;
        qs_input_sent=1;
        lg("QSSR: changing the input to %up",(unsigned)qs_lines[qs_input_choice]);
        uint8_t request=1;
        if (qs_put(g_base+QS_REFRESH,&request,1)) return;
        /* The renderer can consume the flag before our readback. */
        struct qs_report after;
        if (g_own_gone || qs_read(g_base+QS_STATE,&after,sizeof after) ||
            after.input_pair==wanted || after.rebuilds!=r->rebuilds) return;
    }
    /* Never spam retries or resize over a busy reset. Keep Off available. */
    qs_input_sent=0;
    qs_input_due=0;
    if (g_own_gone || !qs_write_input(qs_prior_input,wanted)) {
        if (!g_own_gone) notify("QSSR input unconfirmed. Switch QSSR off.");
        return;
    }
    for (int i=0;i<QS_INPUT_COUNT;i++) if (qs_size(i)==qs_prior_input) {
        qs_input_choice=i;
        qs_restore_choice(i);
        break;
    }
    if (mode==1 && !r->error && r->input_pair!=qs_prior_input) {
        uint8_t reset=1;
        qs_put(g_base+QS_REFRESH,&reset,1);
    }
    notify("QSSR input unconfirmed. Previous setting restored. Switch QSSR off if needed.");
}

static int qs_mode(void) {
    if (!qs_installed || qs_waiting) return -1;
    if (qs_change_until) return qs_change_target;
    uint8_t enabled=0;
    if (qs_read(g_base+QS_STATE,&enabled,1) || !enabled) return -1;
    return qs_provider_mode();
}
static int qs_request(int target,int64_t now) {
    struct qs_report r;
    if (target!=0 && target!=1) return -1;
    if (!qs_installed || qs_waiting) {
        notify("QSSR: restart GTA VI to apply this setting.");
        return 0;
    }
    if (qs_read(g_base+QS_STATE,&r,sizeof r)) return -1;
    if (!r.enabled) {
        notify("QSSR unavailable this session (%u, %x). Setting applies on restart.",r.phase,(unsigned)r.error);
        return 0;
    }
    int mode=qs_provider_mode();
    if (mode<0 || qs_change_until || r.active!=mode || r.requested!=mode ||
        (target && r.error)) {
        notify("QSSR: renderer busy or unavailable. See payload.log.");
        return -2;
    }
    if (mode==target) return 0;
    uint64_t addr=g_base+QS_STATE+offsetof(struct qs_report,requested);
    uint8_t value=(uint8_t)target, request=1;
    if (!qs_put(addr,&value,1)) {
        if (!g_own_gone) qs_put(addr,&r.requested,1);
        return -1;
    }
    /* GTA can consume the flag before the write is read back. */
    if (!qs_put(g_base+QS_REFRESH,&request,1)) {
        struct qs_report after;
        if (g_own_gone || qs_read(g_base+QS_STATE,&after,sizeof after)) return -1;
        if (after.active!=value) {
            qs_put(addr,&r.requested,1);
            return -1;
        }
    }
    if (!target) qs_input_due=qs_input_sent=0;
    qs_change_until=now+12000;
    qs_change_target=target;
    qs_next_check=0;
    QS_TRACE("QSSR: requested live %s, rebuild count %u",target?"QSSR":"TAA",r.rebuilds);
    return 0;
}
/* The sizes GTA really uses after a switch, for payload.log. */
static void qs_log_sizes(int64_t now) {
    if (!qs_sizes_at || now<qs_sizes_at) return;
    qs_sizes_at=0;
    uint32_t size[4];
    const int mode=qs_provider_mode();
    if (mode>=0 && !qs_read(g_base+QS_TAA+17*4,size,sizeof size))
        lg("QSSR: switched %s, %ux%u to %ux%u",mode ? "on" : "off",size[0],size[1],size[2],size[3]);
}
static void qs_follow_change(const struct qs_report *r,int64_t now) {
    if (!qs_change_until) return;
    int mode=qs_provider_mode();
    if (mode==qs_change_target && mode==r->active &&
        (mode ? r->phase==QS_DRAWING : r->phase==QS_STANDBY)) {
        qs_sizes_at=now+1500;
        qs_change_until=0;
    } else if (now>=qs_change_until) {
        /* Cancel a pending change only if the old renderer is still stable.
           Don't queue another rebuild on a deferred frame. */
        if (mode>=0 && mode!=qs_change_target && r->active==mode && !g_own_gone)
            qs_put(g_base+QS_STATE+offsetof(struct qs_report,requested),&r->active,1);
        lg("QSSR: unconfirmed switch, provider %d, active %u, phase %u, rebuilds %u",
           mode,r->active,r->phase,r->rebuilds);
        notify("Renderer switch unconfirmed. See payload.log.");
        qs_change_until=0;
    }
}
#ifdef VI_QSSR_DEBUG
/* The high width bits end at 11. Bits 12 and 13 are padding
   before the height field. Both sizes are stored minus one. */
static unsigned qs_surface_width(const uint32_t *t) {
    return ((t[1]>>30)|((t[2]&4095)<<2))+1;
}
static unsigned qs_surface_height(const uint32_t *t) {
    return ((t[2]>>14)&16383)+1;
}
static void qs_frame_log(const struct qs_report *r) {
    lg("QSSR: map history copies %u, status %u",r->snapshots,r->snapshot_status);
    lg("QSSR: TAA recorded %u words, retained %u, reason %x, PSML compute packets %u",
       r->words,r->retained,r->reason,r->launches);
    const uint32_t *p=r->constants;
    lg("QSSR: scene %ux%u, exposure %x, jitter %x/%x, planes %x/%x, reset %x, flags %x, command delta %u",
       p[3],p[4],p[0],p[5],p[6],p[11],p[12],p[13],p[14],r->command_bytes);
    for (int i=0;i<4;++i) {
        const uint32_t *t=r->textures[i];
        unsigned w=qs_surface_width(t), h=qs_surface_height(t);
        lg("QSSR: surface %d %ux%u format %u words %x %x %x %x %x %x %x %x",
           i,w,h,(t[1]>>20)&511,t[0],t[1],t[2],t[3],t[4],t[5],t[6],t[7]);
    }
}
#endif
/* The two numbers are those of "phase ... failed, rc ..." in the log, so a photo of the message is enough. */
static void qs_say_unavailable(const struct qs_report *r) {
    const int denied=(uint32_t)r->error==0x8002000d;
    if (denied)
        lg("QSSR: the PS5 refused to load the file: permission denied. %s and its folder should be set to 777",qs_module_path);
    if (r->phase==QS_DIMENSIONS && r->error==-2)
        lg("QSSR: a size does not fit. Game canvas %ux%u, input %up, output %dp",r->canvas_w,r->canvas_h,r->input,settings.output);
    notify("QSSR unavailable (%u, %x)%s. GTA VI kept TAA. See payload.log.",r->phase,(unsigned)r->error,denied ? ": permission denied" : "");
}
/* Without the menu, QSSR still runs with the settings read at launch. Tell people
   what it does and where to change it. After VI.QSSR's own menu fallback. */
static void qs_no_menu(int64_t now) {
    lg("Display > Upscaling could not be added. QSSR uses " QS_SETTINGS_PATH " as it was at launch");
    qs_no_menu_until=now+10000;
    qs_next_check=0;
}
static void qs_say_no_menu(const struct qs_report *r,int64_t now) {
    if (!qs_no_menu_until) return;
    const int failed=r->error || r->phase==QS_UNAVAILABLE || r->phase==QS_SELECTED_EARLY || r->phase==QS_DISPATCH;
    const int drawing=r->enabled && r->active && r->phase==QS_DRAWING && r->frames;
    const int off=r->enabled && r->phase==QS_STANDBY;
    if (!failed && !drawing && !off && now<qs_no_menu_until) return;   /* still starting */
    qs_no_menu_until=0;
    if (failed)
        notify("No QSSR menu this time, and QSSR is not running. See payload.log.");
    else if (off)
        notify("No QSSR menu this time. QSSR is off. To turn it on, set QSSR=On in " QS_SETTINGS_PATH " and restart GTA VI.");
    else
        notify("No QSSR menu this time. %s %dp to %dp. To change it, edit " QS_SETTINGS_PATH " and restart GTA VI.",
               drawing ? "QSSR is on," : "QSSR is set to",settings.input,settings.output);
}
static void qs_tick(int64_t now) {
    if (!qs_installed || (!qs_waiting && now<qs_next_check)) return;
#ifdef FG_PAD
    if (qs_far_state==FAR_WAITING) {
        qs_far_tick();
        return;
    }
#endif
    struct qs_report r;
    if (qs_read(g_base+QS_STATE,&r,sizeof r)) return;
#ifdef FG_PAD
    if (qs_far_state==FAR_IN_BLOCK) {
        struct qs_far words;
        if (r.phase!=QS_IDLE) {
            qs_far_state=FAR_PROVEN;
            if (r.linked) qs_waiting=0;     /* the module was there already */
            if (!own_proven()) lg("Own block: proof mark not written");
        } else if (!qs_read(g_base+QS_FAR,&words,sizeof words) && words.left) {
            qs_far_state=FAR_NO;
            qs_waiting=0;
            lg("QSSR: the game did not wait for its code");
            notify("QSSR unavailable this session. Restart GTA VI.");
            return;
        }
    }
#endif
    if (qs_waiting && r.phase==QS_LINKING && r.module>0 && !r.linked) {
        /* Publish the API only after all eight exports pass validation. */
        struct qs_api api={0};
        uint32_t result=2;
        if (qs_exports((uint32_t)r.module,&api) &&
            qs_put(g_base+QS_STATE+offsetof(struct qs_state,api),&api,sizeof api)) {
            result=1;
            qs_night_module=(uint32_t)r.module;
            qs_night_arm();
        }
        if (!qs_put(g_base+QS_STATE+offsetof(struct qs_report,linked),&result,sizeof result))
            lg("QSSR: could not acknowledge PSML exports");
        QS_TRACE("QSSR: PSML 2b module %x, exports %s",r.module,result==1?"verified":"unavailable");
        qs_waiting=0;
        qs_next_check=0;
        return;
    }
    qs_say_no_menu(&r,now);
    if (r.phase==QS_SELECTED_EARLY || r.phase==QS_UNAVAILABLE || r.phase==QS_DRAWING ||
        (r.phase>=QS_DIMENSIONS && r.phase<=QS_CONTEXT_CREATE && r.error)) qs_waiting=0;
    qs_follow_change(&r,now);
    qs_log_sizes(now);
    int pending=qs_change_until!=0;
    qs_size_tick(&r,now);
    pending=pending || qs_input_due;
    qs_next_check=now+(pending ? 250 : 1000);
    if (r.phase==QS_BOUND && r.active && qs_change_until)
        QS_TRACE("QSSR: first frame stage %u, view %ux%u",r.stage,r.view_w,r.view_h);
    qs_night_log(&r);
    if (r.phase==qs_last_phase) {
#ifdef VI_QSSR_DEBUG
        if (r.phase==QS_DRAWING && qs_announced==1 && r.frames>=120) {
            lg("QSSR: sustained dispatches %u, view %ux%u, output %ux%u",r.frames,r.view_w,r.view_h,r.width,r.height);
            lg("QSSR: TAA bypasses %u, native extra passes %u, rejected %u",r.bypasses,r.aux_frames,r.skipped);
            qs_frame_log(&r);
            qs_announced=2;
        }
#endif
        return;
    }
    qs_last_phase=r.phase;
#ifdef VI_QSSR_DEBUG
    if (r.phase==QS_BOUND || r.phase==QS_STANDBY || r.phase==QS_DRAWING || r.phase==QS_SKIPPED) {
        uint64_t handle=0;
        if (!qs_read(g_base+QS_EXPOSURE,&handle,sizeof handle))
            lg("QSSR: native exposure handle %s, frame stage %u",handle?"present":"absent",r.stage);
    }
    if (r.phase>=QS_DIMENSIONS)
        lg("QSSR: initial canvas %ux%u, settings %up to %up, view %ux%u",
           r.canvas_w,r.canvas_h,r.input,r.height,r.view_w,r.view_h);
    lg("QSSR: phase %u, %ux%u, context %llu bytes, rc %x, successful dispatches %u",
       r.phase,r.width,r.height,(unsigned long long)r.bytes,(unsigned)r.error,r.frames);
    lg("QSSR: TAA bypasses %u, native extra passes %u, rejected %u",r.bypasses,r.aux_frames,r.skipped);
    if ((r.phase==QS_DRAWING && r.frames) || r.phase==QS_SKIPPED) qs_frame_log(&r);
#else
    if (r.error) lg("QSSR: phase %u failed, rc %x",r.phase,(unsigned)r.error);
#endif
    if (!qs_announced && r.phase==QS_DRAWING && r.frames) {
        qs_announced=1;
        lg("QSSR: active at %ux%u to %ux%u",r.view_w,r.view_h,r.width,r.height);
    } else if (r.phase==QS_AUX) {
        QS_TRACE("QSSR: native pass required for the auxiliary target");
    } else if (r.phase==QS_SKIPPED) {
        QS_TRACE("QSSR: kept TAA, skipped %u incompatible frames",r.skipped);
        if (!qs_announced) notify("QSSR: frame rejected. Kept TAA.");
        qs_change_until=0;
    } else if (r.phase==QS_STANDBY) {
        QS_TRACE("QSSR: TAA active, context on standby");
    } else if (r.phase==QS_SELECTED_EARLY) {
        lg("QSSR: renderer already selected, leaving the current provider in place");
    } else if (r.phase==QS_DISPATCH) {
        notify("QSSR: dispatch failed. Switch QSSR off under Display > Upscaling, or set QSSR=Off in settings.txt.");
    } else if (r.phase==QS_ALLOCATE && r.error) {
        notify("QSSR memory allocation failed. GTA VI kept TAA. See payload.log.");
    } else if (r.phase==QS_UNAVAILABLE) {
        lg("QSSR: PSML unavailable, module %x, link %u, rc %x",r.module,r.linked,(uint32_t)r.error);
        if (r.linked==2) notify("QSSR export check failed. GTA VI kept TAA.");
        else qs_say_unavailable(&r);
    } else if (!r.enabled && r.error && r.phase>=QS_DIMENSIONS && r.phase<=QS_CONTEXT_CREATE) {
        qs_say_unavailable(&r);
    }
}
