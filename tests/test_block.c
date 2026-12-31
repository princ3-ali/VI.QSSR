/* The block a waiting game mapped: taken, marked, and then used by the menu as it is. */
#define _DEFAULT_SOURCE
#include <assert.h>
#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/types.h>
#include "data_qssr.h"
#include "game_build.h"
#include "build.h"
#include "menu_build.h"
static uint64_t g_base=0x400000,g_cr3=1,cr3=1;
static pid_t g_pid=5;
static unsigned char block[0x40000];
static unsigned char there[16];         /* pages that are present */
static int mapped,protect_fails,protects;
static void lg(const char *f,...) { (void)f; }
static void lg_step(const char *f) { (void)f; }
static int64_t now_ms(void) { static int64_t t; return t+=1000; }
static uint64_t proc_cr3(pid_t p) { (void)p; return cr3; }
static int kill_(pid_t p,int s) { (void)p; (void)s; assert(!"no loader and no stop here"); return 0; }
#define kill kill_
static int phys_rw(uint64_t va,void *buf,size_t n,int wr) {
    uint64_t o=va-g_base-0xE800000u;
    assert(o<sizeof block && o+n<=sizeof block);
    if (!there[o>>14]) return -1;
    if (wr) memcpy(block+o,buf,n); else memcpy(buf,block+o,n);
    return 0;
}
static int proc_rw(pid_t p,uint64_t va,void *buf,size_t n,int wr) {
    uint64_t o=va-g_base-0xE800000u;
    (void)p;
    assert(wr && o+n<=sizeof block);
    if (!mapped) return -1;
    for (size_t i=0;i<n;i+=0x1000) there[(o+i)>>14]=1;
    memcpy(block+o,buf,n);
    return 0;
}
static int kernel_mprotect(pid_t p,intptr_t a,size_t n,int prot) {
    (void)p;
    assert((uint64_t)a==g_base+0xE800000u && n==0x40000 && prot==7);
    ++protects;
    return protect_fails-->0 ? -1 : 0;
}
static int kernel_dynlib_handle(pid_t p,const char *s,uint32_t *h) { (void)p; (void)s; *h=1; return 0; }
static intptr_t kernel_dynlib_dlsym(pid_t p,uint32_t h,const char *s) { (void)p; (void)h; assert(!strcmp(s,"mmap")); return 0x800012f30; }
static int qs_read(uint64_t a,void *b,size_t n) { return phys_rw(a,b,n,0); }
static int qs_matches(uint64_t a,const void *b,size_t n) { unsigned char c[64]; return n<=64 && !qs_read(a,c,n) && !memcmp(b,c,n); }
static int qs_put(uint64_t a,const void *b,size_t n) { return !phys_rw(a,(void *)b,n,1) && qs_matches(a,b,n); }
#include "platform.h"
static void reset(void) { memset(block,0x5a,sizeof block); memset(there,0,sizeof there); mapped=protects=protect_fails=0; g_own=g_own_mapped=g_own_gone=0; cr3=1; }
int main(void) {
    reset();
    assert(own_absent() && own_mmap(g_pid)==0x800012f30);
    there[15]=1; assert(!own_absent()); there[15]=0;
    mapped=1; assert(own_take() && protects==1);
    for (unsigned i=0;i<16;i++) assert(there[i]);
    for (unsigned i=0;i<sizeof block;i++) if (i<OWN_OURS-OWN_RVA || i>=OWN_OURS-OWN_RVA+8) assert(!block[i]);
    assert(!own_absent());
    memset(block+0x30000,0xc3,4096);
    assert(own_proven());
    assert(own_ensure(g_pid,g_base)==1 && g_own==1 && protects==1);     /* no loader, no second mprotect */
    for (unsigned i=0;i<4096;i++) assert(block[0x30000+i]==0xc3);
    reset(); mapped=1; protect_fails=3; assert(own_take() && protects==4);
    reset(); mapped=1; protect_fails=9; assert(!own_take() && protects==5 && own_absent());
    reset(); assert(!own_take());                                       /* not there after all */
    reset(); mapped=1; cr3=2; assert(!own_take() && own_absent());      /* the game closed */
    puts("Block: taken, marked and reused by the menu without a loader");
}
