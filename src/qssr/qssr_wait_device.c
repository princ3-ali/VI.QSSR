/* All that goes in the game's code when QSSR has no room there. Runs once, in place of
   the call after the pool setup: maps a block, then waits until VI.QSSR has put its
   code in it and says where to go on. */
#include "qssr.h"
#define QS_GAME extern __attribute__((visibility("hidden")))
QS_GAME struct qs_state qs;
QS_GAME struct qs_far qs_far;
QS_GAME uint8_t qs_block[];
QS_GAME void qs_continue_startup(void);

__attribute__((section(".entry"))) void qs_wait(void) {
    uint64_t at;
    int access=7;               /* read, write, execute. If refused, without execute */
    do at=qs_far.map(qs_block,QS_BLOCK_BYTES,access,QS_MAP_FLAGS,-1,0);
    while ((int64_t)at<0 && (access-=4)>0);
    qs_far.mapped=at;
    void (*go)(void);
    for (int i=QS_WAIT_MS;!(go=qs_far.go);) {
        if (!--i) {
            qs_far.left=1;
            go=qs_continue_startup;
            break;
        }
        qs.sleep_us(1000);
    }
    go();
}
