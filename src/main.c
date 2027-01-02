/* Standalone VI.QSSR for base PS5. Startup and menu support adapted
 * from Leonida Enhanced Edition 3.3.0 and VI-Patch 1.9.5. */
#include <errno.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/user.h>
#include <ps5/kernel.h>
#include <ps5/klog.h>
#include <ps5/mdbg.h>
#include "game_build.h"
#include "phys_mem.h"
#include "proc_list.h"
#include "paths.h"
#include "web.h"
#include "setting_line.h"
#define OLD_LOGS 2
#define VERSION "fgng-b29"
#define LOCK_PORT 47992
#define LE_LOCK_PORT 47991
static const char g_build[]="VI.QSSR " VERSION;
int64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
#include "startup.h"
#include "identify.h"

static int claim(int port) {
    int fd=socket(AF_INET,SOCK_DGRAM,0);
    if (fd<0) return -1;
    struct sockaddr_in sa={0};
    sa.sin_family=AF_INET;
    sa.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    sa.sin_port=htons(port);
    if (!bind(fd,(struct sockaddr *)&sa,sizeof sa)) return fd;
    int occupied=errno==EADDRINUSE;
    close(fd);
    return occupied ? -2 : -1;
}
int le_running(void) {
    /* Only at game launch. No packets or commands are sent. */
    int test=claim(LE_LOCK_PORT);
    if (test>=0) close(test);
    return test>=0 ? 0 : test==-2 ? 1 : -1;
}

static int is_running(const struct kinfo_proc *ki,void *pid) {
    return ki->ki_pid==*(pid_t *)pid && ki->ki_stat!=SSTOP;
}
int game_running(pid_t pid) { return proc_each(is_running,&pid)==1; }
static int is_fgng(const struct kinfo_proc *ki,void *arg) {
    (void)arg;
    return !strncmp(ki->ki_comm,"ps5-fg-ng",9);
}
int fgng_running(void) { return proc_each(is_fgng,NULL)==1; }

static void run_title(pid_t pid) {
    uint64_t base=0;
    const struct game_core *core=identify_game(pid,&base);
    if (!core) return;
    core->run(pid,base,g_cr3);
}

int main(void) {
    if (claim(LOCK_PORT)<0) return 1;
    syscall(SYS_thr_set_name,-1,"VI.QSSR.elf");
    mkdir(QS_DATA_DIR,0777);
    log_open();
    const int line=page_at_load(QS_SETTINGS_PATH),page=line==1;
    if (line<0) lg("Cannot add SettingsPage to settings.txt");
    notify(VERSION " loaded. Waiting for GTA VI.%s",page ? " Settings page: port 8112." : "");
    web_enable(page);
    uint32_t fw=kernel_get_fw_version();
    lg("Console firmware %x.%02x",fw>>24,fw>>16&255);
    pid_t pid=find_gta();
    int first=pid>0;
    for (;;) {
        if (pid<=0) {
            web_tick(NULL);
            usleep(20000);
            pid=find_gta();
            continue;
        }
        gta_dated(pid,first);
        first=0;
        run_title(pid);
        while (find_gta()==pid) { web_tick(NULL); usleep(100000); }
        pid=-1;
    }
}
