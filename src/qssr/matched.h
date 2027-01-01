/* A copy of the module with the game's SDK version in it. The PS5 refuses a module
   that says it was built with a newer SDK than the game. Only those eight bytes
   differ. The user's own file is never changed, renamed or moved. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../paths.h"

#define QS_LABEL_BYTES 8u

/* Put want in place of the label, if any of its bytes are in this part of the file. */
static void qs_put_label(uint8_t *part,uint64_t from,size_t n,uint64_t at,const uint32_t want[2]) {
    for (unsigned i=0;i<QS_LABEL_BYTES;i++)
        if (at+i>=from && at+i<from+n) part[at+i-from]=((const uint8_t *)want)[i];
}
/* Is this copy the same file but for the label? label: what the copy says. */
static int qs_same_but_label(const char *own,const char *copy,uint64_t at,uint32_t label[2]) {
    static uint8_t a[4096],b[4096];
    const uint32_t none[2]={0,0};
    FILE *f=fopen(copy,"rb"), *g=f ? fopen(own,"rb") : NULL;
    int same=f && g && at && !fseek(f,(long)at,SEEK_SET) && fread(label,QS_LABEL_BYTES,1,f)==1 && !fseek(f,0,SEEK_SET);
    for (uint64_t from=0;same;) {
        size_t n=fread(a,1,sizeof a,g);
        if (fread(b,1,sizeof b,f)!=n || ferror(f) || ferror(g)) same=0;
        if (!n || !same) break;
        qs_put_label(a,from,n,at,none);
        qs_put_label(b,from,n,at,none);
        same=!memcmp(a,b,n);
        from+=n;
    }
    if (f) fclose(f);
    if (g) fclose(g);
    return same;
}
/* Written under another name first, so that a half written file is never used. */
static int qs_make_matched(const char *own,uint64_t at,const uint32_t label[2]) {
    static uint8_t part[4096];
    uint32_t check[2]={0};
    mkdir(QS_MATCH_DIR,0777);
    chmod(QS_MATCH_DIR,0777);               /* the game has to get in */
    FILE *g=at ? fopen(own,"rb") : NULL, *f=g ? fopen(QS_MATCH_PATH ".tmp","wb") : NULL;
    int ok=f!=NULL;
    for (uint64_t from=0;ok;) {
        size_t n=fread(part,1,sizeof part,g);
        if (ferror(g)) ok=0;
        if (!n || !ok) break;
        qs_put_label(part,from,n,at,label);
        ok=fwrite(part,1,n,f)==n;
        from+=n;
    }
    if (f) {
        if (fflush(f) || fsync(fileno(f))) ok=0;
        if (fclose(f)) ok=0;
    }
    if (g) fclose(g);
    ok=ok && !chmod(QS_MATCH_PATH ".tmp",0777) && qs_same_but_label(own,QS_MATCH_PATH ".tmp",at,check) &&
       !memcmp(check,label,sizeof check) && !rename(QS_MATCH_PATH ".tmp",QS_MATCH_PATH);
    if (!ok) remove(QS_MATCH_PATH ".tmp");
    return ok;
}
