#pragma once
/* Base console graphics selection, PPSA38500 01.002.001. Read-only apart from the normal rebuild request. */
#define QS_MODEL_KNOWN 0xe0e7658u
#define QS_IS_PRO      0xe0e7650u
#define QS_SELECTED    0xb3d2128u
#define QS_CAPS        0xb3d212cu
#define QS_EXPOSURE    0xbf03a88u /* optional Pro exposure handle, diagnostic only */
#define QS_PROVIDER    0xb3d2138u

#define QS_RENDER_READY 0xb3d14d0u
#define QS_REFRESH      0xe3bdd40u /* followed by busy and forced flags */
#define QS_CURRENT      0xb3d2158u
#define QS_UPSCALER     0xb3d2b70u
#define QS_TAA          0xb3d2db0u
#define QS_AGC_COMMANDS 0x12610u  /* graphics thread context member */
/* Clear of FGNG, which owns 0xE7C7000..0xE7C8000, 0xE7C5500..0xE7C6000 and
   0xE7C6000..0xE7C6040. Up to 1.0.1-lsfg4-test8 it wanted all of
   0xE7C6000..0xE7C7000 empty, and does not start beside us. */
#define QS_PM4    0x8F6A600u
#define QS_PM4_END 0x8F6AB60u /* caves:ignore: exclusive upper bound */
#define QS_CODE  0x8F6ABC0u
#define QS_LIMIT 0x8F6B780u
#define QS_STATE 0xE7C6D00u
#define QS_END   0xE7C6F00u  /* caves:ignore: exclusive upper bound */
/* The night fix is made for this place, and put anywhere. */
#define QS_NIGHT     0x8F6B9A0u
#define QS_NIGHT_END 0x8F6BEF0u /* caves:ignore: exclusive upper bound */
#define FG_LAUNCH 0xE7C7800u /* FGNG's launch block */
#define FG_SLOT   0xA3EAA28u /* the import FGNG hooks last */
#define FG_PAD    0x8F69300u /* code padding shared with FGNG */
#define FG_PAD_END 0x8F6C000u
/* {address, size} of VI-Patch's places in the padding. Used only as a last resort. */
#define FG_CAVES {0x8F69400u,0x14B},{0x8F6954Cu,0x31},{0x8F6A220u,0x4C},{0x8F6A270u,0x12E}, \
    {0x8F6A400u,0x1FA},{0x8F6AB60u,0x3B},{0x8F6ABA0u,0x19},{0x8F6B880u,0x4F},{0x8F6B8D0u,0x81}, \
    {0x8F6B954u,0x3E},{0x8F6BF00u,0x64},{0x8F6BFA8u,0x50}
