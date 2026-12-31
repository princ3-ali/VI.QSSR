#pragma once
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#ifdef _WIN32
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif
#include <errno.h>
#include <stdlib.h>
#include "qssr_sizes.h"
#include "paths.h"
#define LE_CONFIG "/data/leonida-ee/settings.txt"

struct preferences { int enabled, input, output, sharpness, textures; };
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

static int split_setting(char *s, char **key, char **value) {
    s+=strspn(s," \t");
    if (!*s || *s=='#') return 0;
    char *eq=strchr(s,'=');
    if (!eq) return 0;
    *key=s;
    *value=eq+1+strspn(eq+1," \t");
    while (eq>s && (eq[-1]==' ' || eq[-1]=='\t')) --eq;
    *eq=0;
    (*value)[strcspn(*value," \r\n\t#")]=0;
    return s!=eq && **value;
}
static int number(const char *s) {
    if (!strcasecmp(s,"on")) return 1;
    if (!strcasecmp(s,"off")) return 0;
    if (*s<'0' || *s>'9') return -1;
    int n=0;
    while (*s>='0' && *s<='9') {
        n=n*10+(*s++-'0');
        if (n>9999) return -1;
    }
    return !*s || !strcmp(s,"p") ? n : -1;
}
static struct preferences read_settings(FILE *f) {
    struct preferences p={0,QS_DEFAULT_INPUT,1440,0,1};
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
    }
    return p;
}

static int save_settings(void) {
    FILE *f=fopen(QS_SETTINGS_PATH ".tmp","w");
    if (!f) return 0;
    int ok=fprintf(f,"QSSR=%s\nInput=%dp\nOutput=%dp\nSharpness=%d\nSharpTextures=%s\n",
        settings.enabled ? "On":"Off",settings.input,settings.output,settings.sharpness,
        settings.textures ? "On":"Off")>0;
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
