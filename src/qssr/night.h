/* What the night fix shares: its page, and the byte of PSML's context it needs. Adapted from
   pull request #35 of Clippy95/VI.QSSR by Gaarasu, see qssr_night_device.c. */
#pragma once
#include <stddef.h>
#include <stdint.h>
/* The GPU copies both values of frame n into slot n. The start of a slot doubles as the exposure
   texture, which must be aligned to 256 bytes. pixel describes it. The words in slot 0 are ours. */
#define QS_NIGHT_PAGE 0x4000u
#define QS_NIGHT_SLOTS 64u
struct qs_night_words { uint32_t pre,lit,used,starts; };
struct qs_night_slot { uint32_t scene[16],screen[16]; struct qs_night_words words; uint32_t pad[20],pixel[8]; };
_Static_assert(sizeof(struct qs_night_slot)==256 && QS_NIGHT_SLOTS*sizeof(struct qs_night_slot)==QS_NIGHT_PAGE,"one page of exposure textures");
/* Where dispatch reads the byte that makes PSML follow an exposure slowly:
   movzx edx, byte [context+0x9d44]; test dl, dl; then a store. */
#define QS_FOLLOW_SITE 0x42ebu
#define QS_FOLLOW_BYTE 0x9d44u
static const uint8_t qs_follow_code[]={0x0f,0xb6,0x90,0x44,0x9d,0,0,0x84,0xd2,0x88,0x95};
