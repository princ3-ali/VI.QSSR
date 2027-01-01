/* A backport brings its own system libraries in a folder called fakelib. Where it is
   depends on how the backport is installed. */
#pragma once
#include <dirent.h>
#include <stdio.h>

#ifndef FAKELIB_BACKPORTS
#define FAKELIB_BACKPORTS "/data/homebrew/backports"
#endif
/* The names in a folder, each after a space. -1 = no such folder. */
static int fakelib_list(const char *path,char *names,size_t size) {
    size_t used=0;
    int count=0;
    names[0]=0;
    DIR *d=opendir(path);
    if (!d) return -1;
    for (struct dirent *e;(e=readdir(d));) {
        if (e->d_name[0]=='.') continue;
        ++count;
        int n=snprintf(names+used,size-used," %s",e->d_name);
        if (n>0 && (size_t)n<size-used) used+=(size_t)n; else names[used]=0;
    }
    closedir(d);
    return count;
}
