/* The end of the game's code, shared with FGNG and other mods. */
#pragma once
#ifdef FG_PAD
/* A free place for size bytes, clear of the known patch places where there is a choice. */
static int pad_gap(const uint8_t *used,unsigned size,uint32_t *at) {
    enum { PAD=FG_PAD_END-FG_PAD };
    static const struct { uint32_t at,size; } caves[]={FG_CAVES};
    for (int clear=1;clear>=0;clear--) {
        const unsigned margin=clear ? 16 : 0;
        for (unsigned a=margin;a+size+margin<=PAD;a+=16) {
            unsigned ok=1;
            for (unsigned i=a-margin;ok && i<a+size+margin;i++) ok=!used[i];
            if (clear) for (unsigned c=0;ok && c<sizeof caves/sizeof *caves;c++)
                ok=caves[c].at>=FG_PAD+a+size || caves[c].at+caves[c].size<=FG_PAD+a;
            if (!ok) continue;
            *at=FG_PAD+a;
            return 1;
        }
    }
    return 0;
}
#endif
