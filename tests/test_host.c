/* Test the generated renderer table on mock memory. No PS5 connection. */
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#ifdef _MSC_VER
typedef int pid_t;
#endif
#include "data_qssr.h"
#include "qssr/qssr.h"
#include "qssr/exports.h"
#include "settings.h"
#include "qssr/files.h"
static uint32_t firmware;
static uint32_t kernel_get_fw_version(void) { return firmware; }
static int g_late,g_own_gone,g_pid,stopped,writes,fail,model,live,bad_symbol,pro;
static int checked,preloaded,qs_available,reads,lookups,stops,notice_count;
static enum qs_module_result file_result,alt_result;
static char notice[256];
static int moved;
static enum qs_module_result qs_verify_module(const char *path,size_t n,const uint8_t digest[32],struct qs_module_info *out) {
    assert(n==927818 && digest[0]==0x3e && digest[31]==0x18);
    ++checked;
    int primary=!strcmp(path,"/data/VI-QSSR/libScePsmlMfsr2b.prx");
    assert(primary || !strcmp(path,"/data/QSSR/libScePsmlMfsr2b.prx"));
    enum qs_module_result result=primary ? file_result : alt_result;
    out->offsets=qs_reference;
    out->sdk[0]=0x9040001; out->sdk[1]=0x4000031; out->sdk_at=0xb1f88;
    memset(out->sha256,primary ? 0xab : 0x04,sizeof out->sha256);
    if (result==QS_FILE_UNTESTED) out->offsets.rva[QS_IDX_dispatch]+=primary ? 0x220 : 0x440;
    return result;
}
static uint64_t g_base;
static int copy_there,copies,copy_fails;
static uint32_t copy_sdk[2];
static char copied_from[64];
static int qs_same_but_label(const char *own,const char *copy,uint64_t at,uint32_t label[2]) {
    assert(!strcmp(copy,"/data/VI-QSSR/matched/libScePsmlMfsr2b.prx") && strcmp(own,copy) && at==0xb1f88);
    memcpy(label,copy_sdk,8);
    return copy_there;
}
static int qs_make_matched(const char *own,uint64_t at,const uint32_t label[2]) {
    assert(at==0xb1f88);
    ++copies;
    if (copy_fails) return 0;
    snprintf(copied_from,sizeof copied_from,"%s",own);
    memcpy(copy_sdk,label,8);
    return copy_there=1;
}
#ifdef FG_PAD
static unsigned char pad[FG_PAD_END-FG_PAD];
#define packets (pad+(QS_PM4-FG_PAD))
#define arena (pad+(QS_CODE-FG_PAD))
#define CODE_START FG_PAD
#else
static unsigned char packets[QS_PM4_END-QS_PM4], arena[QS_LIMIT-QS_CODE];
#define CODE_START QS_PM4
#endif
static unsigned char state[QS_END-QS_STATE], bytes[42][19];
static uint8_t refresh[3],render_ready;
static uint32_t current,caps;
static uint64_t provider;
static int refused;
static int fgng,fg_holds;
/* The block. Taken by default, so the code has to fit in the padding. */
static unsigned char block[QS_BLOCK_BYTES], far_words[sizeof(struct qs_far)];
static int block_there,take_fails,takes,proofs;
static uint64_t fg_magic,fg_slot;
static uint32_t param_at,params[6];
static int relro_gap;
static void (*fg_step)(void);
static unsigned char *route_at(uint64_t addr,size_t n);
/* The night fix: two places in the game's code, one in QSSR's, and its page. */
#define NIGHT_PAGE 0x500000000ull
static unsigned char night_site[2][24];
static unsigned char follow_site[11],night_words[16];
static int no_map,night_fails;
static unsigned char *night_byte(uint64_t addr,size_t n);
static int qs_read(uint64_t addr,void *data,size_t n) {
    ++reads;
    memset(data,0,n);
    if (addr==QS_MODEL_KNOWN) *(unsigned char *)data=model;
    if (addr==QS_IS_PRO) *(unsigned char *)data=pro;
    if (addr==QS_SELECTED) *(unsigned char *)data=live;
    if (addr>=QS_STATE && addr+n<=QS_END) memcpy(data,state+(addr-QS_STATE),n);
    if (addr==QS_REFRESH) memcpy(data,refresh,n);
    if (addr==QS_RENDER_READY) *(uint8_t *)data=render_ready;
    if (addr==QS_CURRENT) memcpy(data,&current,n);
    if (addr==QS_CAPS) memcpy(data,&caps,n);
    if (addr==QS_PROVIDER) memcpy(data,&provider,n);
#ifdef FG_LAUNCH
    if (addr==FG_LAUNCH) memcpy(data,&fg_magic,n);
    if (addr==FG_SLOT) memcpy(data,&fg_slot,n);
    if (n==4096) {                        /* the search for the game's label */
        assert(!(addr&4095) && addr>=(FG_SLOT&~4095u) && addr+n<=(FG_SLOT&~4095u)+0x10000);
        if (relro_gap && addr==(FG_SLOT&~4095u)+4096) return -1;
        if (param_at>=addr && param_at<addr+n) memcpy((uint8_t *)data+(param_at-addr),params,sizeof params);
        return 0;
    }
    if (addr==FG_PAD) memcpy(data,pad,n);
#endif
    if (addr>=QS_FAR && addr+n<=QS_FAR+sizeof far_words) memcpy(data,far_words+(addr-QS_FAR),n);
    if (route_at(addr,n)) memcpy(data,route_at(addr,n),n);
    if (night_byte(addr,n)) memcpy(data,night_byte(addr,n),n);
    return 0;
}
/* A stand-in for FGNG: its launch writes appear while it holds the game. */
static int64_t clock_ms;
static int64_t now_ms(void) { return clock_ms; }
static int fgng_running(void) { return fgng; }
static int game_running(int pid) { (void)pid; return !fg_holds; }
static int own_gone(int pid) { (void)pid; return g_own_gone; }
static void usleep(unsigned us) { clock_ms+=us/1000; if (fg_step) fg_step(); }
static int game_stop(void) { assert(!stopped); ++stops; stopped=1; return 0; }
static void game_cont(void) { assert(stopped); stopped=0; }
static unsigned char *at(uint64_t addr,size_t n);
static int own_absent(void) { return !block_there; }
static uint64_t own_mmap(int pid) { (void)pid; return 0x800012f30; }
static int own_take(void) { ++takes; assert(!stopped); if (take_fails) return 0; block_there=1; memset(block,0,sizeof block); return 1; }
static int own_proven(void) { return ++proofs; }
static int qs_matches(uint64_t addr,const void *value,size_t n) { return !memcmp(at(addr,n),value,n); }
static int qs_put(uint64_t addr,const void *value,size_t n) {
    if (addr==QS_REFRESH) {
        assert(n==1 && !stopped);
        if (refused) return 0;
        memcpy(refresh,value,n);
        return 1;
    }
    if (night_fails && n==(size_t)night_fails) return 0;
    memcpy(at(addr,n),value,n);
    if (addr>=CODE_START) return 1;
    assert(stopped);
    return ++writes!=fail;
}
static char selection[256],lines_said[65536];
static int selections;
static void lg(const char *s,...) {
    va_list all;
    size_t used=strlen(lines_said);
    va_start(all,s);
    vsnprintf(lines_said+used,sizeof lines_said-used,s,all);
    va_end(all);
    used=strlen(lines_said);
    if (used+2<sizeof lines_said) memcpy(lines_said+used,"\n",2);
    if (strncmp(s,"Selected ",9)) return;
    ++selections;
    va_list args;
    va_start(args,s);
    vsnprintf(selection,sizeof selection,s,args);
    va_end(args);
}
static void notify(const char *s,...) {
    ++notice_count;
    va_list args;
    va_start(args,s);
    vsnprintf(notice,sizeof notice,s,args);
    va_end(args);
}
static int kernel_dynlib_handle(int p,const char *s,uint32_t *m) {
    (void)p;
    ++lookups;
    if (!strcmp(s,QS_MODULE)) {
        if (!preloaded) return -1;
        *m=3;
    } else *m=1;
    return 0;
}
static intptr_t kernel_dynlib_mapbase_addr(int p,int m) { (void)p;(void)m;return 0x10000; }
static intptr_t kernel_dynlib_dlsym(int p,int h,const char *name) {
    (void)p;(void)h;assert(!strcmp(name,"sceKernelLoadStartModule") || !strcmp(name,"sceKernelUsleep") || !strcmp(name,"sceKernelAvailableDirectMemorySize") || !strcmp(name,"sceKernelMapDirectMemory"));
    return strcmp(name,"sceKernelMapDirectMemory") ? 1 : no_map ? 0 : 0x800045670;
}
static intptr_t kernel_dynlib_resolve(int p,int h,const char *name) {
    (void)p;
    assert(h==3);
    static const char *const symbols[]={"qK6Ll0jePDs","P8Nv6GNg6Ik","xzuzGRZyEtc","gSu+8EdfrVI",
                                         "+f2lu7RLR8w","TYJO30eBgDU","SRRwSchoJ8Q","PZazHznDmRk"};
    for (int i=0;i<8;i++) if (!strcmp(symbols[i],name))
        return 0x100d0+16*i+(i==7 ? moved+bad_symbol : 0);
    return 0;
}
static int restored=-1;
static void qs_restore_choice(int index) { restored=index; }
enum qs_access { QS_ACCESS_FINE, QS_ACCESS_FIXED, QS_ACCESS_FAILED, QS_ACCESS_UNKNOWN };
static enum qs_access access_result;
static unsigned access_before=0777;
static char opened[2][64];
static int opens;
static enum qs_access qs_open_up(const char *path,unsigned *before) {
    snprintf(opened[opens++&1],sizeof opened[0],"%s",path);
    *before=access_before;
    return access_result;
}
#include "qssr/host.h"
#define NR (sizeof qs_routes/sizeof *qs_routes)
_Static_assert(NR==17 && QS_POOL_COUNT==10 && QS_POOL_MIB==6160 && QS_POOL_4K_MIB==6072,"review renderer changes");
static unsigned char *at(uint64_t addr,size_t n) {
    if (addr>=QS_STATE && addr+n<=QS_END) return state+(addr-QS_STATE);
    if (addr>=QS_FAR && addr+n<=QS_FAR+sizeof far_words) return far_words+(addr-QS_FAR);
    if (addr>=QS_BLOCK && addr+n<=QS_BLOCK+QS_BLOCK_BYTES) { assert(block_there); return block+(addr-QS_BLOCK); }
#ifdef FG_PAD
    if (addr>=FG_PAD && addr+n<=FG_PAD_END) return pad+(addr-FG_PAD);
#else
    if (addr>=QS_PM4 && addr+n<=QS_PM4_END) return packets+(addr-QS_PM4);
    if (addr>=QS_CODE && addr+n<=QS_LIMIT) return arena+(addr-QS_CODE);
#endif
    for (unsigned i=0;i<NR;i++) if (addr==qs_routes[i].site && n==qs_routes[i].size) return bytes[i];
    if (night_byte(addr,n)) return night_byte(addr,n);
    assert(0);return NULL;
}
static unsigned char *night_byte(uint64_t addr,size_t n) {
    for (int i=0;i<2;i++) if (addr==qs_night_checks[i].site && n==qs_night_checks[i].size) return night_site[i];
    if (addr==0x10000+QS_FOLLOW_SITE && n==sizeof follow_site) return follow_site;
    return addr==NIGHT_PAGE+offsetof(struct qs_night_slot,words) && n==sizeof night_words ? night_words : NULL;
}
static unsigned char *route_at(uint64_t addr,size_t n) {
    for (unsigned i=0;i<NR;i++) if (addr==qs_routes[i].site && n==qs_routes[i].size) return bytes[i];
    return NULL;
}
static void reset(void) {
    lines_said[0]=0;
    fgng=fg_holds=qs_beside_fgng=0; fg_magic=fg_slot=0; fg_step=NULL; clock_ms=0;
    file_result=QS_FILE_OK;
    alt_result=QS_FILE_MISSING;
    notice[0]=0;
    notice_count=checked=preloaded=reads=lookups=stops=0;
    qs_begin_launch("PPSA01547");
    assert(!notice_count && checked==1 && !strcmp(qs_module_path,QS_MODULE_PATH));
    provider=current=caps=render_ready=0;
    memset(refresh,0,sizeof refresh);
    memset(far_words,0,sizeof far_words);
    block_there=1; take_fails=takes=proofs=qs_with_leonida=0;
    writes=stopped=qs_installed=live=pro=bad_symbol=fail=moved=0;
    model=1;
#ifdef FG_PAD
    memset(pad,0,sizeof pad);
#else
    memset(packets,0,sizeof packets);
    memset(arena,0,sizeof arena);
#endif
    memset(state,0,sizeof state); qs_last_phase=-1; qs_waiting=qs_next_check=0;
    for (unsigned i=0;i<NR;i++) memcpy(bytes[i],qs_routes[i].before,qs_routes[i].size);
    no_map=night_fails=0;
    memset(night_words,0,sizeof night_words);
    memcpy(follow_site,qs_follow_code,sizeof follow_site);
    for (int i=0;i<2;i++) memcpy(night_site[i],qs_night_checks[i].bytes,sizeof night_site[i]);
}
#define SAID(text) (strstr(lines_said,text)!=NULL)
#ifdef FG_LAUNCH
#define FG_MAGIC 0x32484e55414c474eull
static int fg_at;
static void budget(uint64_t v) { for (unsigned i=0;i<QS_POOL_COUNT;i++) memcpy(bytes[QS_POOL_START+i],&v,8); }
static uint64_t budget_of(unsigned i) { uint64_t v; memcpy(&v,bytes[QS_POOL_START+i],8); return v; }
/* Held at 20 ms, block written, budget lowered, import hooked last, let go at 60 ms. */
static void fg_launch(void) {
    assert(!stopped && !writes);
    if (clock_ms>=20 && clock_ms<60) fg_holds=1;
    if (clock_ms>=30) fg_magic=FG_MAGIC;
    if (clock_ms==40) budget(5212ull<<20);
    if (clock_ms>=50) fg_slot=FG_PAD+0x40;
    if (clock_ms>=60) fg_holds=0;
    fg_at=(int)clock_ms;
}
/* Fill the padding in many ways, and check every function and reference. */
static unsigned rnd(void) { static unsigned s=1; s=s*1103515245u+12345u; return s>>16; }
static int fits,refused_fits,shared_fits;
/* Where to leave the placed code for test_abi, by game version. */
static const char *placed_to(void) {
    static char name[128];
    const char *base=getenv("QSSR_PLACED");
    if (!base) return NULL;
    snprintf(name,sizeof name,"%s%s",base,FG_PAD==0x8EC9300u ? "" : "-002");
    return name;
}
static uint32_t leads(const unsigned char *rel,uint32_t at) { int32_t v; memcpy(&v,rel,4); return at+4+(uint32_t)v; }
/* The night fix as it was written: every reference leads to where it did. Returns its end. */
static uint32_t night_right(void) {
    if (!qs_night_at) return 0;
    for (unsigned i=0;i<sizeof qs_night_fixups/sizeof *qs_night_fixups;i++) {
        const uint32_t o=qs_night_fixups[i],to=leads(qs_night_code+o,QS_NIGHT+o);
        assert(leads(at(qs_night_at+o,4),qs_night_at+o)==to && (to<FG_PAD || to>=FG_PAD_END));
    }
    return qs_night_at+sizeof qs_night_code;
}
static void place_once(const char *dump) {
    static const struct { uint32_t at,size; } caves[]={FG_CAVES};
    static unsigned char before[sizeof pad], ours[sizeof pad];
    memcpy(before,pad,sizeof pad);
    fgng=1; fg_magic=FG_MAGIC; fg_slot=FG_PAD; budget(5212ull<<20);
    qs_start();
    if (!qs_installed) { ++refused_fits; assert(!writes && !memcmp(pad,before,sizeof pad)); return; }
    ++fits;
    memset(ours,0,sizeof ours);
    int moved_any=0;
    for (unsigned p=0;p<QS_PIECES;p++) {
        moved_any|=qs_moved(p)!=0;
        for (unsigned i=0;i<qs_pieces[p].size;i++) {
            unsigned a=qs_where[p]-FG_PAD+i;
            assert(a<sizeof pad && !before[a] && !ours[a]);
            ours[a]=1;
        }
    }
    const uint32_t night_end=night_right();
    if (qs_night_at) for (uint32_t a=qs_night_at;a<night_end;a++) { assert(!before[a-FG_PAD] && !ours[a-FG_PAD]); ours[a-FG_PAD]=2; }
    for (unsigned a=0;a<sizeof pad;a++) if (!ours[a]) assert(pad[a]==before[a]);
    for (unsigned c=0;c<sizeof caves/sizeof *caves;c++)        /* never in a patch's place */
        for (unsigned i=0;i<caves[c].size;i++) assert(ours[caves[c].at-FG_PAD+i]!=2);
    int in_cave=0;
    if (moved_any) for (unsigned c=0;c<sizeof caves/sizeof *caves;c++)
        for (unsigned i=0;i<caves[c].size;i++) in_cave|=ours[caves[c].at-FG_PAD+i];
    if (in_cave) {                         /* only when nothing else held it */
        uint32_t kept[QS_PIECES];
        memcpy(kept,qs_where,sizeof kept);
        ++shared_fits; assert(!qs_fit(before,1,0));
        memcpy(qs_where,kept,sizeof kept);
    }
    for (unsigned f=0;f<sizeof qs_fixups/sizeof *qs_fixups;f++) {
        unsigned p=qs_fixups[f].piece,t=qs_fixups[f].to;
        uint32_t home=qs_pieces[p].home;
        const unsigned char *was=home>=QS_CODE ? qs_code+(home-QS_CODE) : qs_packets+(home-QS_PM4);
        uint32_t then=leads(was+qs_fixups[f].at,home+qs_fixups[f].at);
        uint32_t now=leads(pad+(qs_where[p]-FG_PAD)+qs_fixups[f].at,qs_where[p]+qs_fixups[f].at);
        if (t==255) assert(now==then && (then<FG_PAD || then>=FG_PAD_END));
        else assert(then==qs_pieces[t].home && now==qs_where[t]);
    }
    for (unsigned f=0;f<sizeof qs_route_fixups/sizeof *qs_route_fixups;f++) {
        unsigned r=qs_route_fixups[f].route,a=qs_route_fixups[f].at;
        assert(leads(bytes[r]+a,qs_routes[r].site+a)==qs_where[qs_route_fixups[f].piece]);
    }
    if (dump && moved_any) {
        FILE *o=fopen(dump,"w");
        assert(o);
        for (unsigned a=0;a<sizeof pad;a++) if (ours[a]) fprintf(o,"%x %x\n",FG_PAD+a,pad[a]);
        for (unsigned r=0;r<NR;r++) for (unsigned i=0;i<qs_routes[r].size;i++) fprintf(o,"%x %x\n",qs_routes[r].site+i,bytes[r][i]);
        fclose(o);
    }
}
static void test_places(void) {
    settings=(struct preferences){1,1080,1440,0,1,1};
    for (int n=0;n<4000;n++) {
        reset();
        for (unsigned k=rnd()%10;k;k--) {
            unsigned size=40+rnd()%2000, at=rnd()%(sizeof pad-size);
            memset(pad+at,0xcc,size);
        }
        char name[128];
        const char *base=placed_to();
        if (base) snprintf(name,sizeof name,"%s.%d",base,n);
        place_once(base && n<40 ? name : NULL);
    }
    printf("Code placed around other mods: %d layouts checked (%d in empty patch places), %d without room left alone\n",fits,shared_fits,refused_fits);
    /* The first console run beside FGNG 1.0.1-lsfg4-test8 with a full padding, rebuilt from its log. */
    static const struct { uint32_t a,b; } left[]={{FG_PAD+0xd88,FG_PAD+0x1100},{FG_PAD+0x16d0,FG_PAD+0x18b9},{FG_PAD+0x1dc5,FG_PAD+0x2580},{FG_PAD+0x2654,FG_PAD+0x2c00}};
    reset(); memset(pad,0xcc,sizeof pad);
    for (unsigned i=0;i<sizeof left/sizeof *left;i++) memset(pad+(left[i].a-FG_PAD),0,left[i].b-left[i].a);
    int before_fits=fits;
    place_once(placed_to() ? strcat(strcpy((char[128]){0},placed_to()),".console") : NULL);
    assert(fits==before_fits+1);
    puts("The padding of the console log has room");
    assert(fits>500 && refused_fits>50);
}
/* Every function where the host says, every reference right. Returns the bytes used. */
static unsigned check_pieces(void) {
    unsigned n=0;
    for (unsigned p=0;p<QS_PIECES;p++) for (unsigned q=0;q<p;q++)
        assert(qs_where[p]>=qs_where[q]+qs_pieces[q].size || qs_where[q]>=qs_where[p]+qs_pieces[p].size);
    for (unsigned p=0;p<QS_PIECES;p++) n+=qs_pieces[p].size;
    for (unsigned f=0;f<sizeof qs_fixups/sizeof *qs_fixups;f++) {
        const unsigned p=qs_fixups[f].piece,t=qs_fixups[f].to;
        const uint32_t home=qs_pieces[p].home;
        const unsigned char *was=home>=QS_CODE ? qs_code+(home-QS_CODE) : qs_packets+(home-QS_PM4);
        const uint32_t now=leads(at(qs_where[p]+qs_fixups[f].at,4),qs_where[p]+qs_fixups[f].at);
        assert(now==(t==255 ? leads(was+qs_fixups[f].at,home+qs_fixups[f].at) : qs_where[t]));
    }
    return n;
}
static void console_padding(void) {
    static const struct { uint32_t a,b; } left[]={{FG_PAD+0xd88,FG_PAD+0x1100},{FG_PAD+0x16d0,FG_PAD+0x18b9},{FG_PAD+0x1dc5,FG_PAD+0x2580},{FG_PAD+0x2654,FG_PAD+0x2c00}};
    memset(pad,0xcc,sizeof pad);
    for (unsigned i=0;i<sizeof left/sizeof *left;i++) memset(pad+(left[i].a-FG_PAD),0,left[i].b-left[i].a);
}
static void far_reset(void) {
    reset(); fgng=1; fg_magic=FG_MAGIC; fg_slot=FG_PAD; budget(5212ull<<20); block_there=0;
}
static struct qs_far far_now(void) { struct qs_far w; memcpy(&w,far_words,sizeof w); return w; }
static void game_maps(uint64_t to) { memcpy(far_words+offsetof(struct qs_far,mapped),&to,8); }
static uint32_t startup_leads(void) { return leads(bytes[NR-1]+1,qs_routes[NR-1].site+1); }
static uint32_t game_startup(void) { return leads(qs_routes[NR-1].before+1,qs_routes[NR-1].site+1); }
static void untouched_renderer(void) {
    for (unsigned i=0;i<QS_POOL_START;i++) assert(!memcmp(bytes[i],qs_routes[i].before,qs_routes[i].size));
}
static void far_waits(void) {
    assert(qs_installed && qs_waiting && qs_far_state==FAR_WAITING && !stopped && !takes);
    assert(startup_leads()==qs_wait_at && budget_of(0)==(5212ull-76)<<20 && writes==QS_POOL_COUNT+1);
    assert(far_now().map && !far_now().mapped && !far_now().go);
    untouched_renderer();
    qs_tick(clock_ms); qs_tick(clock_ms);           /* the game has not come to it yet */
    assert(!takes && qs_far_state==FAR_WAITING && !far_now().go);
}
static void far_done(void) {
    unsigned p=QS_PIECES;
    for (unsigned f=0;f<sizeof qs_route_fixups/sizeof *qs_route_fixups;f++) {
        const unsigned r=qs_route_fixups[f].route,a=qs_route_fixups[f].at;
        if (r==NR-1) p=qs_route_fixups[f].piece;
        else assert(leads(bytes[r]+a,qs_routes[r].site+a)==qs_where[qs_route_fixups[f].piece]);
    }
    assert(qs_installed && !stopped && p<QS_PIECES && (uint64_t)(uintptr_t)far_now().go==qs_where[p]);
    assert(startup_leads()==qs_wait_at && writes==NR);
    struct qs_state now; memcpy(&now,state,sizeof now); assert(now.sleep_us);     /* the waiting code uses it */
    check_pieces();
}
static void far_given_up(void) {
    assert(!qs_installed && !qs_waiting && qs_far_state==FAR_NO && !stopped && strstr(notice,"No room"));
    assert((uint64_t)(uintptr_t)far_now().go==game_startup());
    untouched_renderer();
}
static void far_phase(int phase) { state[offsetof(struct qs_report,phase)]=(unsigned char)phase; }
static void test_far(void) {
    settings=(struct preferences){1,1080,1440,0,1,1};
    /* The console's own padding: patch places stay free now. */
    far_reset(); console_padding();
    static unsigned char before[sizeof pad]; memcpy(before,pad,sizeof pad);
    qs_start(); far_waits();
    unsigned changed=0;
    for (unsigned a=0;a<sizeof pad;a++) if (pad[a]!=before[a]) { ++changed; assert(!before[a] && FG_PAD+a>=qs_wait_at && FG_PAD+a<qs_wait_at+sizeof qs_wait_code); }
    static const struct { uint32_t at,size; } caves[]={FG_CAVES};
    for (unsigned c=0;c<sizeof caves/sizeof *caves;c++)
        assert(qs_wait_at+sizeof qs_wait_code<=caves[c].at || qs_wait_at>=caves[c].at+caves[c].size);
    assert(changed>90 && changed<=sizeof qs_wait_code);
    for (unsigned i=0;i<sizeof qs_wait_fixups;i++) {    /* the same places as from its first address */
        const uint32_t o=qs_wait_fixups[i];
        assert(leads(pad+(qs_wait_at-FG_PAD)+o,qs_wait_at+o)==leads(qs_wait_code+o,QS_PM4+o));
    }
    game_maps(QS_BLOCK); qs_tick(clock_ms);
    far_done();
    assert(takes==1 && qs_far_state==FAR_IN_BLOCK && qs_waiting && !proofs);
    for (unsigned p=0;p<QS_PIECES;p++) assert(qs_where[p]>=QS_BLOCK_CODE && qs_where[p]+qs_pieces[p].size<QS_BLOCK+0x3c000);
    const char *dump=placed_to();
    if (dump) {
        char name[256]; snprintf(name,sizeof name,"%s.block",dump);
        FILE *o=fopen(name,"w"); assert(o);
        for (unsigned p=0;p<QS_PIECES;p++) for (unsigned i=0;i<qs_pieces[p].size;i++) fprintf(o,"%x %x\n",qs_where[p]+i,*at(qs_where[p]+i,1));
        for (unsigned r=0;r<NR-1;r++) for (unsigned i=0;i<qs_routes[r].size;i++) fprintf(o,"%x %x\n",qs_routes[r].site+i,bytes[r][i]);
        for (unsigned i=0;i<5;i++) fprintf(o,"%x %x\n",qs_routes[NR-1].site+i,bytes[NR-1][i]);
        fclose(o);
    }
    qs_tick(clock_ms); assert(!proofs && !qs_block_proven());
    far_phase(QS_LOADING); qs_tick(clock_ms);           /* its code runs in the block */
    assert(proofs==1 && qs_block_proven());
    qs_tick(clock_ms); assert(proofs==1);
    /* The module was there already: nothing left to wait for. */
    far_reset(); console_padding(); preloaded=1; qs_start(); far_waits(); game_maps(QS_BLOCK); qs_tick(clock_ms); far_done();
    far_phase(QS_BOUND); qs_tick(clock_ms); assert(proofs==1 && !qs_waiting);
    /* One gap that just holds the function is enough, at any place. */
    for (unsigned a=0;a+128<=sizeof pad;a+=16) {
        far_reset(); memset(pad,0xcc,sizeof pad); memset(pad+a,0,sizeof qs_wait_code); qs_start(); far_waits();
        assert(qs_wait_at==FG_PAD+a); game_maps(QS_BLOCK); qs_tick(clock_ms); far_done();
    }
    far_reset(); memset(pad,0xcc,sizeof pad); memset(pad+0x100,0,sizeof qs_wait_code-1); qs_start();
    assert(!qs_installed && !writes && !stopped && SAID("no free place") && SAID("bytes free in the padding: "));
    /* No block: the code goes where it fits after all, or the game starts without it. */
    for (int k=0;k<2;k++) {
        far_reset(); console_padding(); if (k) take_fails=1;
        qs_start(); far_waits(); game_maps(k ? QS_BLOCK : UINT64_MAX); qs_tick(clock_ms); far_done();
        assert(qs_far_state==FAR_NO && !qs_block_proven());
        for (unsigned p=0;p<QS_PIECES;p++) assert(qs_where[p]>=FG_PAD && qs_where[p]<FG_PAD_END &&
            (qs_where[p]+qs_pieces[p].size<=qs_wait_at || qs_where[p]>=qs_wait_at+sizeof qs_wait_code));
        far_reset(); memset(pad,0xcc,sizeof pad); memset(pad+0x400,0,300); if (k) take_fails=1;
        qs_start(); far_waits(); game_maps(k ? QS_BLOCK : UINT64_MAX); qs_tick(clock_ms); far_given_up();
        qs_tick(clock_ms); assert(!qs_installed);
    }
    /* Failed writes at either time leave the renderer alone. */
    for (unsigned i=1;i<=QS_POOL_COUNT+1;i++) {
        far_reset(); console_padding(); fail=(int)i; qs_start();
        assert(!qs_installed && !stopped && startup_leads()==game_startup());
        for (unsigned j=0;j<QS_POOL_COUNT;j++) assert(budget_of(j)==5212ull<<20);
    }
    for (unsigned i=0;i<QS_POOL_START;i++) {
        far_reset(); console_padding(); qs_start(); far_waits(); fail=writes+1+(int)i; game_maps(QS_BLOCK); qs_tick(clock_ms); far_given_up();
        far_reset(); console_padding(); qs_start(); far_waits(); bytes[i][0]^=1; game_maps(QS_BLOCK); qs_tick(clock_ms); bytes[i][0]^=1; far_given_up();
        assert(SAID("renderer changed at"));
    }
    /* The game waited long enough and went on. */
    far_reset(); console_padding(); qs_start(); game_maps(QS_BLOCK); qs_tick(clock_ms);
    const uint32_t one=1; memcpy(far_words+offsetof(struct qs_far,left),&one,4); qs_tick(clock_ms);
    assert(!qs_waiting && !proofs && !stopped && SAID("did not wait") && strstr(notice,"Restart GTA VI"));
    /* Not when Leonida makes the block, or something else is there or in our words. */
    for (int k=0;k<3;k++) {
        far_reset(); memset(pad,0xcc,sizeof pad); memset(pad+0x400,0,300);
        if (!k) qs_with_leonida=1;
        if (k==1) block_there=1;
        if (k==2) far_words[8]=1;
        qs_start(); assert(!qs_installed && !writes && !stopped && !takes);
    }
    /* Any padding: it goes in as soon as there is one gap for the function. */
    unsigned near=0,far=0,none=0;
    for (int n=0;n<4000;n++) {
        far_reset();
        for (unsigned k=1+rnd()%14;k;k--) { unsigned size=40+rnd()%2600, a=rnd()%(sizeof pad-size); memset(pad+a,0xcc,size); }
        uint32_t gap; const int room=pad_gap(pad,sizeof qs_wait_code,&gap);
        qs_start();
        if (qs_far_state==FAR_WAITING) { ++far; far_waits(); game_maps(QS_BLOCK); qs_tick(clock_ms); far_done(); }
        else if (qs_installed) ++near;
        else { ++none; assert(!room); }
    }
    assert(near>300 && far>300);
    printf("Block: handover, fallback, rollback and timeout passed. 4000 layouts: %u in the padding, %u in a block, %u without room\n",near,far,none);
}
static uint64_t night_entry(void) { uint64_t v; memcpy(&v,state+offsetof(struct qs_state,night),8); return v; }
static uint64_t night_handed(void) { uint64_t v; memcpy(&v,state+offsetof(struct qs_state,night_page),8); return v; }
/* The game has loaded the module and waits for its functions. */
static void night_link(void) {
    struct qs_report r={.module=3,.phase=QS_LINKING};
    memcpy(state,&r,sizeof r);
    qs_tick(clock_ms);
    assert(state[offsetof(struct qs_report,linked)]==1);
}
static void night_draws(int page,int lit) {
    const uint64_t at=page ? NIGHT_PAGE : 0;
    const struct qs_night_words w={.lit=(uint32_t)lit,.used=119,.starts=2};
    struct qs_report r={.enabled=1,.active=1,.phase=QS_DRAWING,.frames=119,.linked=1};
    memcpy(state+offsetof(struct qs_state,night_page),&at,8);
    memcpy(night_words,&w,sizeof w);
    memcpy(state,&r,sizeof r); qs_next_check=0; qs_waiting=0; qs_tick(clock_ms+1);
    assert(!SAID("Night flicker fix"));
    r.frames=120; memcpy(state,&r,sizeof r); qs_next_check=0; qs_tick(clock_ms+2);
    qs_next_check=0; qs_tick(clock_ms+3);
}
static void test_night(void) {
    settings=(struct preferences){1,1080,1440,0,1,1};
    /* Without FGNG, and in every state of the module. */
    reset(); qs_start();
    assert(qs_installed && qs_night_at && !qs_night_why && !night_entry()); night_right();
    for (unsigned p=0;p<QS_PIECES;p++) assert(!qs_moved(p));
    night_link(); assert(night_entry()==qs_night_at && night_handed()==0x800045670);
    night_draws(1,1); assert(SAID("Night flicker fix: on, QSSR uses the game's own brightness\n"));
    lines_said[0]=0; qs_next_look=qs_next_note=0; qs_note(clock_ms+10);
    assert(SAID("Night flicker fix: used in 119 frames, 2 fresh starts, now in use\n"));
    reset(); qs_start(); night_link(); night_draws(1,0); assert(SAID("on, but the game's brightness was not found"));
    reset(); qs_start(); night_link(); night_draws(0,0); assert(SAID("off, no memory for it"));
    reset(); preloaded=1; qs_start(); assert(qs_installed && night_entry()==qs_night_at);
    /* Anything else than expected turns off this, and only this. */
    for (int k=0;k<5;k++) {
        reset();
        if (k<2) night_site[k][2]^=1;
        if (k==2) no_map=1;
        if (k==3) follow_site[3]^=1;
        if (k==4) night_fails=sizeof qs_night_code;
        qs_start(); assert(qs_installed && writes==NR && (k==3)==(qs_night_at!=0));
        night_link(); assert(!night_entry() && !night_handed() && qs_night_why);
        if (k!=3) for (unsigned a=QS_LIMIT-FG_PAD;a<sizeof pad;a++) assert(!pad[a]);
        night_draws(0,0);
        assert(SAID(k<2 ? "off, the game's code is different\n" : k==2 ? "off, a function of the game was not found\n" :
                    k==3 ? "off, this QSSR file is a different one\n" : "off, its code could not be written\n"));
        lines_said[0]=0; qs_next_look=qs_next_note=0; qs_note(clock_ms+10); assert(!SAID("Night"));
    }
    /* Not carried into the next launch. */
    reset(); assert(!qs_night_why && !qs_night_at && !qs_night_module && !qs_night_map);
    /* Another mod is where it would go: QSSR stays as it is. */
    reset(); memset(pad+(QS_LIMIT-FG_PAD),0xcc,FG_PAD_END-QS_LIMIT); memset(pad,0xcc,QS_PM4-FG_PAD); qs_start();
    assert(qs_installed && !qs_night_at && writes==NR); night_link(); assert(!night_entry());
    night_draws(0,0); assert(SAID("off, there is no room for its code\n"));
    /* Beside FGNG: room for QSSR but not for this. Then both go in a block, if there can be one. */
    for (int k=0;k<2;k++) {
        far_reset(); block_there=k;
        memset(pad,0xcc,QS_PM4-FG_PAD); memset(pad+(QS_LIMIT-FG_PAD),0xcc,FG_PAD_END-0x500-QS_LIMIT);
        pad[QS_PM4-FG_PAD]=0xcc;
        qs_start(); assert(qs_installed);
        if (k) { assert(qs_far_state==FAR_NO && !qs_night_at && qs_night_why); continue; }
        far_waits(); assert(!qs_night_at && !night_entry());
        game_maps(QS_BLOCK); qs_tick(clock_ms); far_done();
        assert(qs_night_at>QS_BLOCK_CODE && night_right()<QS_BLOCK+0x3c000);
    }
    /* The block of the owner's console, before and after the module is there. */
    for (int k=0;k<2;k++) {
        far_reset(); console_padding(); preloaded=k;
        qs_start(); far_waits(); game_maps(QS_BLOCK); qs_tick(clock_ms); far_done(); night_right();
        for (unsigned p=0;p<QS_PIECES;p++) assert(qs_where[p]+qs_pieces[p].size<=qs_night_at);
        assert(night_entry()==(k ? qs_night_at : 0));
        if (!k) { far_phase(QS_LOADING); qs_tick(clock_ms); night_link(); assert(night_entry()==qs_night_at); }
    }
    /* No block after all. */
    far_reset(); console_padding(); qs_start(); far_waits(); game_maps(UINT64_MAX); qs_tick(clock_ms); far_done(); night_right();
    far_reset(); console_padding(); qs_start(); far_waits(); night_fails=sizeof qs_night_code; game_maps(QS_BLOCK); qs_tick(clock_ms); far_done();
    assert(!qs_night_at && qs_night_why);
    puts("Night fix: placed, checked, switched on, and off alone when in doubt");
}
static void fg_never(void) { assert(!writes); }
static void fg_too_late(void) { if (clock_ms>=100) live=1; }
static void test_fgng(void) {
    /* FGNG's page, and its menu's words before and after ours. */
    const uint32_t page=FG_LAUNCH-0x800, before_us=page==0xE6E3000u ? 0xE6E2988u : 0xE7C6040u, after_us=page==0xE6E3000u ? 0xE6E2FC0u : page;
    assert(page==0xE6E3000u || page==0xE7C7000u);
    assert(QS_STATE>=before_us && QS_FAR+sizeof(struct qs_far)<=after_us);
    _Static_assert(QS_PM4>FG_PAD && QS_LIMIT<=FG_PAD_END && QS_PM4_END<=QS_CODE,"code padding");
    test_places();
    test_far();
    test_night();
    for (int k=0;k<2;k++) {
        settings=(struct preferences){1,1080,k?2160:1440,0,1,1};
        reset(); fgng=1; fg_step=fg_launch; qs_start();
        assert(qs_installed && writes==NR && fg_at==60 && !stopped);
        for (unsigned i=0;i<QS_POOL_COUNT;i++) assert(budget_of(i)==((k?5212ull-164:5212ull-76)<<20));
        for (unsigned i=1;i<=NR;i++) { /* a failed write puts FGNG's budget back, not the game's */
            reset(); fgng=1; fg_step=fg_launch; fail=i; qs_start();
            assert(!qs_installed && !stopped);
            for (unsigned j=0;j<QS_POOL_COUNT;j++) assert(budget_of(j)==5212ull<<20);
        }
    }
    settings=(struct preferences){1,1080,1440,0,1,1};
    for (unsigned less=2;less<=1024;less+=2) {                 /* any share FGNG takes, seen: 512 and 1024 MiB */
        reset(); fgng=1; fg_magic=FG_MAGIC; fg_slot=FG_PAD; budget((6236ull-less)<<20); qs_start();
        assert(qs_installed && budget_of(0)==(6236ull-less-76)<<20 && budget_of(9)==budget_of(0));
    }
    reset(); fgng=1; fg_magic=FG_MAGIC; fg_slot=FG_PAD; budget((5724ull<<20)+4096); qs_start();
    assert(!qs_installed && !writes);                          /* not whole pages */
    reset(); fgng=1; fg_step=fg_never; qs_start();             /* it left this start alone */
    assert(qs_installed && clock_ms>=FG_WAIT_MS && budget_of(0)==6160ull<<20);
    reset(); fgng=1; fg_step=fg_too_late; qs_start();          /* the game went on meanwhile */
    assert(!qs_installed && !writes && clock_ms<200);
    notice_count=0; qs_say_skipped();
    assert(notice_count==1 && strstr(notice,"FGNG skipped this launch"));
    reset(); qs_say_skipped();
    assert(notice_count==1 && strstr(notice,"Start before GTA VI"));
    reset(); fgng=1; fg_magic=FG_MAGIC; fg_slot=FG_PAD; budget(5212ull<<20); bytes[QS_POOL_START+3][0]^=1; qs_start();
    assert(!qs_installed && !writes);                          /* one place differs */
    reset(); fgng=1; fg_magic=FG_MAGIC; fg_slot=FG_PAD; budget(5000ull<<20); qs_start();
    assert(!qs_installed && !writes);
    reset(); budget(5212ull<<20); qs_start();                  /* lowered by something that is not FGNG */
    assert(!qs_installed && !writes);
    reset(); fgng=1; fg_magic=FG_MAGIC; fg_slot=FG_PAD; budget(5212ull<<20); memset(pad,0xcc,sizeof pad); qs_start();
    assert(!qs_installed && !writes && !stopped);              /* no room at all */
    reset(); qs_start(); assert(qs_installed && !clock_ms);   /* no FGNG: no waiting */
    /* Launch Render Size other than As shipped: say which setting it is. */
    reset(); fgng=1; fg_magic=FG_MAGIC; fg_slot=FG_PAD; budget(5212ull<<20); bytes[3][5]^=1; qs_start();
    assert(!qs_installed && !writes && strstr(notice,"Launch Render Size"));
    /* FGNG code that uses one of our words: only then refused. */
    const struct { uint32_t to; int ours; } uses[]={{QS_STATE,1},{QS_STATE+0x1fc,1},{QS_END+0x20,1},{QS_STATE-0x100,0},{after_us,0},{before_us-4,0}};
    for (unsigned i=0;i<sizeof uses/sizeof *uses;i++) {
        reset(); fgng=1; fg_magic=FG_MAGIC; fg_slot=FG_PAD; budget(5212ull<<20);
        const uint32_t rel=uses[i].to-(FG_PAD+0x102+4);
        pad[0x100]=0x8b; pad[0x101]=0x05; memcpy(pad+0x102,&rel,4);
        qs_start();
        assert(qs_installed==!uses[i].ours && !stopped && (qs_installed || !writes));
        assert(SAID("uses QSSR's place")==uses[i].ours);
    }
    puts("FGNG: order, shared budget, rollback, timeout and conflicts passed");
}
#endif
static void test_settings(void) {
    static const struct { const char *text; int input,output,textures,page; } files[]={
        {"",1080,1440,1,0},{"Input=1008p\nOutput=1800p\nSharpTextures=Off\n",1008,1800,0,0},
        {"SettingsPage=Off\n",1080,1440,1,0},{"SettingsPage = on\n",1080,1440,1,1},{"SettingsPage=2\n",1080,1440,1,0},
        {"#SettingsPage=On\n",1080,1440,1,0},{"SettingsPage=On\nQSSR=On\n",1080,1440,1,1},
        {"Input=1000p\nOutput=1620p\nSharpTextures=On\nOffSize=1440p\nDynamicInput=On\n",1080,1440,1,0}};
    for (unsigned i=0;i<sizeof files/sizeof *files;i++) {
        FILE *f=tmpfile(); assert(f); fputs(files[i].text,f); rewind(f);
        struct preferences p=read_settings(f); rewind(f);
        assert((page_line(f)==1)==p.page && page_line(NULL)==-1); fclose(f);
        assert(p.input==files[i].input && p.output==files[i].output && p.textures==files[i].textures && p.page==files[i].page);
    }
}
/* The menu could not be added. One message, and only once QSSR's state is known. */
static void no_menu(void) {
    const struct preferences kept=settings;
    struct qs_report r={.enabled=1,.active=1,.phase=QS_BOUND};
    reset(); preloaded=1;
    settings=(struct preferences){1,960,1440,70,1,1};
    qs_start(); assert(qs_installed && !qs_waiting);
    memcpy(state,&r,sizeof r);
    qs_tick(1); assert(!notice_count);
    qs_no_menu(2); assert(SAID("Display > Upscaling could not be added. QSSR uses /data/VI-QSSR/settings.txt"));
    qs_tick(3); assert(!notice_count);                       /* chosen, but no frame yet */
    r.phase=QS_DRAWING; r.frames=1; memcpy(state,&r,sizeof r);
    qs_tick(1003);
    assert(notice_count==1 && !strcmp(notice,"No QSSR menu this time. QSSR is on, 960p to 1440p. "
        "To change it, edit /data/VI-QSSR/settings.txt and restart GTA VI."));
    for (int64_t t=2003;t<60000;t+=1000) qs_tick(t);
    assert(notice_count==1 && !memcmp(state,&r,sizeof r) && !refresh[0]);

    reset(); preloaded=1; settings.enabled=0; qs_start();
    r=(struct qs_report){.enabled=1,.phase=QS_STANDBY}; memcpy(state,&r,sizeof r);
    qs_tick(1); assert(!notice_count);                       /* a working menu stays quiet */
    qs_no_menu(2); qs_tick(3);                               /* same phase as before */
    assert(notice_count==1 && strstr(notice,"QSSR is off. To turn it on, set QSSR=On"));

    static const struct qs_report bad[]={{.phase=QS_UNAVAILABLE,.error=-1},{.phase=QS_SELECTED_EARLY},
        {.phase=QS_DIMENSIONS,.error=-2},{.enabled=1,.active=1,.phase=QS_DISPATCH,.error=5,.frames=9}};
    for (unsigned i=0;i<sizeof bad/sizeof *bad;i++) {
        reset(); preloaded=1; settings.enabled=1; qs_start();
        memcpy(state,&bad[i],sizeof bad[i]);
        qs_tick(1); const int before=notice_count;
        qs_no_menu(2); qs_tick(3);
        assert(notice_count==before+1 && strstr(notice,"QSSR is not running. See payload.log."));
        qs_tick(20000); assert(notice_count==before+1);
    }
    reset(); preloaded=1; settings.output=2160; qs_start();
    r=(struct qs_report){.enabled=1,.active=1,.phase=QS_BOUND}; memcpy(state,&r,sizeof r);
    qs_no_menu(2); qs_tick(3); qs_tick(10001); assert(!notice_count);
    qs_tick(11002);                                          /* never known: no claim that it runs */
    assert(notice_count==1 && strstr(notice,"QSSR is set to 960p to 2160p."));
    qs_no_menu(12000); reset(); assert(!qs_no_menu_until);   /* not carried into the next launch */
    settings=kept;
    puts("The message for a missing menu passed");
}
/* The file that was picked and its folder, before the game loads it. Nothing else. */
static void permissions(void) {
    static const struct { enum qs_access result; unsigned before; const char *end; } cases[]={
        {QS_ACCESS_FINE,0755,": 755\n"},{QS_ACCESS_FIXED,0644,": 644, changed to 777\n"},
        {QS_ACCESS_FAILED,0600,": 600, could not be changed to 777\n"},{QS_ACCESS_UNKNOWN,0,": could not be read\n"}};
    for (unsigned i=0;i<sizeof cases/sizeof *cases;i++) for (int alt=0;alt<2;alt++) {
        char line[2][160];
        reset();
        access_result=cases[i].result; access_before=cases[i].before;
        file_result=alt ? QS_FILE_MISSING : QS_FILE_OK; alt_result=alt ? QS_FILE_OK : QS_FILE_MISSING;
        opens=0; lines_said[0]=0; qs_begin_launch("PPSA38500");
        const char *file=alt ? QS_ALT_MODULE_PATH : QS_MODULE_PATH, *folder=alt ? QS_ALT_DIR : QS_DATA_DIR;
        assert(opens==2 && !strcmp(opened[0],file) && !strcmp(opened[1],folder) && qs_available && !notice_count);
        snprintf(line[0],sizeof line[0],"Permissions of %s%s",file,cases[i].end);
        snprintf(line[1],sizeof line[1],"Permissions of %s%s",folder,cases[i].end);
        assert(SAID(line[0]) && SAID(line[1]));
    }
    access_result=QS_ACCESS_FINE; access_before=0777;
    reset(); file_result=QS_FILE_MISSING; opens=0; qs_begin_launch("PPSA38500"); assert(!opens);   /* no file, nothing to open */
    reset(); opens=0; qs_begin_launch("PPSA00000"); assert(!opens);
    puts("Permissions of the picked file and its folder passed");
}
/* Every failure shows its two numbers on screen. */
static void failure_codes(void) {
    static const struct { struct qs_report r; const char *notice,*log; } cases[]={
        {{.phase=QS_UNAVAILABLE,.error=(int)0x8002000d},"QSSR unavailable (19, 8002000d): permission denied. GTA VI kept TAA. See payload.log.",
         "permission denied. " QS_MODULE_PATH " and its folder should be set to 777\n"},
        {{.phase=QS_UNAVAILABLE,.error=(int)0x80020063},"QSSR unavailable (19, 80020063). GTA VI kept TAA. See payload.log.","phase 19 failed, rc 80020063\n"},
        {{.phase=QS_DIMENSIONS,.error=-2,.canvas_w=1920,.canvas_h=1080,.input=960},"QSSR unavailable (2, fffffffe). GTA VI kept TAA. See payload.log.",
         "QSSR: a size does not fit. Game canvas 1920x1080, input 960p, output 2160p\n"},
        {{.phase=QS_CONTEXT_CREATE,.error=-3},"QSSR unavailable (10, fffffffd). GTA VI kept TAA. See payload.log.","phase 10 failed, rc fffffffd\n"},
        {{.phase=QS_ALLOCATE,.error=5},"QSSR memory allocation failed. GTA VI kept TAA. See payload.log.","phase 9 failed, rc 5\n"}};
    const struct preferences kept=settings;
    for (unsigned i=0;i<sizeof cases/sizeof *cases;i++) {
        reset(); preloaded=1; settings=(struct preferences){1,960,2160,0,1,1}; qs_start(); assert(qs_installed);
        memcpy(state,&cases[i].r,sizeof cases[i].r);
        lines_said[0]=0; qs_tick(1);
        assert(notice_count==1 && !strcmp(notice,cases[i].notice));
#ifdef VI_QSSR_DEBUG
        if (!strstr(cases[i].log,"failed, rc")) assert(SAID(cases[i].log));
#else
        assert(SAID(cases[i].log));
#endif
        assert(!SAID("permission denied")==(i!=0) && !SAID("does not fit")==(i!=2));
        qs_tick(5000); assert(notice_count==1);
    }
    settings=kept;
    puts("Every failure shows its numbers on screen");
}
int main(void) {
    no_menu();
    permissions();
    failure_codes();
    test_settings();
    static const unsigned choices[]={1440,1112,1080,1008,960,900,846,720,480};
    static const unsigned widths[]={2560,1976,1920,1792,1706,1600,1504,1280,853};
    _Static_assert(QS_INPUT_COUNT==9 && QS_OUTPUT_COUNT==3,"review resolution presets");
    for (unsigned i=0;i<QS_INPUT_COUNT;i++) for (unsigned out=1440;out<=2160;out+=360) {
        reset();
        settings=(struct preferences){0,choices[i],out,0,1,1};
        qs_start();
        struct qs_state preset;
        memcpy(&preset,state,sizeof preset);
        float multiplier;
        memcpy(&multiplier,&preset.input_scale,sizeof multiplier);
        assert(qs_installed && preset.input_lines==choices[i] && preset.output_lines==out);
        assert((unsigned)(3840*multiplier)==widths[i] && (unsigned)(2160*multiplier)==choices[i]);
        assert(qs_pool_mib(&preset)==(out>1440 ? 6072u : 6160u));
        memcpy(&multiplier,&preset.output_scale,sizeof multiplier);
        assert((unsigned)(3840*multiplier)==out*16/9 && (unsigned)(2160*multiplier)==out);
    }
#ifdef FG_LAUNCH
    test_fgng();
#endif
    settings=(struct preferences){0,1080,1440,0,1,1};
#ifdef VI_QSSR_DEBUG
    /* Descriptor words from the first 1080p -> 1440p console trace. */
    const uint32_t scene[]={0,0xc4700000,0x10dc1df}, output[]={0,0xc4700000,0x167c27f};
    assert(qs_surface_width(scene)==1920 && qs_surface_height(scene)==1080);
    assert(qs_surface_width(output)==2560 && qs_surface_height(output)==1440);
#endif
    struct qs_state higher={.output_lines=2160};
    reset(); assert(!qs_publish(&(struct qs_state){.output_lines=1620}) && !writes);
    reset(); assert(qs_publish(&higher) && writes==NR);
    for (unsigned i=QS_POOL_START;i<QS_POOL_START+QS_POOL_COUNT;i++) {
        uint64_t original, adjusted, applied;
        assert(qs_routes[i].size==8);
        memcpy(&applied,bytes[i],8);
        assert(applied==(6072ull<<20));
        memcpy(&original,qs_routes[i].before,8); memcpy(&adjusted,qs_routes[i].after,8);
        assert(original==(6236ull<<20) && adjusted==(6160ull<<20));
    }
    const char *const titles[]={"PPSA01547","PPSA38500"};
    for (unsigned t=0;t<sizeof titles/sizeof *titles;t++) {
        reset(); qs_begin_launch(titles[t]); qs_start();
        assert(qs_available && qs_installed && writes==NR);
        for (unsigned i=0;i<NR;i++) {
            reset(); qs_begin_launch(titles[t]); bytes[i][0]^=1;
            assert(!qs_publish(&higher) && !writes);
            qs_start(); assert(!writes && !qs_installed);
        }
    }
    assert(!game_title_known("PPSA385001") && !game_title_known("PPSA29660"));
    puts("PPSA01547 and PPSA38500 accept the shared renderer and reject changes at every site");
    reset(); model=0; qs_start(); assert(!writes);
    reset(); pro=1; qs_start(); assert(!writes);
    reset(); live=1; qs_start(); assert(!writes);
    static const char *const errors[]={NULL,"Missing ","Cannot read ","Incompatible "};
    for (int loaded=0;loaded<=1;loaded++)
    for (int primary=QS_FILE_OK;primary<=QS_FILE_UNTESTED;primary++)
    for (int alt=QS_FILE_OK;alt<=QS_FILE_UNTESTED;alt++) {
        reset();
        preloaded=loaded;
        qs_installed=qs_waiting=1;    /* the previous game had a valid module */
        file_result=(enum qs_module_result)primary;
        alt_result=(enum qs_module_result)alt;
        selections=0;
        qs_begin_launch("PPSA01547");
        assert(checked==(primary==QS_FILE_OK ? 2 : 3));
        int tested=primary==QS_FILE_OK || alt==QS_FILE_OK;
        if (!tested && primary==QS_FILE_UNTESTED) moved=0x220;
        else if (!tested && alt==QS_FILE_UNTESTED) moved=0x440;
        qs_start();
        if (tested || primary==QS_FILE_UNTESTED || alt==QS_FILE_UNTESTED) {
            const char *want=primary==(tested ? QS_FILE_OK : QS_FILE_UNTESTED) ? QS_MODULE_PATH : QS_ALT_MODULE_PATH;
            char expected[256];
            snprintf(expected,sizeof expected,"Selected %s (not a file we know) SHA-256 %s",want,
                     !strcmp(want,QS_MODULE_PATH) ? "abababababababababababababababababababababababababababababababab"
                                                  : "0404040404040404040404040404040404040404040404040404040404040404");
            assert(selections==1 && !strcmp(selection,expected));
            struct qs_state initial;
            assert(qs_available && qs_installed && !strcmp(qs_module_path,want));
            if (!loaded) {
                struct qs_report linking={.module=3,.phase=QS_LINKING};
                memcpy(state,&linking,sizeof linking);
                qs_tick(1);
                qs_tick(2);
            }
            memcpy(&initial,state,sizeof initial);
            assert(initial.report.linked==1 && (intptr_t)initial.api.dispatch==0x10140+moved);
            assert(!notice_count);        /* a converted module is normal here: named in the log, no message */
            assert(!strcmp(initial.module,want));
            assert(!strcmp(QS_SETTINGS_PATH,"/data/VI-QSSR/settings.txt"));
            assert(!strcmp(QS_SETTINGS_PATH ".tmp","/data/VI-QSSR/settings.txt.tmp"));
            assert(!strcmp(QS_LOG_PATH,"/data/VI-QSSR/payload.log"));
            continue;
        }
        qs_tick(100);
        assert(!selections);
        assert(!qs_publish(&higher));
        assert(!qs_available && !qs_module_path && !qs_installed && !qs_waiting);
        int error=primary==QS_FILE_MISSING ? alt : primary;
        assert(notice_count==1 && strstr(notice,errors[error])==notice);
        if (error==QS_FILE_MISSING)
            assert(strstr(notice,QS_MODULE) && strstr(notice,"/data/VI-QSSR/") && strstr(notice,"/data/QSSR/"));
        else assert(strstr(notice,primary==QS_FILE_MISSING ? QS_ALT_MODULE_PATH : QS_MODULE_PATH));
        assert(!reads && !lookups && !stops && !writes);
        file_result=QS_FILE_OK;
        qs_begin_launch("PPSA00000");
        qs_start();
        assert(checked==3 && !qs_available && !reads && !lookups && !stops && !writes);
        qs_begin_launch("PPSA38500");
        qs_start();
        assert(checked==4 && qs_available && qs_installed && writes==NR && notice_count==1);
    }
    /* A converted file is named, and only one that cannot load here gets a message. */
    static const struct { uint32_t fw; int bad; } files[][4]={
        {{0x4030000,0},{0x7400000,0},{0x13600000,0},{0,0}},
        {{0x4030000,1},{0x6990000,1},{0x7000000,0},{0x7400000,0}},
        {{0x4030000,1},{0x7400000,0},{0x11600000,0},{0,0}},
        {{0x4030000,1},{0x11600000,1},{0x12000000,0},{0x14400000,0}},
        {{0x4030000,1},{0x11600000,1},{0x12000000,0},{0x14400000,0}},
        {{0x7400000,1},{0x11600000,1},{0x12000000,0},{0,0}},
    };
    _Static_assert(sizeof files/sizeof *files==sizeof qs_files/sizeof *qs_files,"one row per file");
    for (size_t i=0;i<sizeof qs_files/sizeof *qs_files;i++) for (int j=0;j<4;j++) {
        uint8_t digest[32];
        char back[65];
        for (int k=0;k<32;k++) { unsigned v; assert(sscanf(qs_files[i].sha256+2*k,"%2x",&v)==1); digest[k]=v; }
        qs_hex(digest,back);
        assert(!strcmp(back,qs_files[i].sha256));
        notice_count=0;
        firmware=files[i][j].fw;
        qs_log_module(QS_MODULE_PATH,digest);
        assert(strstr(selection,qs_files[i].name) && strstr(selection,qs_files[i].sha256));
        assert(notice_count==files[i][j].bad);
        if (!j && i==1) assert(!strcmp(notice,"This libScePsmlMfsr2b.prx is converted for 7.00 to 11.60. It cannot load on firmware 4.03. Convert it for your firmware."));
    }
    firmware=0;
    static const struct { const char *text,*version; } status[]={
        {"version=1.0.2-lsfg4-test1\nbuild=release\n","1.0.2-lsfg4-test1"},{"build=release\r\nversion=1.0.1-lsfg4\r\n","1.0.1-lsfg4"},
        {"",NULL},{"version=\n",NULL},{"state=running\nmyversion=2\n",NULL}};
    for (size_t i=0;i<sizeof status/sizeof *status;i++) {
        char version[48];
        FILE *f=tmpfile();
        assert(f && fputs(status[i].text,f)>=0);
        rewind(f);
        assert(qs_fgng_version(f,version)==(status[i].version!=NULL));
        if (status[i].version) assert(!strcmp(version,status[i].version));
        fclose(f);
    }
    /* Both labels. The address is the one known for 01.002.001. */
    reset(); qs_begin_launch("PPSA38500");
    assert(strstr(lines_said,"Module label: SDK 4.00 (09040001/04000031)"));
    const uint32_t stock[6]={0x60,0,0x4942524f,5,0x10590001,0x07000038};
    static const uint32_t spots[]={0xa3ed980,(FG_SLOT&~4095u)+0xffe8,FG_SLOT&~4095u,(FG_SLOT&~4095u)+0x10000};
    for (int i=0;i<4;i++) {
        uint32_t sdk[2]={0};
        memcpy(params,stock,sizeof params);
        param_at=i ? spots[i] : FG_SLOT<0xa3ed980 && 0xa3ed980-FG_SLOT<0xf000 ? spots[0] : FG_SLOT+0x2f58;
        relro_gap=!i;
        assert(qs_game_label(sdk)==(i!=3));
        if (i==3) continue;
        assert(sdk[0]==0x10590001 && sdk[1]==0x07000038);
        params[0]=0x10; assert(!qs_game_label(sdk)); params[0]=0x60;
        params[1]=1; assert(!qs_game_label(sdk)); params[1]=0;
        params[5]=0; assert(!qs_game_label(sdk)); params[5]=0x07000038;
        params[2]^=1; assert(!qs_game_label(sdk));
    }
    relro_gap=0; param_at=FG_SLOT+0x2f58; memcpy(params,stock,sizeof params);
    struct qs_report refused_report={.phase=QS_UNAVAILABLE,.error=(int)0x80020063};
    memcpy(state,&refused_report,sizeof refused_report);
    lines_said[0]=0; notice_count=0; qs_check_labels();
    static const char refusal[]="Game label: SDK 7.00 (10590001/07000038)\nQSSR: the PS5 refused the module's label. "
        "Module: SDK 4.00 (09040001/04000031). Game: SDK 7.00 (10590001/07000038)\nMade /data/VI-QSSR/matched/";
    assert(!strncmp(lines_said,refusal,sizeof refusal-1));
    /* Shown twice, 20 seconds apart, then no more. */
    notice[0]=0;
    for (int64_t t=clock_ms;t<clock_ms+20000;t+=50) qs_note(t);
    assert(notice_count==1);
    for (int64_t t=clock_ms+20000;t<clock_ms+90000;t+=50) qs_note(t);
    assert(notice_count==2 && !strcmp(notice,"QSSR file matched to your game. Let GTA VI load fully, then restart it."));
    /* The next launch takes the copy. The user's own file stays the one it is made from. */
    assert(copies==1 && notice_count==2 && !strcmp(notice,"QSSR file matched to your game. Let GTA VI load fully, then restart it.") && !strcmp(copied_from,QS_MODULE_PATH));
    reset(); qs_start();
    struct qs_state taken; memcpy(&taken,state,sizeof taken);
    assert(qs_installed && qs_uses_copy && !strcmp(taken.module,QS_MATCH_PATH) && !strcmp(qs_own_path,QS_MODULE_PATH));
    /* Refused again with the right label: say so and stop there. */
    memcpy(state,&refused_report,sizeof refused_report);
    qs_check_labels();
    assert(copies==1 && notice_count==1 && strstr(notice,"refused the matched"));
    /* Loaded: nothing to do. */
    refused_report.error=0; memcpy(state,&refused_report,sizeof refused_report);
    qs_check_labels(); assert(copies==1 && notice_count==1);
    /* The game now has another label: the own file, and a new copy if that is refused. */
    params[5]=0x02000009; params[4]=0x08050001;
    reset(); qs_start(); memcpy(&taken,state,sizeof taken);
    assert(!qs_uses_copy && !strcmp(taken.module,QS_MODULE_PATH) && SAID("Not using "));
    refused_report.error=(int)0x80020063; memcpy(state,&refused_report,sizeof refused_report);
    qs_check_labels(); assert(copies==2 && copy_sdk[1]==0x02000009);
    /* Its label is not readable at the start: the copy, and a new one if it was the wrong one. */
    param_at=0; copy_sdk[1]=0x01000050;
    reset(); qs_start(); assert(qs_uses_copy && qs_installed);
    memcpy(state,&refused_report,sizeof refused_report);
    qs_check_labels(); assert(copies==2 && !notice_count && SAID("No matched copy made: a label"));
    param_at=FG_SLOT+0x2f58; qs_check_labels(); assert(copies==3 && copy_sdk[1]==0x02000009);
    /* Same label, a file for a newer firmware, a full disk, and a file without a label. */
    params[5]=0x04000031; params[4]=0x09040001; copy_there=0;
    reset(); qs_start(); memcpy(state,&refused_report,sizeof refused_report);
    qs_check_labels(); assert(copies==3 && !notice_count && SAID("the same already"));
    params[5]=0x02000009; qs_wrong_firmware=1;
    qs_check_labels(); assert(copies==3 && !notice_count && SAID("newer firmware"));
    qs_wrong_firmware=0; copy_fails=1;
    qs_check_labels(); assert(copies==4 && notice_count==1 && strstr(notice,"Could not write"));
    copy_fails=0; qs_sdk_at=0;
    qs_check_labels(); assert(copies==4 && notice_count==1);
    /* The file in the other folder is copied to the same place. */
    reset(); file_result=QS_FILE_MISSING; alt_result=QS_FILE_UNTESTED; qs_begin_launch("PPSA38500"); qs_start();
    memcpy(state,&refused_report,sizeof refused_report);
    qs_check_labels(); assert(copies==5 && !strcmp(copied_from,QS_ALT_MODULE_PATH));
    copy_there=0; reset();
    /* The notes: one a minute after the start, then every five minutes. */
    struct qs_report run={.active=1,.view_w=1920,.view_h=1080,.width=2560,.height=1440,.frames=1234,.bytes=76u<<20};
    memcpy(state,&run,sizeof run);
    qs_launched=0; lines_said[0]=0; qs_next_look=qs_next_note=60000;
    int said=0;
    for (int64_t t=0;t<=960000;t+=50) { qs_note(t); if (lines_said[0]) { ++said; if (said==1) assert(!strcmp(lines_said,
        "Running 1 min 0 s. QSSR on, 1920x1080 to 2560x1440, 1234 frames drawn, 0 kept TAA, 0 display rebuilds, 76 MiB, rc 0\n")); lines_said[0]=0; } }
    assert(said==4);
    qs_budget=5212ull<<20; settings.output=1440; qs_log_memory();
    assert(SAID("Graphics memory budget: 6236 MiB, 5212 after other mods, 5136 after QSSR"));
    reset(); pro=1; qs_start(); assert(SAID("Reason: this is a PS5 Pro"));
    FILE *fg=tmpfile(); char text[512];
    assert(fg && fputs("version=1\nstate=running\ncode=0\nwhy=\ngame_fps=30.0 shown_fps=60.0\nmode_live=30 to 60 (what runs)\nother=1\n",fg)>=0);
    rewind(fg); assert(qs_fgng_state(fg,text,sizeof text) && !strcmp(text,"state=running | code=0 | game_fps=30.0 shown_fps=60.0 | mode_live=30 to 60"));
    rewind(fg); char few[20]; qs_fgng_state(fg,few,sizeof few); assert(strlen(few)<sizeof few);
    fclose(fg);
    memcpy(params,stock,sizeof params);
    refused_report.error=0; memcpy(state,&refused_report,sizeof refused_report);
    param_at=0; lines_said[0]=0; qs_check_labels();
    assert(!strcmp(lines_said,"Game label: unknown\n"));
    char none[48];
    assert(!qs_fgng_version(NULL,none));
    puts("Both PRX paths, SHA-256 logging, tested priority, moved exports, settings and failure messages passed");
    reset(); file_result=QS_FILE_UNTESTED; preloaded=1;
    qs_begin_launch("PPSA01547"); qs_start();
    assert(!writes && !qs_available && !qs_installed && notice_count==1 && strstr(notice,"exports differ"));
    file_result=QS_FILE_OK;
    qs_begin_launch("PPSA01547"); qs_start();
    assert(qs_installed && notice_count==1);
    reset(); packets[0]=1; qs_start(); assert(!writes && !qs_installed);
    reset(); arena[0]=1; qs_start(); assert(!writes && !qs_installed);
    reset(); state[0]=1; qs_start(); assert(!writes && !qs_installed);
    reset(); bad_symbol=1; preloaded=1; qs_start(); assert(!writes && !qs_installed);
    reset(); bad_symbol=1; qs_start(); assert(qs_installed && qs_waiting);
    struct qs_report r={.module=3,.phase=QS_LINKING};
    memcpy(state,&r,sizeof r); qs_tick(1);
    struct qs_state bad;
    memcpy(&bad,state,sizeof bad);
    assert(!qs_waiting && bad.report.linked==2 && !bad.api.initialize);
    bad.report.phase=QS_UNAVAILABLE;
    memcpy(state,&bad,sizeof bad);
    qs_tick(1001);
    assert(notice_count==1 && strstr(notice,"export check failed"));
    for (unsigned i=1;i<=NR;i++) {
        reset(); fail=i; assert(!qs_publish(&higher) && !stopped && qs_original());
        reset(); fail=i; qs_start();
        assert(!stopped && !qs_installed && qs_original());
    }
    reset(); qs_start();
    assert(!stopped && qs_installed && writes==NR && qs_waiting);
    struct qs_state s;
    memcpy(&s,at(QS_STATE,sizeof s),sizeof s);
    assert(s.input_lines==1080 && s.output_lines==1440 && !s.report.enabled && s.start_module && s.sleep_us && !strcmp(s.module, QS_MODULE_PATH));
    for (unsigned i=0;i<NR;i++) assert(!memcmp(bytes[i],qs_routes[i].after,qs_routes[i].size));
    qs_tick(1);
    memcpy(state,&r,sizeof r); qs_tick(5);
    memcpy(&s,state,sizeof s);
    assert(!qs_waiting && s.report.linked==1 && s.api.dispatch);
    assert(s.start_disabled);
#if QS_IS_PRO == 0xe003cd0u
    assert(qs_routes[0].site==0x61f57b6 && qs_routes[1].site==0x61f5a43 && qs_routes[2].site==0x61f5ca0);
    assert(qs_routes[3].site==0x61f98e0 && qs_routes[4].site==0x36f9c5d);
    assert(qs_routes[5].site==0x6414689 && qs_routes[NR-1].site==0x84595c2);
#elif QS_IS_PRO == 0xe0e7650u
    assert(qs_routes[0].site==0x62e6c96 && qs_routes[1].site==0x62e6f23 && qs_routes[2].site==0x62e7180);
    assert(qs_routes[3].site==0x62eadc0 && qs_routes[4].site==0x384294b);
    assert(qs_routes[5].site==0x64fe389 && qs_routes[NR-1].site==0x84e4c92);
#endif
    live=render_ready=1;
    current=6; provider=QS_TAA; caps=0x120;
    r=(struct qs_report){.enabled=1,.active=1,.requested=1,.phase=QS_DRAWING,.frames=99};
    memcpy(state,&r,sizeof r);
    assert(qs_mode()==1);
    refresh[1]=1;
    assert(qs_request(0,100)==-2 && !refresh[0]);
    refresh[1]=0; provider=QS_UPSCALER;
    assert(qs_request(0,100)==-2 && !refresh[0]);
    provider=QS_TAA; refused=1;
    assert(qs_request(0,100)==-1 && !refresh[0] && state[offsetof(struct qs_report,requested)]==1);
    refused=0;
    for (int j=0;j<6;j++) {
        int target=j%2;
        assert(qs_request(target,5000*j+700)==0 && refresh[0]==1);
        assert(qs_mode()==target && qs_request(!target,5000*j+710)==-2);
        memcpy(&r,state,sizeof r);
        assert(r.active!=target && r.requested==target && caps==0x120);
        assert(current==6 && provider==QS_TAA);
        r.active=target; ++r.rebuilds; r.phase=target?QS_DRAWING:QS_STANDBY;
        memcpy(state,&r,sizeof r);
        refresh[0]=0;
        qs_tick(5000*j+1000);
        assert(!qs_change_until && qs_mode()==target && qs_sizes_at==5000*j+2500);
        qs_tick(5000*j+3000);
        assert(!qs_sizes_at && strstr(lines_said,target ? "QSSR: switched on" : "QSSR: switched off"));
    }
    /* Scroll twice, then rebuild once. No acknowledgement until a
       new frame is recorded at the requested dimensions. */
    memcpy(&r,state,sizeof r);
    r.input_pair=qs_size(input_index(1080)); r.view_h=1080; r.view_w=1920;
    memcpy(state,&r,sizeof r);
    assert(qs_stage_input(-1,27000)==-1 && qs_stage_input(QS_INPUT_COUNT,27000)==-1);
    assert(qs_stage_input(0,27000)==0 && qs_stage_input(1,28000)==0);
    qs_size_tick(&r,29000);
    assert(!refresh[0] && !qs_input_sent && qs_input_choice==1);
    qs_size_tick(&r,29400);
    assert(refresh[0] && qs_input_sent && qs_stage_input(3,29500)==-2);
    refresh[0]=0;
    r.input_pair=qs_size(1); ++r.rebuilds;
    qs_size_tick(&r,29600); assert(qs_input_sent);
    r.view_w=1976; r.view_h=1112; ++r.frames;
    memcpy(state,&r,sizeof r);
    qs_size_tick(&r,29700);
    assert(!qs_input_due && !qs_input_sent && !refresh[0]);
    assert(qs_set_sharpness(101)<0 && qs_set_sharpness(-1)<0);
    for (int i=0;i<=100;i++) {
        assert(!qs_set_sharpness(i));
        memcpy(&r,state,sizeof r);
        assert(r.sharpness==qs_float_bits(i/100.0f) && !refresh[0]);
    }
    assert(!qs_set_sharpness(0));
    assert(!qs_stage_input(4,30000));
    refused=1; qs_size_tick(&r,31500); refused=0;
    assert(!qs_input_due && !qs_input_sent && restored==1 && qs_input_choice==1);
    assert(qs_request(0,32000)==0);
    refresh[0]=0;
    qs_tick(45000);
    assert(!qs_change_until && qs_mode()==1 && state[offsetof(struct qs_report,requested)]==1);
    assert(!qs_stage_input(7,46000));
    qs_size_tick(&r,48000);
    assert(qs_input_sent && refresh[0]); refresh[0]=0;
    r.phase=QS_AUX; qs_size_tick(&r,64000);
    assert(qs_input_sent && !refresh[0]);
    r.phase=QS_BOUND; r.input_pair=qs_size(7); r.stage=0;
    qs_size_tick(&r,65000); assert(qs_input_sent && !refresh[0]);
    r.phase=QS_SKIPPED;
    qs_size_tick(&r,78000);
    assert(!qs_input_sent && refresh[0] && qs_input_choice==1);
    refresh[0]=0;
    r.active=r.requested=0; r.phase=QS_STANDBY;
    memcpy(state,&r,sizeof r);
    assert(!qs_stage_input(6,80000) && !qs_input_due && !refresh[0]);
    memcpy(&s,state,sizeof s);
    assert(s.input_request==qs_size(6) && s.report.input_pair==qs_size(7));
    r.enabled=0;
    memcpy(state,&r,sizeof r);
    assert(!qs_stage_input(0,81000) && !refresh[0] && qs_input_choice==0);
    qs_installed=0;
    assert(qs_request(1,82000)==0 && !refresh[0] && qs_mode()==-1);
    puts("QSSR guards, live switches with the TAA provider, busy/timeout and every graphics rollback passed");
}
