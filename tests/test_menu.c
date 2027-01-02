/* In-memory test of the same Display installer used by the PS5 build.
 * Optional LE_FIXTURE uses the unmodified Leonida 3.3.0 data_tab.h. */
#include <signal.h>
#include <sys/resource.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define DIR_ "src/obj"
#define QS_SETTINGS_PATH DIR_ "/settings.txt"
#include "data_qssr.h"
#include "settings.h"
#ifdef LE_FIXTURE
#include "data_tab.h"
#endif
static uint64_t g_base;
static int g_own_gone, writes, fail;
static const uint16_t qs_lines[]={QS_INPUT_LINES};
static uint8_t memory[0xe840000];
static int qs_read(uint64_t a,void *p,size_t n) {
    assert(a>=g_base && a-g_base+n<=sizeof memory);
    memcpy(p,memory+(a-g_base),n);
    return 0;
}
static int qs_matches(uint64_t a,const void *p,size_t n) {
    assert(a>=g_base && a-g_base+n<=sizeof memory);
    return !memcmp(memory+(a-g_base),p,n);
}
static int qs_put(uint64_t a,const void *p,size_t n) {
    assert(a>=g_base && a-g_base+n<=sizeof memory);
    memcpy(memory+(a-g_base),p,n);
    return ++writes!=fail;
}
static int settings_said;
static void lg(const char *s,...) { settings_said+=!strncmp(s,"Settings:",9); }
#define notify(...) ((void)0)
#include "menu.h"
static int mode,busy,sharp;
static int qs_request(int v,int64_t t) { (void)t; if (busy) return -1; mode=v; return 0; }
static int qs_mode(void) { return mode; }
static int qs_set_sharpness(int v) { sharp=v; return 0; }
static int soft=-1;
static int qs_set_textures(int v) { if (busy) return -1; soft=v; return 0; }
static int64_t now_ms(void) { return 9; }
static int staged=-1;
static int qs_stage_input(int i,int64_t t) { (void)t; if (busy) return -2; staged=i; return 0; }
#include "controls.h"

#include "menu_build.h"
#include "ownload.h"
/* Simulated launch, with the real menu readiness and ownership logic. */
#define OWN_MARK 0xe83f200u
#define OWN_MAGIC 0x4b4f4b434f4c424full
#define STATE_PAGES ((QS_STATE&~0xfffu)-0x2000u)
static int peer_present, loads, stops, g_pid, proven;
static int qs_block_proven(void) { return proven; }
static int game_stop(void) { assert(!stops); ++stops; return 0; }
static void game_cont(void) { assert(stops==1); --stops; }
static int le_running(void) { return peer_present; }
static int own_ensure(int pid,uint64_t base) {
    assert(pid==g_pid && base==g_base && !peer_present);
    uint8_t code[256];
    assert(ol_code(code)==(int)OL_BYTES);
#ifdef FG_PAD
    /* Wherever it is, it leads to the same places, and to its own words. */
    static const uint32_t to[]={OL_S+8,0xe800000u,OL_S+12,OL_S,OL_S+16,OL_S+8,OL_BACK};
    for (unsigned i=0;i<COUNT(to);i++) {
        uint32_t tail=i==5 ? 4 : 0;       /* an immediate follows this one */
        assert(rel_target(code+ol_rel[i].at,ol_cave+ol_rel[i].at)+tail==to[i]+(ol_rel[i].s ? ol_s-OL_S : 0));
    }
#endif
    ++loads;
    return 1;
}
#define OWN_LATER (-1)
#define OWN_TRIES 6
#include "menu_start.h"
static int tries;
static int try_open(int peer) { return open_display(peer,&tries); }
static int try_publish(enum menu_kind kind) {
    struct option_binding options;
    return find_options(&options) && publish_menu(kind,&options);
}

static void qput(unsigned at,uint64_t v) { memcpy(memory+at,&v,8); }
static uint64_t q(unsigned at) { uint64_t v; memcpy(&v,memory+at,8); return v; }
#define MOCK_ROOT 0x10000u
#define MOCK_TABLE 0x11000u
#define MOCK_LIST 0x12000u
#define MOCK_GROUP 0x12100u
#define MOCK_ID 0x70000001u
#define MOCK_SLOT (MOCK_TABLE+24)
static void list_fixture(void) {
    memset(memory+MOCK_ROOT,0,0x4000);
    qput(QS_LISTS_ROOT,g_base+MOCK_ROOT);
    qput(MOCK_ROOT+8,g_base+MOCK_TABLE);
    qput(MOCK_ROOT+16,3);
    for (unsigned i=0;i<9;i++) qput(QS_LISTS_CLASS+8*i,g_base+0x123456+32*i);
    struct option_entry table[]={
        {QS_WEATHER_ID,0,g_base+0xe818e50},
        {MOCK_ID,0,g_base+MOCK_LIST},
        {0x80000000u,0,0}
    };
    memcpy(memory+MOCK_TABLE,table,sizeof table);
    struct option_header h={.vt=g_base+QS_LISTS_CLASS,.groups=2,.at=g_base+MOCK_GROUP};
    memcpy(memory+MOCK_LIST,&h,sizeof h);
    struct option_copy temp={0};
    for (int i=0;i<2;i++) memset(temp.group[i].tag,-128,16);
    for (unsigned i=0;i<14;i++) assert(add_option(&temp,i,0xabc000u+i));
    memcpy(memory+MOCK_GROUP,temp.group,sizeof temp.group);
}
static void reset(void) {
    memset(memory+0xe800000,0,0x40000);
    list_fixture();
    memcpy(memory+LOOKUP_SITE,lookup_site_original,sizeof lookup_site);
    memcpy(memory+VISIT_SITE,visit_site_original,sizeof visit_site);
    settings=(struct preferences){1,1112,1440,0,1,1};
    writes=fail=busy=sharp=tries=0; mode=1;
}

static void small_list(void) {
    struct option_group group={0};
    memset(group.tag,-128,sizeof group.tag);
    for (unsigned i=0;i<5;i++) {
        group.tag[i]=(int8_t)(option_hash(i)&127);
        group.items[i]=(struct option_pair){i,0xabc000u+i};
    }
    qput(MOCK_LIST+offsetof(struct option_header,groups),1);
    memcpy(memory+MOCK_GROUP,&group,sizeof group);
    struct option_binding options;
    assert(find_options(&options) && options.id==MOCK_ID);
    unsigned found=0;
    for (int g=0;g<2;g++) for (int i=0;i<16;i++) {
        const struct option_group *block=&options.copy.group[g];
        if (block->tag[i]<0) continue;
        struct option_pair p=block->items[i];
        if (p.index<INPUT_FIRST) {
            assert(p.index<5 && p.label==0xabc000u+p.index);
            found++;
        }
    }
    assert(found==5 && !writes);
    memory[MOCK_LIST+offsetof(struct option_header,has_default)]=1;
    assert(!find_options(&options) && !writes);
}

#ifdef LE_FIXTURE
static void leonida(unsigned filters) {
    for (size_t i=0;i<COUNT(g_names);i++) {
        const struct pline *l=&g_names[i];
        for (size_t j=0;j<l->n;j++) {
            unsigned byte;
            assert(sscanf(l->new_+j*2,"%2x",&byte)==1);
            memory[l->rva+j]=(uint8_t)byte;
        }
    }
    for (size_t i=0;i<COUNT(g_names_ptrs);i++) {
        unsigned a=g_names_ptrs[i];
        qput(a,q(a)-0x400000+g_base);
    }
    unsigned to=0;
    for (unsigned i=0;i<65;i++) {
        uint64_t obj=q(ROWS+i*8);
        uint32_t title=(uint32_t)(q((uint32_t)(obj-g_base)+0x60)-g_base)+16;
        if ((filters&1) && (title==OWNTOG_TITLE_26 || title==OWNTOG_TITLE_27)) continue;
        if ((filters&2) && title==OWNTOG_TITLE_52) continue;
        qput(ROWS+8*to++,obj);
    }
    while (to<66) qput(ROWS+8*to++,0);
    memset(memory+0xe818e00,0xab,0x1a0); /* live weather list */
    memset(memory+0xe80f200,0xcd,512);    /* user's live controls */
}
#endif
struct snapshot {
    uint8_t block[0x40000],lookup[8],visit[5],heap[0x4000];
};
static struct snapshot before;
static void take(void) {
    memcpy(before.heap,memory+MOCK_ROOT,sizeof before.heap);
    memcpy(before.block,memory+0xe800000,sizeof before.block);
    memcpy(before.lookup,memory+LOOKUP_SITE,8);
    memcpy(before.visit,memory+VISIT_SITE,5);
}
static void unchanged(void) {
    assert(!memcmp(before.heap,memory+MOCK_ROOT,sizeof before.heap));
    assert(!memcmp(before.block,memory+0xe800000,sizeof before.block));
    assert(!memcmp(before.lookup,memory+LOOKUP_SITE,8));
    assert(!memcmp(before.visit,memory+VISIT_SITE,5));
}
#ifdef FG_PAD
/* FGNG's two hooks. FGNG_MENU names its real menu code (made for 0x8EC9300, its
   text piece first), else a stand-in of the same shape. */
static uint32_t fg_text,fg_rows;
static void fgng(unsigned at) {
    memset(memory+FG_PAD,0,FG_PAD_END-FG_PAD);
    memset(memory+QS_STATE,0,0x300);
    uint8_t *code=memory+at;
    const char *real=getenv("FGNG_MENU");
    fg_text=at;
    if (real) {
        FILE *f=fopen(real,"rb");
        assert(f && at==FG_PAD);
        size_t n=fread(code,1,0x800,f);
        fclose(f);
        fg_rows=at+(uint32_t)strtoul(getenv("FGNG_ROWS"),NULL,16);
        assert(n>0x400);
    } else {
        memcpy(code+0x20,lookup_site_original,8);
        memset(code,0x90,0x20);
        code[0x28]=0xe9; rel_put(code+0x29,at+0x29,LOOKUP_SITE+8);
        static const uint8_t rows[]={0x53,0x41,0x56,0x41,0x57,0xe8,0,0,0,0,0x41,0x5f,0x41,0x5e,0x5b,0xc3};
        fg_rows=at+0x200;
        memcpy(code+0x200,rows,sizeof rows);
        rel_put(code+0x206,at+0x206,game_visit());
    }
    memory[LOOKUP_SITE]=0xe9; rel_put(memory+LOOKUP_SITE+1,LOOKUP_SITE+1,fg_text);
    memset(memory+LOOKUP_SITE+5,0x90,3);
    memory[VISIT_SITE]=0xe8; rel_put(memory+VISIT_SITE+1,VISIT_SITE+1,fg_rows);
}
static void behind(void) {
    static uint8_t was[FG_PAD_END-FG_PAD];
    uint8_t sites[13];
    const int real=getenv("FGNG_MENU")!=NULL;
    for (unsigned at=FG_PAD;at<=FG_PAD+(real?0:0x2800);at+=0x940) {
        reset(); fgng(at); ol_home(); loads=0;
        memcpy(was,memory+FG_PAD,sizeof was);
        memcpy(sites,memory+LOOKUP_SITE,8); memcpy(sites+8,memory+VISIT_SITE,5);
        assert(menu_kind()==BEHIND_FGNG);
        assert(!memcmp(was,memory+FG_PAD,sizeof was));
        assert(try_open(0)==1 && loads==1 && !stops);
        assert(ol_cave!=OL_CAVE && ol_s==FG_OL_S);
        for (unsigned i=0;i<OL_BYTES;i++) assert(!was[ol_cave-FG_PAD+i]);
        /* FGNG's own hooks are as it wrote them, and 8 bytes of its code changed at most. */
        assert(!memcmp(sites,memory+LOOKUP_SITE,8) && !memcmp(sites+8,memory+VISIT_SITE,5));
        unsigned changed=0;
        for (unsigned i=0;i<sizeof was;i++) changed+=was[i]!=memory[FG_PAD+i];
        assert(changed && changed<=8);
        assert(menu_kind()==INCOMPATIBLE);        /* never twice */
        if (at==FG_PAD && g_base==0x400000) {
            FILE *f=fopen(DIR_ "/fgng.bin","wb");
            assert(f);
            fwrite(memory+0xe800000,1,0x40000,f); fwrite(memory+STATE_PAGES,1,0x4000,f);
            fwrite(memory+FG_PAD,1,FG_PAD_END-FG_PAD,f);
            fwrite(memory+LOOKUP_SITE,1,8,f); fwrite(memory+VISIT_SITE,1,5,f);
            assert(!fclose(f));
        }
        const int all=writes;
        for (int i=1;i<all;i++) {                 /* any failed write leaves FGNG's menu whole */
            reset(); fgng(at); ol_home(); fail=i;
            assert(try_open(0)<0);
            assert(!memcmp(was,memory+FG_PAD,sizeof was) && !memcmp(sites,memory+LOOKUP_SITE,8) && !memcmp(sites+8,memory+VISIT_SITE,5));
        }
        if (real) break;
        /* two handoffs, or none: left alone */
        reset(); fgng(at); memcpy(memory+at+0x100,memory+at+0x28,5); rel_put(memory+at+0x101,at+0x101,LOOKUP_SITE+8);
        assert(menu_kind()==INCOMPATIBLE);
        reset(); fgng(at); memory[at+0x205]=0x90;
        assert(menu_kind()==INCOMPATIBLE);
    }
    ol_home();
    reset(); fgng(FG_PAD); memset(memory+FG_PAD+0x800,0xcc,FG_PAD_END-FG_PAD-0x800); memset(memory+FG_PAD+0x400,0xcc,0x400);
    memset(memory+FG_PAD+0x30,0xcc,0x1d0); if (!real) { memset(memory+FG_PAD+0x210,0xcc,0x1f0); assert(try_open(0)<0 && !writes);
        /* QSSR's code already runs in the block: no loader is needed, so no room for one. */
        proven=1; loads=0; assert(try_open(0)==1 && loads==1 && !stops && ol_cave==OL_CAVE); proven=0; }
    ol_home(); loads=0;
    memset(memory+FG_PAD,0,FG_PAD_END-FG_PAD);
}
#endif
static void dump(const char *path) {
    FILE *f=fopen(path,"wb");
    assert(f && fwrite(memory+0xe800000,1,0x40000,f)==0x40000);
    assert(fwrite(memory+STATE_PAGES,1,0x4000,f)==0x4000);
    assert(fclose(f)==0);
}
static void check(enum menu_kind kind,const char *path) {
#if HAS_LE_MENU
    int r=kind==ALONE ? 0 : le_length((const uint64_t *)(memory+ROWS));
#else
    int r=0;
#endif
    assert(r>=0);
    unsigned n=(unsigned)q(LABELS);
    take();
    assert(menu_kind()==kind);
    assert(try_publish(kind));
    int trials=writes;
    assert(q(MOCK_SLOT)==published_list() && bound_options.id==MOCK_ID);
    assert(q(MOCK_TABLE+8)==g_base+0xe818e50);
    assert(!memcmp(memory+MOCK_LIST,before.heap+(MOCK_LIST-MOCK_ROOT),0x1000));
    /* Simulate a menu reload. Reattach only for an identical list. */
    qput(MOCK_SLOT,g_base+MOCK_LIST);
    memory[MOCK_GROUP+20]^=1;
    refresh_options();
    assert(q(MOCK_SLOT)==g_base+MOCK_LIST && writes==trials);
    memory[MOCK_GROUP+20]^=1;
    refresh_options();
    refresh_options();
    assert(q(MOCK_SLOT)==published_list() && writes==trials+1);
    assert(q(LABELS)==n+QS_LABELS && !q(ROWS+(r+QS_COUNT)*8));
    assert(!memcmp(memory+ROWS,before.block+(ROWS-0xe800000),8*r));
#if HAS_LE_MENU
    if (kind==WITH_LE) {
        for (unsigned i=0;i<n;i++) {
            unsigned key=LABELS+8+i*16;
            assert(q(key)==le_keys[i]);
            size_t object=q(key+8)-g_base;
            assert(!memcmp(memory+object,before.block+(LABELS-0xe800000)+8+16*(n+i),16));
        }
        assert(!memcmp(memory+0xe80f200,before.block+0xf200,512));
        assert(!memcmp(memory+0xe818800,before.block+0x18800,0x800));
        assert(!memcmp(before.lookup,memory+LOOKUP_SITE,8) && !memcmp(before.visit,memory+VISIT_SITE,5));
    }
#endif
    for (int i=0;i<QS_COUNT;i++) {
        struct row row;
        qs_read(q(ROWS+(r+i)*8),&row,sizeof row);
        uint32_t record[20];
        qs_read(row.record,record,sizeof record);
        assert(record[0]==DISPLAY_PAGE && record[1]==DISPLAY_PAGE);
        assert(record[2]==label_keys[0] && record[4]==label_keys[1+2*i]);
        assert(row.value==g_base+QS_AREA+4*i);
    }
    if (path) dump(path);
    menu_begin();
    struct display *d=(struct display *)(memory+QS_AREA);
    assert(d->values[1]==INPUT_FIRST+1 && d->values[2]==OUTPUT_FIRST);
    for (unsigned i=0;i<QS_INPUT_COUNT;i++) for (unsigned j=0;j<QS_OUTPUT_COUNT;j++) {
        d->values[1]=INPUT_FIRST+i; d->values[2]=OUTPUT_FIRST+j;
        controls_tick(8);
        assert(staged==(int)i && settings.input==qs_lines[i] && settings.output==output_lines[j]);
        struct display reopened;
        make_display(&reopened,MOCK_ID);
        assert(!memcmp(d->values,reopened.values,sizeof d->values));
    }
    d->values[0]=0; d->values[1]=INPUT_FIRST+4; d->values[2]=OUTPUT_FIRST+2; d->values[3]=53;
    assert(d->values[4]==1 && ((struct row *)(memory+(q(ROWS+(r+4)*8)-g_base)))->type==0x10000);
    d->values[4]=0;
    controls_tick(10);
    assert(!soft && !settings.textures);
    assert(!mode && settings.input==960 && settings.output==2160 && sharp==53);
    assert(!strcmp((char *)memory+(d->texts[3].text-g_base),"QSSR Input"));
    busy=1; d->values[4]=1; controls_tick(11); assert(!d->values[4] && !settings.textures);
    busy=0; d->values[4]=2; controls_tick(11); assert(!d->values[4]);
    busy=1; d->values[0]=1; d->values[1]=OUTPUT_FIRST; d->values[2]=1800; d->values[3]=223;
    controls_tick(12);
    assert(!d->values[0] && d->values[1]==INPUT_FIRST+4 && d->values[2]==OUTPUT_FIRST+2 && d->values[3]==53);
    /* Not while a change is running, and back to the old size when one fails. */
    d->values[1]=INPUT_FIRST; controls_tick(13);
    assert(d->values[1]==INPUT_FIRST+4 && settings.input==960 && staged==4);
    busy=0; d->values[1]=INPUT_FIRST; controls_tick(14);
    assert(!staged && settings.input==1440);
    qs_restore_choice(4);
    assert(d->values[1]==INPUT_FIRST+4 && settings.input==960 && save_at==9);
    controls_tick(8);
    assert(staged==0 && d->values[1]==INPUT_FIRST+4);
    /* Scrolling through the sizes is one line in the log. */
    settings_said=0;
    for (int i=0;i<4;i++) { d->values[1]=INPUT_FIRST+i; controls_tick(1000+500*i); }
    d->values[1]=INPUT_FIRST+4; controls_tick(3000);
    controls_tick(4999); assert(!settings_said);
    controls_tick(5000); controls_tick(9000); assert(settings_said==1);
    /* No row has the settings page. What the file says stays, also when it was edited meanwhile. */
    static const struct { const char *was; int memory,want; } page[]={{NULL,0,0},{NULL,1,1},{"Input=480p\n",0,0},{"SettingsPage=Off\n",1,0},
        {"SettingsPage=2\n",0,0},{"QSSR=On\nSettingsPage=On\nInput=480p\n",0,1}};
    FILE *f;
    struct preferences p;
    for (unsigned i=0;i<COUNT(page);i++) {
        remove(QS_SETTINGS_PATH);
        if (page[i].was) { f=fopen(QS_SETTINGS_PATH,"w"); assert(f); fputs(page[i].was,f); fclose(f); }
        settings.page=page[i].memory; assert(save_settings());
        f=fopen(QS_SETTINGS_PATH,"r"); assert(f); p=read_settings(f); rewind(f);
        assert(page_line(f)==page[i].want && p.page==page[i].want && p.input==960 && p.output==2160 && p.sharpness==53); fclose(f);
    }
    /* When the payload is loaded: a file without the line gets it at its end, once. The rest stays. */
    static const struct { const char *was,*is; int on; } load[]={
        {"QSSR=On\nInput=960p\nOutput=2160p\nSharpness=53\nSharpTextures=Off\n","QSSR=On\nInput=960p\nOutput=2160p\nSharpness=53\nSharpTextures=Off\nSettingsPage=Off\n",0},
        {"# mine\r\n Input = 480p # low\r\nOther=7","# mine\r\n Input = 480p # low\r\nOther=7\nSettingsPage=Off\n",0},
        {"#SettingsPage=On\n","#SettingsPage=On\nSettingsPage=Off\n",0},{"","SettingsPage=Off\n",0},
        {"# mine\nSettingsPage=On","# mine\nSettingsPage=On",1},{"SettingsPage=Off\nQSSR=On\n","SettingsPage=Off\nQSSR=On\n",0},
        {"SettingsPage=2\n","SettingsPage=2\n",0}};
    for (unsigned i=0;i<COUNT(load);i++) {
        f=fopen(QS_SETTINGS_PATH,"wb"); assert(f); fputs(load[i].was,f); fclose(f);
        for (int again=0;again<2;again++) {
            char is[256]={0};
            assert(page_at_load(QS_SETTINGS_PATH)==load[i].on);
            f=fopen(QS_SETTINGS_PATH,"rb"); assert(f && fread(is,1,sizeof is-1,f)); fclose(f);
            assert(!strcmp(is,load[i].is));
        }
    }
    remove(QS_SETTINGS_PATH);
    assert(page_at_load(QS_SETTINGS_PATH)==0 && !fopen(QS_SETTINGS_PATH,"r"));
    assert(page_at_load("/proc/version")==-1);      /* can be read, not written */
    /* No room left: the file cannot grow. */
    f=fopen(QS_SETTINGS_PATH,"wb"); assert(f); fputs("QSSR=On\n",f); fclose(f);
    struct rlimit old,full;
    assert(!getrlimit(RLIMIT_FSIZE,&old));
    full=old; full.rlim_cur=8;
    signal(SIGXFSZ,SIG_IGN); assert(!setrlimit(RLIMIT_FSIZE,&full));
    const int no_room=page_at_load(QS_SETTINGS_PATH);
    assert(!setrlimit(RLIMIT_FSIZE,&old) && no_room==-1);
    remove(QS_SETTINGS_PATH);
    settings.page=1;
    save_at=1; flush_settings();
    f=fopen(QS_SETTINGS_PATH,"r");
    assert(f);
    p=read_settings(f);
    fclose(f);
    assert(!p.enabled && p.input==960 && p.output==2160 && p.sharpness==53 && !p.textures && p.page==1);      /* kept, though no row has it */
    writes=0;
    assert(!try_publish(kind) && !writes);
    memcpy(memory+MOCK_ROOT,before.heap,sizeof before.heap);
    memcpy(memory+0xe800000,before.block,sizeof before.block);
    memcpy(memory+LOOKUP_SITE,before.lookup,8);
    memcpy(memory+VISIT_SITE,before.visit,5);
    for (int i=1;i<=trials;i++) {
        writes=0; fail=i;
        assert(!try_publish(kind));
        unchanged();
    }
    writes=fail=0;
    memory[QS_AREA+120]=3;
    assert(!try_publish(kind) && !writes);
    memory[QS_AREA+120]=0;
    if (kind==WITH_LE) {
        memory[ROWS]^=8;
        assert(!try_publish(kind) && !writes);
        memory[ROWS]^=8;
        memory[LABELS+8]^=1;
        assert(!try_publish(kind) && !writes);
        memory[LABELS+8]^=1;
    }
    memory[LOOKUP_SITE]^=2;
    assert(!try_publish(kind) && !writes);
    memory[LOOKUP_SITE]^=2;
    unchanged();
}
static int conflict(const char *line) {
    FILE *f=tmpfile();
    assert(f); fputs(line,f); rewind(f);
    int r=le_conflict(f);
    fclose(f);
    return r;
}
int main(void) {
    assert(conflict("1080p=1\n") && conflict("720p = On\n") && conflict("PSSR auto exposure=1\n"));
    assert(!conflict("1080p=0\nQSSR input 1080p=1\n120 Hz=1\n720p=0\n"));
    g_base=0x400000;
    reset();
    small_list();
    reset();
    assert(try_open(-1)<0 && !writes && !loads);
    qput(QS_LISTS_ROOT,0);
    assert(!try_open(0) && !writes && !loads);
    list_fixture();
    qput(MOCK_TABLE+8,g_base+MOCK_LIST);
    qput(MOCK_SLOT,0);
    assert(!try_open(0) && !writes && !loads && !tries && !stops);
    list_fixture();
    struct option_binding snapshot;
    assert(find_options(&snapshot));
    memory[MOCK_GROUP+20]^=1;
    assert(!publish_menu(ALONE,&snapshot) && !writes);
    list_fixture();
    memory[MOCK_GROUP]^=1;
    assert(!try_publish(ALONE) && !writes);
    list_fixture();
    assert(try_open(0)==1 && loads==1 && !stops);
    loads=0;
#ifdef LE_FIXTURE
    for (int first=0;first<2;first++) {
        reset();
        /* Both payloads start before GTA. The launch-time snapshot, not
         * their start order, determines who prepares the menu storage. */
        peer_present=first;
        int startup=le_running();
        peer_present=1;
        int peer=le_running();
        assert(peer && startup==first);
        assert(!try_open(peer) && !loads && !writes);
        qput(OWN_MARK,OWN_MAGIC);
        assert(!try_open(peer) && !loads && !writes);
        leonida(3);
        assert(try_open(peer)==1 && !loads && !stops);
        assert(q(LABELS)==COUNT(le_keys)+QS_LABELS);
    }
    reset();
    assert(try_open(0)<0 && !loads && !writes);
#endif
    static const uint64_t bases[]={0x400000,0x21248000,0x4400120000};
    for (size_t b=0;b<COUNT(bases);b++) {
        g_base=bases[b];
        reset();
        reset();
        check(ALONE,b==0 ? DIR_ "/solo.bin" : NULL);
#ifdef FG_PAD
        behind();
#endif
#ifdef LE_FIXTURE
        for (unsigned filter=0;filter<4;filter++) {
            reset();
            leonida(filter);
            check(WITH_LE,b==0 && !filter ? DIR_ "/both.bin" : NULL);
        }
#endif
    }
    puts("Menu, preserved labels, controls, config, duplicate and bad layout guards, and rollback passed");
}
