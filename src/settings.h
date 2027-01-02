#pragma once
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include "qssr_sizes.h"
#include "paths.h"
#include "setting_line.h"
#define LE_CONFIG "/data/leonida-ee/settings.txt"

struct preferences { int enabled, input, output, sharpness, textures, page; };
static struct preferences settings;

static int input_index(int lines) {
    static const int choices[]={QS_INPUT_LINES};
    for (int i=0;i<QS_INPUT_COUNT;i++) if (choices[i]==lines) return i;
    return -1;
}

static int output_index(int lines) {
    static const int choices[]={QS_OUTPUT_LINES};
    for (int i=0;i<QS_OUTPUT_COUNT;i++) if (choices[i]==lines) return i;
    return -1;
}

static struct preferences read_settings(FILE *f) {
    struct preferences p={0,QS_DEFAULT_INPUT,1440,0,1,0};
    char line[256], *k,*v;
    while (f && fgets(line,sizeof line,f)) {
        if (!split_setting(line,&k,&v)) continue;
        int n=number(v);
        if (n<0) continue;
        if (!strcmp(k,"QSSR") && n<=1) p.enabled=n;
        if (!strcmp(k,"Input") && input_index(n)>=0) p.input=n;
        if (!strcmp(k,"Output") && output_index(n)>=0) p.output=n;
        if (!strcmp(k,"Sharpness") && n<=100) p.sharpness=n;
        if (!strcmp(k,"SharpTextures") && n<=1) p.textures=n;
        if (!strcmp(k,"SettingsPage") && n<=1) p.page=n;
    }
    return p;
}

static int save_settings(void) {
    /* Edited while the game runs: what the file says now stays. */
    FILE *now=fopen(QS_SETTINGS_PATH,"r");
    const int page=page_line(now);
    if (now) fclose(now);
    if (page>=0) settings.page=page;
    FILE *f=fopen(QS_SETTINGS_PATH ".tmp","w");
    if (!f) return 0;
    int ok=fprintf(f,"QSSR=%s\nInput=%dp\nOutput=%dp\nSharpness=%d\nSharpTextures=%s\nSettingsPage=%s\n",
        settings.enabled ? "On":"Off",settings.input,settings.output,settings.sharpness,
        settings.textures ? "On":"Off",settings.page ? "On":"Off")>0;
    if (fclose(f) || !ok) return 0;
    return !rename(QS_SETTINGS_PATH ".tmp",QS_SETTINGS_PATH);
}

/* Only consulted when Leonida is running. Never copy or edit its settings. */
static int le_conflict(FILE *f) {
    const char *const incompatible[]={"1080p","720p","PS5 preset on PS5 Pro with TAA",
        "PS5 preset on PS5 Pro with PSSR","PSSR auto exposure"};
    char line[256], *k,*v;
    while (f && fgets(line,sizeof line,f)) {
        if (!split_setting(line,&k,&v)) continue;
        for (unsigned i=0;i<sizeof incompatible/sizeof *incompatible;i++)
            if (!strcasecmp(k,incompatible[i]) && number(v)!=0) return 1;
    }
    return f && ferror(f);
}
