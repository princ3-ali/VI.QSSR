/* The game loads the module itself, so it has to be able to read and execute the file
   and to enter its folder. Some apps copy it without that, and the PS5 then refuses it
   with 8002000d. Only the permissions change here, never what is inside the file. */
#pragma once
#include <sys/stat.h>

#define QS_NEEDED 0555
enum qs_access { QS_ACCESS_FINE, QS_ACCESS_FIXED, QS_ACCESS_FAILED, QS_ACCESS_UNKNOWN };

/* before: the permissions as they were found. Asked for again afterwards, because a
   file system can accept a change without keeping it. */
static enum qs_access qs_open_up(const char *path,unsigned *before) {
    struct stat st;
    *before=0;
    if (stat(path,&st)) return QS_ACCESS_UNKNOWN;
    *before=(unsigned)st.st_mode&0777;
    if ((*before&QS_NEEDED)==QS_NEEDED) return QS_ACCESS_FINE;
    if (chmod(path,0777) || stat(path,&st) || (st.st_mode&QS_NEEDED)!=QS_NEEDED) return QS_ACCESS_FAILED;
    return QS_ACCESS_FIXED;
}
