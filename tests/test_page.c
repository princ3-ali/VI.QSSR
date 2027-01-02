/* The settings page's server with a simulated game behind it. test_web.py starts it. The menu's
   own code (controls.h) takes the changes, as in the game. */
#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define QS_AREA 0xe826000u
#define QS_COUNT 5
#define INPUT_FIRST 14u
#include "qssr_sizes.h"
#define OUTPUT_FIRST (INPUT_FIRST+QS_INPUT_COUNT)
#define OUTPUT_END (OUTPUT_FIRST+QS_OUTPUT_COUNT)
#include "qssr/qssr.h"
#include "settings.h"
static uint64_t g_base=0x400000;
static int g_own_gone,refuse;
static uint32_t area[QS_COUNT];
static struct qs_report qs_last_report={.enabled=1,.height=1440};
static const uint16_t qs_lines[]={QS_INPUT_LINES},output_lines[]={QS_OUTPUT_LINES};
int64_t now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000ll+t.tv_nsec/1000000; }
void lg(const char *s,...) { va_list a; va_start(a,s); vprintf(s,a); va_end(a); puts(""); fflush(stdout); }
static void notify(const char *s,...) { (void)s; }
/* Only the five values. Anything else would be a mistake. */
static int qs_put(uint64_t at,const void *v,size_t n) { assert(n==4 && at>=g_base+QS_AREA && at<g_base+QS_AREA+20 && !(at&3)); memcpy(&area[(at-g_base-QS_AREA)/4],v,4); return 1; }
static int qs_read(uint64_t at,void *v,size_t n) { assert(at==g_base+QS_AREA && n==sizeof area); memcpy(v,area,n); return 0; }
static unsigned output_choice(int lines) { return OUTPUT_FIRST+(unsigned)output_index(lines); }
static int qs_request(int v,int64_t now) { (void)now; printf("qssr %d\n",v); return refuse; }
static int qs_stage_input(int i,int64_t now) { (void)now; printf("input %d\n",qs_lines[i]); return refuse; }
static int qs_set_sharpness(int v) { printf("sharpness %d\n",v); return 0; }
static int qs_set_textures(int v) { printf("textures %d\n",v); return 0; }
static int qs_mode(void) { return -1; }
#include "controls.h"
#include "page.h"
/* game: off, loading, menu, nomenu, busy (the game refuses), toggle (off and on again), never (nobody turned it on) */
int main(int n,char **v) {
    setvbuf(stdout,NULL,_IOLBF,0);
    const char *game=n>1 ? v[1] : "menu";
    settings=(struct preferences){1,960,1440,70,1,1};
    menu_begin(); memcpy(area,row_value,sizeof area);
    page_menu=!strcmp(game,"loading") ? 0 : !strcmp(game,"nomenu") ? -1 : 1;
    refuse=!strcmp(game,"busy");
    const int64_t start=now_ms();
    for (;;) {
        if (!strcmp(game,"toggle")) web_enable(now_ms()-start<1500 || now_ms()-start>4000);
        else if (strcmp(game,"never")) web_enable(1);
        if (page_menu==1) controls_tick(now_ms());
        web_tick(strcmp(game,"off") ? &page_app : NULL);
        usleep(web_busy() ? 1000 : 10000);
    }
}
