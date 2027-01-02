#pragma once
/* Base console graphics selection, PPSA01547 01.003.001. Read-only apart from the normal rebuild request. */
#define QS_MODEL_KNOWN 0xe003cd8u
#define QS_IS_PRO      0xe003cd0u
#define QS_SELECTED    0xb32ed08u
#define QS_CAPS        0xb32ed0cu
#define QS_EXPOSURE    0xbe60908u /* optional Pro exposure handle, diagnostic only */
#define QS_PROVIDER    0xb32ed18u

#define QS_RENDER_READY 0xb32e0b0u
#define QS_REFRESH      0xe2da3c0u /* followed by busy and forced flags */
#define QS_CURRENT      0xb32ed38u
#define QS_UPSCALER     0xb32f750u
#define QS_TAA          0xb32f990u
#define QS_AGC_COMMANDS 0x12610u  /* graphics thread context member */
/* Clear of FGNG, which owns 0xE6E3000..0xE6E4000, 0xE6E1DB0..0xE6E2988 and
   0xE6E2FC0..0xE6E3000. */
#define QS_PM4    0x8ECA600u
#define QS_PM4_END 0x8ECAB60u /* caves:ignore: exclusive upper bound */
#define QS_CODE  0x8ECABC0u
#define QS_LIMIT 0x8ECB780u
#define QS_STATE 0xE6E2D00u
#define QS_END   0xE6E2F00u  /* caves:ignore: exclusive upper bound */
/* The night fix is made for this place, and put anywhere. */
#define QS_NIGHT     0x8ECB9A0u
#define QS_NIGHT_END 0x8ECBEF0u /* caves:ignore: exclusive upper bound */
#define FG_LAUNCH 0xE6E3800u /* FGNG's launch block */
#define FG_SLOT   0xA346B20u /* the import FGNG hooks last */
#define FG_PAD    0x8EC9300u /* code padding shared with FGNG */
#define FG_PAD_END 0x8ECC000u
/* {address, size} of VI-Patch's places in the padding. Used only as a last resort. */
#define FG_CAVES {0x8EC9400u,0x14B},{0x8EC954Cu,0x31},{0x8ECA220u,0x4C},{0x8ECA270u,0x12E}, \
    {0x8ECA400u,0x1FA},{0x8ECAB60u,0x3B},{0x8ECABA0u,0x19},{0x8ECB880u,0x4F},{0x8ECB8D0u,0x81}, \
    {0x8ECB954u,0x3E},{0x8ECBF00u,0x64},{0x8ECBFA8u,0x50}
