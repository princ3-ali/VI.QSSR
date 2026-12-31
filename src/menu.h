/* Native Display page. Reuse the game's single Settings visitor and text lookup.
 * With Leonida 3.3.0 present, only the validated data extension runs. */
#pragma once
#include <stddef.h>
#include "menu_abi.h"
#define COUNT(a) (sizeof(a)/sizeof *(a))
#define QS_AREA 0xe826000u   /* free interval after the Settings pictures in 3.3 */
#define QS_COUNT 5
#include "resolutions.h"
struct entry { uint64_t key,object; };
struct phrase { uint64_t vt,text; };
struct row {
    uint64_t self,pad,value,vt,link,metadata,reserved[2];
    uint32_t id,type,mask,unused[3];
    uint64_t field,record;
};
struct display {
    uint32_t values[QS_COUNT];
    uint32_t titles[QS_COUNT][20];
    struct row rows[QS_COUNT];
    uint64_t text_vt[8];
    struct phrase texts[QS_LABELS], saved[QS_LABELS];
    char strings[QS_LABELS][64];
};
_Static_assert(sizeof(struct row)==104 && offsetof(struct row,field)==0x58, "Settings row");
_Static_assert(sizeof(struct display)<=0x1000, "QSSR menu exceeds its reservation");
_Static_assert(sizeof(struct entry)==sizeof(struct phrase), "label layout");

enum menu_kind { INCOMPATIBLE, ALONE, WITH_LE, BEHIND_FGNG };
#ifdef FG_PAD
/* FGNG owns the same two hooks. Chain behind it: redirect the references its
   code uses to go on into the game. */
#define VISIT_BEHIND (VISIT-5)
static uint32_t rel_target(const uint8_t *rel,uint32_t at) {
    uint32_t v;
    memcpy(&v,rel,4);
    return at+4+v;
}
static void rel_put(uint8_t *rel,uint32_t at,uint32_t to) {
    uint32_t v=to-(at+4);
    memcpy(rel,&v,4);
}
static uint32_t game_visit(void) { return rel_target(visit_site_original+1,VISIT_SITE+1); }
static int find_fgng(uint32_t *text_rel,uint32_t *visit_rel) {
    uint8_t text_site[5],visit[5];
    static uint8_t code[0x800];
    if (qs_read(g_base+LOOKUP_SITE,text_site,5) || qs_read(g_base+VISIT_SITE,visit,5) ||
        text_site[0]!=0xe9 || visit[0]!=0xe8) return 0;
    const uint32_t text=rel_target(text_site+1,LOOKUP_SITE+1),rows=rel_target(visit+1,VISIT_SITE+1);
    if (text<FG_PAD || rows>=FG_PAD_END || rows<=text || rows-text>=sizeof code) return 0;
    const uint32_t size=FG_PAD_END-text<sizeof code ? FG_PAD_END-text : sizeof code;
    if (qs_read(g_base+text,code,size)) return 0;
    unsigned texts=0,visits=0;
    for (uint32_t i=0;i+5<=size;i++) {
        const uint32_t to=rel_target(code+i+1,text+i+1);
        if (code[i]==0xe9 && to==LOOKUP_SITE+sizeof lookup_site_original) *text_rel=text+i+1,texts++;
        if (code[i]==0xe8 && to==game_visit()) *visit_rel=text+i+1,visits++;
    }
    return texts==1 && visits==1 && *text_rel<rows && *visit_rel>rows;
}
/* Entered after the game's first eight bytes, so a hit has to undo them. */
static size_t lookup_behind(uint8_t *out) {
    static const uint8_t hit[]={0x41,0x5e,0x41,0x5f,0x5d,0xc3};       /* pop r14, r15, rbp; ret */
    enum { RET=0x30, MISS=RET+sizeof hit, TEXT=0x3e };
    _Static_assert(MISS+5<=TEXT,"the text functions follow");
    for (size_t i=0;i<COUNT(text_class);i++) if (text_class[i]<LOOKUP+TEXT) return 0;
    memcpy(out,lookup_body,sizeof lookup_body);
    out[0x12]+=MISS-0x31;
    out[0x29]+=MISS-0x31;
    memcpy(out+RET,hit,sizeof hit);
    out[MISS]=0xe9;
    rel_put(out+MISS+1,LOOKUP+MISS+1,LOOKUP_SITE+sizeof lookup_site_original);
    return sizeof lookup_body;
}
/* As visit_body, but returns the game's answer to FGNG. */
static size_t visit_behind(uint8_t *out) {
    static const uint8_t start[]={0x53,0xe8,0,0,0,0,0x50,0x48,0x83,0xec,0x08};   /* push rbx; call; push rax; sub rsp,8 */
    static const uint8_t end[]={0x48,0x83,0xc4,0x08,0x58,0x5b,0xc3};             /* add rsp,8; pop rax; pop rbx; ret */
    enum { FROM=6, TO=sizeof visit_body-2 };
    memcpy(out,start,sizeof start);
    rel_put(out+2,VISIT_BEHIND+2,game_visit());
    memcpy(out+sizeof start,visit_body+FROM,TO-FROM);
    memcpy(out+sizeof start+TO-FROM,end,sizeof end);
    return sizeof start+TO-FROM+sizeof end;
}
_Static_assert(sizeof lookup_body==79 && sizeof visit_body==62 && sizeof lookup_site_original==8,"review the bodies behind FGNG");
#endif
static enum menu_kind menu_kind(void) {
    if (qs_matches(g_base+LOOKUP_SITE,lookup_site_original,sizeof lookup_site_original) &&
        qs_matches(g_base+VISIT_SITE,visit_site_original,sizeof visit_site_original)) return ALONE;
#if HAS_LE_MENU
    if (qs_matches(g_base+LOOKUP_SITE,lookup_site,sizeof lookup_site) &&
        qs_matches(g_base+VISIT_SITE,visit_site,sizeof visit_site) &&
        qs_matches(g_base+LOOKUP,lookup_body,sizeof lookup_body) &&
        qs_matches(g_base+VISIT,visit_body,sizeof visit_body) &&
        qs_matches(g_base+ACCESS,access_body,sizeof access_body)) return WITH_LE;
#endif
#ifdef FG_PAD
    uint32_t text_rel,visit_rel;
    if (find_fgng(&text_rel,&visit_rel)) return BEHIND_FGNG;
#endif
    return INCOMPATIBLE;
}

static const uint16_t output_lines[]={QS_OUTPUT_LINES};
static unsigned output_choice(int lines) {
    for (unsigned i=0;i<QS_OUTPUT_COUNT;i++)
        if (output_lines[i]==lines) return OUTPUT_FIRST+i;
    return OUTPUT_FIRST;
}
static void make_display(struct display *d,uint32_t list_id) {
    memset(d,0,sizeof *d);
    uint64_t area=g_base+QS_AREA;
    int current=input_index(settings.input);
    d->values[0]=settings.enabled;
    d->values[1]=INPUT_FIRST+current;
    d->values[2]=output_choice(settings.output);
    d->values[3]=settings.sharpness;
    d->values[4]=settings.textures;
    for (size_t i=0;i<COUNT(text_class);i++) d->text_vt[i]=g_base+text_class[i];
    for (int i=0;i<QS_LABELS;i++) {
        snprintf(d->strings[i],sizeof d->strings[i],"%s",label_text[i]);
        d->texts[i]=(struct phrase){area+offsetof(struct display,text_vt),
            area+offsetof(struct display,strings)+sizeof d->strings[i]*i};
    }
    for (int i=0;i<QS_COUNT;i++) {
        uint32_t *t=d->titles[i];
        t[0]=t[1]=DISPLAY_PAGE;
        t[2]=label_keys[0]; t[3]=1;
        t[4]=label_keys[1+i*2]; t[5]=label_keys[2+i*2];
        t[9]=980-i;
        if (i==1 || i==2) {
            t[6]=2; /* GTA list selector */
            t[7]=list_id;
            t[10]=t[13]=i==1 ? INPUT_FIRST : OUTPUT_FIRST;
            t[11]=t[14]=(i==1 ? OUTPUT_FIRST : OUTPUT_END)-1;
            t[12]=1;
        } else if (i==3) {
            t[6]=1; /* Sharpness is the only slider */
            t[11]=100;
            t[12]=1;
        }
        uint64_t at=area+offsetof(struct display,rows)+i*sizeof(struct row);
        d->rows[i]=(struct row){.self=at+0x18,.value=area+i*4,.vt=g_base+ROW_VT,
            .link=at+0x28,.metadata=at+0x58,.id=row_keys[i],.type=0x10000u+(i && i!=4 ? 6u : 0u),
            .mask=0xffff,.field=g_base+VT,.record=area+offsetof(struct display,titles)+80*i};
    }
}

#if HAS_LE_MENU
/* The stock visitor walks a null-terminated list. These are the only filters
 * Leonida 3.3 applies when constructing that list (base PS5 and region). */
static int le_length(const uint64_t *rows) {
    for (unsigned mask=0;mask<4;mask++) {
        unsigned n=0;
        for (unsigned i=0;i<COUNT(le_rows);i++) {
            if ((mask&1) && (i==le_hide[0] || i==le_hide[1])) continue;
            if ((mask&2) && i==le_hide[2]) continue;
            if (rows[n]!=g_base+le_rows[i]) break;
            n++;
        }
        if (n==COUNT(le_rows)-((mask&1)?2:0)-(mask>>1) && rows[n]==0) return (int)n;
    }
    return -1;
}
#endif

/* All expected bytes are checked before the first write. Include the
 * attempted write in rollback even on a readback error. */
struct edit { uint32_t rva; size_t n; const void *next; size_t at; };
static struct edit edits[16];
static uint8_t previous[8192];
static unsigned edit_count;
static size_t used;

static int plan(uint32_t rva,const void *expected,const void *next,size_t n) {
    if (edit_count==COUNT(edits) || n>sizeof previous-used) return 0;
    uint8_t *p=previous+used;
    if (qs_read(g_base+rva,p,n)) return 0;
    if (expected) {
        if (memcmp(p,expected,n)) return 0;
    } else for (size_t i=0;i<n;i++) if (p[i]) return 0;
    edits[edit_count++]=(struct edit){rva,n,next,used};
    used+=n;
    return 1;
}

static int publish_menu(enum menu_kind kind,const struct option_binding *options) {
    struct display d;
    struct entry added[QS_LABELS];
#if HAS_LE_MENU
    struct entry first[QS_LABELS], moved[QS_LABELS];
    uint64_t rows[COUNT(le_rows)+QS_COUNT+1]={0};
#endif
    uint64_t add[QS_COUNT+1]={0};
    uint64_t cls[COUNT(row_class)], ids[COUNT(fields)], host[COUNT(visitor)];
    uint64_t n=0;
    unsigned r=0;
    const uint8_t *lookup=lookup_body,*visit=visit_body;
    size_t lookup_size=sizeof lookup_body,visit_size=sizeof visit_body;
    uint32_t visit_at=VISIT;
#ifdef FG_PAD
    uint32_t text_rel=0,visit_rel=0;
    uint8_t behind[2][96],leads[2][4];
    if (kind==BEHIND_FGNG) {
        if (!find_fgng(&text_rel,&visit_rel)) return 0;
        if (!(lookup_size=lookup_behind(behind[0]))) return 0;
        visit_size=visit_behind(behind[1]);
        lookup=behind[0]; visit=behind[1]; visit_at=VISIT_BEHIND;
        rel_put(leads[0],text_rel,LOOKUP);
        rel_put(leads[1],visit_rel,VISIT_BEHIND);
    }
#endif
    edit_count=used=0;
    if (kind==INCOMPATIBLE || menu_kind()!=kind) return 0;
    make_display(&d,options->id);
    for (size_t i=0;i<COUNT(row_class);i++) cls[i]=g_base+row_class[i];
    for (size_t i=0;i<COUNT(visitor);i++) host[i]=g_base+visitor[i];
    for (size_t i=0;i<COUNT(fields);i++)
        ids[i]=(!(i&1) && fields[i]) ? g_base+fields[i] : fields[i];
    if (kind==WITH_LE) {
#if HAS_LE_MENU
        if (!qs_matches(g_base+VT,cls,sizeof cls) || !qs_matches(g_base+FIELDS,ids,sizeof ids) ||
            !qs_matches(g_base+VISITOR,host,sizeof host) ||
            qs_read(g_base+ROWS,rows,sizeof rows) || qs_read(g_base+LABELS,&n,8) ||
            n!=COUNT(le_keys)) return 0;
        int count=le_length(rows);
        if (count<0) return 0;
        r=(unsigned)count;
        /* The array ends exactly where its text objects begin. Preserve
         * those first objects in our own area and keep their keys intact.
         * Every other original entry, string, and row stays in place. */
        struct entry le[COUNT(le_keys)];
        uint64_t objects=g_base+LABELS+8+n*16;
        uint64_t vt=objects+n*16;
        if (qs_read(g_base+LABELS+8,le,sizeof le) ||
            !qs_matches(vt,d.text_vt,sizeof d.text_vt) ||
            qs_read(objects,d.saved,sizeof d.saved)) return 0;
        for (size_t i=0;i<n;i++) {
            if (le[i].key!=le_keys[i] || le[i].object!=objects+i*16) return 0;
            for (int j=0;j<QS_LABELS;j++) if (le[i].key==label_keys[j]) return 0;
        }
        for (int i=0;i<QS_LABELS;i++) {
            if (d.saved[i].vt!=vt || d.saved[i].text<vt+64 || d.saved[i].text>=g_base+0xe80d000u) return 0;
            first[i]=le[i];
            moved[i]=(struct entry){le[i].key,g_base+QS_AREA+offsetof(struct display,saved)+16*i};
        }
#else
        return 0;
#endif
    } else if (!plan(VT,NULL,cls,sizeof cls) || !plan(FIELDS,NULL,ids,sizeof ids) ||
               !plan(VISITOR,NULL,host,sizeof host) || !plan(LOOKUP,NULL,lookup,lookup_size) ||
               !plan(ACCESS,NULL,access_body,sizeof access_body) || !plan(visit_at,NULL,visit,visit_size))
        return 0;
    uint64_t total=n+QS_LABELS;
    for (int i=0;i<QS_LABELS;i++)
        added[i]=(struct entry){label_keys[i],g_base+QS_AREA+offsetof(struct display,texts)+16*i};
    for (int i=0;i<QS_COUNT;i++) add[i]=g_base+QS_AREA+offsetof(struct display,rows)+i*sizeof(struct row);
    if (!plan(OPTION_AREA,NULL,&options->copy,sizeof options->copy) ||
        !plan(QS_AREA,NULL,&d,sizeof d) ||
#if HAS_LE_MENU
        (n && !plan(LABELS+8,first,moved,sizeof first)) ||
#endif
        !plan(LABELS+8+n*16,n ? d.saved : NULL,added,sizeof added) ||
        !plan(LABELS,&n,&total,8) || !plan(ROWS+8*r,NULL,add,sizeof add)) return 0;
    if (kind==ALONE &&
        (!plan(LOOKUP_SITE,lookup_site_original,lookup_site,sizeof lookup_site) ||
         !plan(VISIT_SITE,visit_site_original,visit_site,sizeof visit_site))) return 0;
#ifdef FG_PAD
    if (kind==BEHIND_FGNG) {
        uint8_t now[2][4];
        rel_put(now[0],text_rel,LOOKUP_SITE+sizeof lookup_site_original);
        rel_put(now[1],visit_rel,game_visit());
        if (!plan(text_rel,now[0],leads[0],4) || !plan(visit_rel,now[1],leads[1],4)) return 0;
    }
#endif
    uint64_t slot,object;
    struct option_copy checked;
    if (!find_option_id(options->id,&slot,&object) || slot!=options->slot ||
        object!=options->original || !copy_options(object,&checked) ||
        memcmp(&checked,&options->copy,sizeof checked))
        return 0;
    unsigned attempted=0;
    while (attempted<edit_count) {
        struct edit *e=&edits[attempted++];
        if (!qs_put(g_base+e->rva,e->next,e->n)) goto rollback;
    }
    /* Publish the one external pointer while the game is still stopped. */
    uint64_t ours=published_list();
    if (!qs_matches(slot,&object,8)) goto rollback;
    if (!qs_put(slot,&ours,8)) {
        if (!g_own_gone && !qs_put(slot,&object,8)) {
            /* Keep storage alive if the game can still reference it. */
            lg("Resolution list rollback failed");
            return 0;
        }
        goto rollback;
    }
    bound_options=*options;
    return 1;
rollback:
    while (attempted && !g_own_gone) {
        struct edit *e=&edits[--attempted];
        if (!qs_put(g_base+e->rva,previous+e->at,e->n)) lg("Display rollback failed at %x",e->rva);
    }
    return 0;
}
