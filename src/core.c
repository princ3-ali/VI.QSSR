/* Version-specific VI.QSSR core. Compiled once per supported game build
 * with -Isrc/game/<version> -Isrc/obj/<version>. */
#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <ps5/kernel.h>
#include "game_build.h"
#include "build.h"
#include "menu_build.h"
#include "phys_mem.h"
#include "proc_rw.h"
#include "qssr/qssr.h"
#include "paths.h"
#include "fakelib.h"

extern char g_gta_title[16];
extern void lg(const char *fmt, ...);
extern void lg_step(const char *what);
extern void notify(const char *fmt, ...);
extern int64_t now_ms(void);
extern int64_t gta_age_ms(void);
extern int le_running(void);
extern int fgng_running(void);
extern int game_running(pid_t pid);

static uint64_t g_base;
static pid_t g_pid;
static int g_late, qs_available;

static int qs_read(uint64_t addr, void *data, size_t n);
static int qs_matches(uint64_t addr, const void *data, size_t n);
static int qs_put(uint64_t addr, const void *data, size_t n);
#include "platform.h"
#include "settings.h"

static int qs_read(uint64_t va,void *buf,size_t n) { return phys_rw(va,buf,n,0); }
static int qs_matches(uint64_t addr, const void *bytes, size_t n) {
    static uint8_t check[16384];
    return n<=sizeof check && !qs_read(addr,check,n) && !memcmp(check,bytes,n);
}
static int qs_put(uint64_t addr,const void *bytes,size_t n) {
    return !own_gone(g_pid) && !phys_rw(addr,(void *)bytes,n,1) && qs_matches(addr,bytes,n);
}
#include "qssr/verify.h"
#include "qssr/files.h"
#include "qssr/matched.h"
#include "qssr/access.h"
#include "qssr/host.h"
#include "menu.h"
#include "controls.h"
#include "page.h"
#include "menu_start.h"

static int compatible(int peer) {
    if (peer<0) return 0;
    if (!peer) return 1;
    FILE *f=fopen(LE_CONFIG,"r");
    if (!f) return errno==ENOENT;
    int conflict=le_conflict(f);
    fclose(f);
    return !conflict;
}

/* Which libraries a backport brings matters for QSSR. First as the game sees them, then where
   some tools keep them. */
static void log_fakelib(void) {
    char path[2][96],names[400];
    snprintf(path[0],sizeof path[0],"/mnt/sandbox/%s_000/app0/fakelib",g_gta_title);
    snprintf(path[1],sizeof path[1],FAKELIB_BACKPORTS "/%s/fakelib",g_gta_title);
    for (int i=0;i<2;i++) {
        const int count=fakelib_list(path[i],names,sizeof names);
        if (count<0) continue;
        lg("Backport folder fakelib%s%s: %d files:%s",i ? " in " : "",i ? path[i] : "",count,names);
        return;
    }
    lg("Backport folder fakelib: not found in the game or in " FAKELIB_BACKPORTS "/%s",g_gta_title);
}

static void run_core(pid_t pid, uint64_t base, uint64_t cr3) {
    (void)eboot_base;
    qs_begin_launch(g_gta_title);
    if (!qs_available) return;
    int peer=le_running();
    if (!compatible(peer)) {
        notify("QSSR skipped. Check Leonida resolution and Pro settings.");
        return;
    }
    FILE *f=fopen(QS_SETTINGS_PATH,"r");
    int new_file=!f && errno==ENOENT;
    settings=read_settings(f);
    if (f) fclose(f);
    web_enable(settings.page);
    if (new_file && !save_settings()) lg("Cannot create settings.txt");
    log_settings();
    g_cr3=proc_cr3(pid);
    if (!g_cr3 || g_cr3!=cr3) return;
    g_pid=pid;
    g_base=base;
    g_late=gta_age_ms()>=10000;
    g_own=g_own_gone=g_own_mapped=g_own_claimed=g_ol_taken=0;
    ol_home();
    int64_t until=now_ms()+3000;
    while (!g_late && now_ms()<until && !own_gone(pid) && !qs_early()) {
        uint8_t selected=0;
        if (!qs_read(g_base+QS_SELECTED,&selected,1) && selected) break;
        usleep(5000);
    }
    if (own_gone(pid)) return;
    qs_with_leonida=peer!=0;
    qs_start();
    if (!qs_available) return;
    if (!qs_installed) { qs_say_skipped(); return; }

    int menu=0,tries=0,logged=0;
    uint16_t last=0;
    int64_t next=0,deadline=now_ms()+120000;
    while (!own_gone(pid)) {
        int64_t now=now_ms();
        qs_tick(now);
        if (g_own_gone) break;
        if (!logged && !qs_waiting) {
            logged=1;
            log_fakelib();
            qs_settled(now);
        }
        if (logged) qs_note(now);
        if (!menu && !qs_waiting && now>=next) {
            next=now+1000;
            uint16_t n=0;
            uint8_t paused=0;
            if (!qs_read(g_base+CF_MODS_N,&n,2) && n && n==last &&
                !qs_read(g_base+UI_TIME_FLAGS+1,&paused,1) && !paused) {
                menu=open_display(peer,&tries);
            }
            last=n;
            if (!menu && now>=deadline) menu=-1;
            if (menu<0 && !g_own_gone) qs_no_menu(now);
        }
        if (menu==1 && !g_own_gone) {
            if (now>=next) {
                refresh_options();
                next=now+2000;
            }
            if (!g_own_gone) controls_tick(now);
        }
        page_menu=menu;
        if (!qs_waiting) web_tick(&page_app);       /* never while the game starts up */
        usleep(qs_waiting ? 2000 : web_busy() ? 5000 : 50000);
    }
    if (menu==1) flush_settings();
    qs_say_report("The game closed or crashed after",now_ms());
}

static int ready(void) { return GAME_READY; }
const struct game_core GAME_CORE={GAME_VERSION,game_signatures,COUNT(game_signatures),ready,run_core};
