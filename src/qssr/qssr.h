/* Optional base PS5 renderer for PPSA01547 01.003.001. The module and
   all GPU resources belong to the game. No shader or model data here. */
#ifndef VI_QSSR_H
#define VI_QSSR_H
#include <stddef.h>
#include <stdint.h>

#include "data_qssr.h"
#include "../paths.h"
enum qs_module_result { QS_FILE_OK, QS_FILE_MISSING, QS_FILE_UNREADABLE, QS_FILE_INVALID, QS_FILE_UNTESTED };

union qs_view {
    uintptr_t q[85];
    uint32_t w[170];
    uint8_t b[680];
};
typedef void *(*qs_pass)(uintptr_t *,union qs_view *,uintptr_t *);
struct qs_requirement { uint64_t bytes, alignment, count; };
struct qs_region { uint64_t address, bytes; };
struct qs_shared {
    uint64_t reserved;
    struct qs_region *regions;
    uint64_t count;
    uint16_t width, height;
    uint32_t pad;
};
struct qs_params {
    uint64_t reserved;
    void *shared;
    struct qs_region *regions;
    uint64_t count;
    const char *label;
    uint16_t width, height;
    uint32_t flags;
};
_Static_assert(sizeof(struct qs_shared)==32 && offsetof(struct qs_shared,width)==24, "PSML shared layout");
_Static_assert(sizeof(struct qs_params)==48 && offsetof(struct qs_params,width)==40, "PSML context layout");

struct qs_api {
    int (*initialize)(void);
    int (*shared_size)(struct qs_requirement *,const struct qs_shared *);
    int (*shared_create)(void **,const struct qs_shared *);
    int (*shared_release)(void *);
    int (*context_size)(struct qs_requirement *,const struct qs_params *);
    int (*context_create)(void **,const struct qs_params *);
    int (*context_release)(void *);
    int (*dispatch)(void *context,void *commands,const void *parameters);
};
enum qs_phase {
    QS_IDLE, QS_PROBING, QS_DIMENSIONS, QS_INIT, QS_SHARED_SIZE, QS_SHARED_LAYOUT,
    QS_SHARED_CREATE, QS_CONTEXT_SIZE, QS_CONTEXT_LAYOUT, QS_ALLOCATE,
    QS_CONTEXT_CREATE, QS_READY, QS_BOUND, QS_DISPATCH, QS_DRAWING,
    QS_RELEASE, QS_RELEASED, QS_LOADING, QS_LINKING, QS_UNAVAILABLE, QS_WAIT_POOL, QS_SELECTED_EARLY, QS_STANDBY, QS_SKIPPED, QS_AUX
};
struct qs_frame {
    const uint32_t *texture[6];
    uint32_t constants[15];
    uint32_t sharpness;
};
_Static_assert(offsetof(struct qs_frame,sharpness)==108 && offsetof(struct qs_frame,constants)==48,"PSML frame constants");
struct qs_report {
    uint8_t enabled, phase;
    uint16_t width, height;
    uint8_t active, requested;
    int32_t error;
    uint32_t frames;
    uint64_t bytes;
    int32_t module;
    uint32_t linked;
    uint32_t canvas_w, canvas_h;
    union {
        uint64_t input_pair;
        struct { uint32_t input, input_scale; };
    };
    uint32_t view_w, view_h;
    uint32_t skipped;
    uint32_t rebuilds, command_bytes, textures[4][8], constants[15];
    volatile uint32_t stage;
    uint32_t bypasses, aux_frames, retained, reason, words, launches;
    uint32_t snapshots, snapshot_status;
    uint32_t sharpness; /* 0 disables the optional pass, otherwise 0..1 float bits */
    uint32_t command_offset; /* PSML only, relative to this command buffer */
    uint8_t dirty; /* TAA history needs a reset on the next native frame */
    uint8_t sharp;    /* sharper texture levels while QSSR is on */
};
struct qs_state {
    struct qs_report report;
    struct qs_api api;
    /* An input is latched as a single value at a display rebuild. */
    union {
        uint64_t input_request;
        struct { uint32_t input_lines, input_scale; };
    };
    int (*start_module)(const char *,size_t,const void *,uint32_t,const void *,int *);
    int (*sleep_us)(unsigned);
    uint32_t start_disabled, output_lines;
    struct qs_region region;
    void *shared, *context;
    char module[48], label[8];
    uint32_t output_scale;
    /* The night fix, qssr_night_device.c. Both stay 0 when PSML measures the scene itself.
       night_page is the game's sceKernelMapDirectMemory until the page is there. */
    int (*night)(const uintptr_t *in,struct qs_frame *f);
    uint64_t night_page;
};
/* The words of qssr_wait_device.c, after the state. The block is the one the menu uses. */
struct qs_far {
    uint64_t (*map)(void *,uint64_t,int,int,int,uint64_t);
    volatile uint64_t mapped;       /* what the game's mmap gave, never 0 */
    void (*volatile go)(void);
    volatile uint32_t left, pad;    /* 1 = the game waited long enough */
};
#define QS_FAR         (QS_END+0x30)
#define QS_BLOCK       0xE800000u
#define QS_BLOCK_BYTES 0x40000u
#define QS_BLOCK_CODE  0xE830000u   /* after the menu's data, before the block's own marks */
#define QS_MAP_FLAGS   0x5012       /* as the menu's loader: private, fixed, anonymous */
#define QS_WAIT_MS     5000
_Static_assert(sizeof(struct qs_far)==32,"words of the waiting code");
_Static_assert(offsetof(struct qs_state,input_request)%8==0, "aligned input request");
_Static_assert(offsetof(struct qs_state,report.active)==6, "local renderer selection byte");
_Static_assert(offsetof(struct qs_state,report.enabled)==0, "local feature byte");
_Static_assert(sizeof(struct qs_state)<=QS_END-QS_STATE, "QSSR reservation");
_Static_assert(sizeof(QS_MODULE_PATH)<=sizeof(((struct qs_state *)0)->module) &&
               sizeof(QS_ALT_MODULE_PATH)<=sizeof(((struct qs_state *)0)->module), "QSSR module paths");
#endif
