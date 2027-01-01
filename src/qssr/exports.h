#pragma once
#include <stdint.h>

/* One list for disk inspection and runtime binding. Only the tested build
   uses the offsets in this table. Other builds provide their own. */
#define QS_PSML_EXPORTS(X) \
    X(initialize,      "qK6Ll0jePDs", 0xd0)  \
    X(shared_size,     "P8Nv6GNg6Ik", 0xe0)  \
    X(shared_create,   "xzuzGRZyEtc", 0xf0)  \
    X(shared_release,  "gSu+8EdfrVI", 0x100) \
    X(context_size,    "+f2lu7RLR8w", 0x110) \
    X(context_create,  "TYJO30eBgDU", 0x120) \
    X(context_release, "SRRwSchoJ8Q", 0x130) \
    X(dispatch,        "PZazHznDmRk", 0x140)

#define QS_INDEX(field,nid,offset) QS_IDX_##field,
enum { QS_PSML_EXPORTS(QS_INDEX) QS_EXPORT_COUNT };
#undef QS_INDEX

struct qs_offsets { uint32_t rva[QS_EXPORT_COUNT]; };
struct qs_module_info {
    struct qs_offsets offsets;
    uint8_t sha256[32];
    uint32_t sdk[2];
    uint64_t sdk_at;        /* where the label is in the file, 0 = not found */
};
#define QS_OFFSET(field,nid,offset) offset,
static const struct qs_offsets qs_reference={{QS_PSML_EXPORTS(QS_OFFSET)}};
#undef QS_OFFSET
