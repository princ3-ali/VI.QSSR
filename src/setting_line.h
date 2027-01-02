/* One line of settings.txt: a name, =, a value. */
#pragma once
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif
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
/* SettingsPage has no row in the menu, so settings.txt is its only switch. 1 or 0, -1 if there is
   no such line. */
static inline int page_line(FILE *f) {
    char line[256],*k,*v;
    int on=-1;
    while (f && fgets(line,sizeof line,f)) {
        if (!split_setting(line,&k,&v) || strcmp(k,"SettingsPage")) continue;
        const int n=number(v);
        if (n==0 || n==1) on=n;
        else if (on<0) on=0;
    }
    return on;
}
/* When the payload is loaded. A file from an older build gets the line at its end, so that it can
   be found. Everything else in the file stays. No file: the first game makes one. 1 or 0, -1 if
   the line could not be added. */
static inline int page_at_load(const char *path) {
    FILE *f=fopen(path,"r");
    if (!f) return 0;
    const int on=page_line(f);
    const int broken=ferror(f);
    int last='\n';
    if (!fseek(f,-1,SEEK_END)) last=fgetc(f);
    fclose(f);
    if (on>=0) return on;
    if (broken || !(f=fopen(path,"a"))) return -1;
    const int ok=fputs(last=='\n' ? "SettingsPage=Off\n" : "\nSettingsPage=Off\n",f)>=0;
    return fclose(f) || !ok ? -1 : 0;
}
