/* The settings page's side of the game: the menu's rows and nothing else. A change is
   written where the menu keeps its values, so controls_tick treats both the same way. */
#pragma once
#include "web.h"
static int page_menu;       /* as in run_core: 1 = the rows are there, -1 = they could not be added */
static const char *page_command(const char *name,const char *value) {
    static const char *const names[]={"qssr","input","output","sharpness","textures"};
    enum { PAGE_ROWS=sizeof names/sizeof *names };
    char *end;
    const long n=strtol(value,&end,10);
    int row=0;
    while (row<PAGE_ROWS && strcmp(name,names[row])) row++;
    if (row==PAGE_ROWS || end==value || *end || n<0) return "That is not possible.";
    if (page_menu<0) return "The settings could not be added to the game this time.";
    if (!page_menu || g_own_gone) return "Wait until the game has loaded.";
    uint32_t v=(uint32_t)n;
    if (row==1) v=input_index((int)n)<0 ? UINT32_MAX : INPUT_FIRST+(uint32_t)input_index((int)n);
    if (row==2) v=output_index((int)n)<0 ? UINT32_MAX : OUTPUT_FIRST+(uint32_t)output_index((int)n);
    if (v==UINT32_MAX || ((row==0 || row==4) && n>1) || (row==3 && n>100)) return "That is not possible.";
    return qs_put(g_base+QS_AREA+4*(unsigned)row,&v,4) ? NULL : "The game did not take the change.";
}
static size_t page_state(char *out,size_t size) {
    const struct qs_report *r=&qs_last_report;
    size_t n=(size_t)snprintf(out,size,"{\"game\":1,\"menu\":%d,\"qssr\":%u,\"input\":%d,\"output\":%d,\"sharpness\":%d,\"textures\":%d,\"running\":%u,\"inputs\":[",
        page_menu,row_value[0],settings.input,settings.output,settings.sharpness,settings.textures,r->enabled ? r->height : 0);
    for (int i=0;i<QS_INPUT_COUNT;i++) n+=(size_t)snprintf(out+n,size-n,"%s%d",i ? "," : "",qs_lines[i]);
    n+=(size_t)snprintf(out+n,size-n,"],\"outputs\":[");
    for (int i=0;i<QS_OUTPUT_COUNT;i++) n+=(size_t)snprintf(out+n,size-n,"%s%d",i ? "," : "",output_lines[i]);
    return n+(size_t)snprintf(out+n,size-n,"]}");
}
static const struct web_app page_app={page_state,page_command};
