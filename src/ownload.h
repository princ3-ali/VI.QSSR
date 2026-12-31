/* The loader that maps the menu's block on the pad thread. Beside FGNG its usual
   places are taken, so it moves into free padding. */
#pragma once
static uint32_t ol_cave=OL_CAVE, ol_s=OL_S;
#define OL_BYTES ((sizeof OL_HEX-1)/2)
static void ol_home(void) { ol_cave=OL_CAVE; ol_s=OL_S; }
#ifdef FG_PAD
/* {offset of a rel32, 1 = to OL_S, 0 = to a fixed address} */
static const struct { uint8_t at,s; } ol_rel[]={{0x10,1},{0x30,0},{0x3B,1},{0x4D,1},{0x54,1},{0x5A,1},{0x7B,0}};
#define FG_OL_S (QS_END+0x10)
#endif
static int ol_code(uint8_t *out) {
    for (size_t i=0;i<OL_BYTES;i++) {
        unsigned v=0;
        for (int k=0;k<2;k++) {
            char c=OL_HEX[2*i+k];
            v=v*16+(unsigned)(c<='9' ? c-'0' : c-'a'+10);
        }
        out[i]=(uint8_t)v;
    }
#ifdef FG_PAD
    for (size_t i=0;i<sizeof ol_rel/sizeof *ol_rel;i++) {
        uint32_t v;
        memcpy(&v,out+ol_rel[i].at,4);
        v+=(ol_rel[i].s ? ol_s-OL_S : 0)-(ol_cave-OL_CAVE);
        memcpy(out+ol_rel[i].at,&v,4);
    }
#endif
    return (int)OL_BYTES;
}
static int ol_move(void) {
#ifdef FG_PAD
    enum { PAD=FG_PAD_END-FG_PAD };
    static const struct { uint32_t at,size; } caves[]={FG_CAVES};
    static const uint8_t blank[24]={0};
    static uint8_t pad[PAD];
    if (ol_cave!=OL_CAVE) return 1;
    if (!qs_matches(g_base+FG_OL_S,blank,sizeof blank) || qs_read(g_base+FG_PAD,pad,PAD)) return 0;
    for (int clear=1;clear>=0;clear--) {
        const unsigned margin=clear ? 16 : 0;
        for (unsigned a=margin;a+OL_BYTES+margin<=PAD;a+=16) {
            unsigned ok=1;
            for (unsigned i=a-margin;ok && i<a+OL_BYTES+margin;i++) ok=!pad[i];
            if (clear) for (unsigned c=0;ok && c<sizeof caves/sizeof *caves;c++)
                ok=caves[c].at>=FG_PAD+a+OL_BYTES || caves[c].at+caves[c].size<=FG_PAD+a;
            if (!ok) continue;
            ol_cave=FG_PAD+a;
            ol_s=FG_OL_S;
            return 1;
        }
    }
    lg("Own block: no %u free bytes in the padding for the loader",(unsigned)OL_BYTES);
#endif
    return 0;
}
