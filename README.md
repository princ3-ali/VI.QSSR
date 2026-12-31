# VI.QSSR for FGNG

Runs Sony's QSSR upscaler and [FGNG](https://github.com/Swordpdf/ps5-fgng) frame generation **side by side** in GTA VI, on a base PS5 with firmware **7.40**.

I made this fork to use QSSR and FGNG together on my PS5, which is on firmware 7.40. [VI.QSSR](https://github.com/Clippy95/VI.QSSR) by Clippy95 brings QSSR to the game, and [FGNG](https://github.com/Swordpdf/ps5-fgng) by Swordpdf brings the frame generation. Both wanted the same places in the game's memory, so I changed VI.QSSR to make room for FGNG. FGNG's own files are used as released.

The QSSR module did not load on 7.40 either, so I backported it: the [converter](#the-module-converter) makes your own copy of the module work on 7.40. Reported to work on 8.00 as well. It may or may not work on other firmware versions around that, because I could only test 7.40 myself. With some logs (`/data/VI-QSSR/payload.log`), I may be able to get it to work on other versions.

> [!IMPORTANT]
> A research project, provided as is, with no guarantee of support. I tested it on one console only. Save your game first. No Sony or Rockstar files are included, and none will be provided.

**On this page:** [Setup](#setup) · [Settings](#settings) · [Check that it works](#how-to-check-that-qssr-is-working) · [Tested](#tested) · [How it runs beside FGNG](#how-it-runs-beside-fgng) · [The module converter](#the-module-converter) · [Results](#results) · [Build](#build) · [Credits](#credits)

## Setup

1. Convert your own `libScePsmlMfsr2b.prx` (decrypted or fake-signed) with the **[converter](https://princ3-ali.github.io/VI.QSSR/)**. It runs in your browser and uploads nothing.
2. With the game closed, copy the result to `/data/VI-QSSR/libScePsmlMfsr2b.prx` on the PS5.
3. Get latest FGNG elf from sword's Discord, and the `.elf` file from the [latest release](https://github.com/princ3-ali/VI.QSSR/releases/latest). Load both, then start the game. Keep FGNG's **Launch Render Size** at **As shipped**. On GTA VI 01.002.001 you need FGNG 1.0.1-lsfg4 or newer: test versions such as test7 and test8 do not start beside QSSR there.
4. Under **Settings → Display → Upscaling**, turn on QSSR and choose your settings. Size changes need a game restart.

The "untested module" warning is expected, because the converted file differs from the original. VI.QSSR saves its settings and `payload.log` in `/data/VI-QSSR/`.

## Settings

### My recommended settings

| Setting | Value |
| --- | --- |
| QSSR | On |
| QSSR Input | 960p |
| QSSR Output | 1440p |
| QSSR Sharp Textures | On |
| QSSR Sharpness | 70 |

### All values

| Setting | Values | Applies |
| --- | --- | --- |
| QSSR | On, Off | live |
| QSSR Input | 480p to 1440p, including 1008p | on restart |
| QSSR Output | 1440p, 1800p, 2160p | on restart |
| QSSR Sharpness | 0 to 100 | live |
| QSSR Sharp Textures | On, Off | live |

Turning QSSR off returns the game to its normal 1440p picture.

## How to check that QSSR is working

1. Turn on QSSR under **Settings → Display → Upscaling** and restart the game if you changed a size.
2. Load into the game and play for about a minute.
3. Open `/data/VI-QSSR/payload.log`. Copy it from the PS5 with FTP and open it in any text editor, or, if you already use [ps5upload](https://github.com/phantomptr/ps5upload), view the log file there.

**Look for this line:**

```
QSSR: active at 1706x960 to 2560x1440
```

It means QSSR has replaced the game's own upscaler (TAA). The first size is what the game renders, and the second is what QSSR outputs. Yours should match the sizes you chose. The line is written once per game start.

When you turn QSSR off or on in the menu, the log also shows the real sizes, for example `QSSR: switched off, 2560x1440 to 2560x1440`.

**These lines should come before it:**

| Line | Meaning |
| --- | --- |
| `Selected ... SHA-256 c70fa503...` | Your converted module is the same file I tested. It says "untested", which is expected. |
| `FGNG is in this game. QSSR goes in after it` | FGNG and QSSR are in the game together |
| `Display > Upscaling ready (behind FGNG)` | The QSSR settings were added to the menu |

**If QSSR is not working, you may see:**

| Line | Meaning |
| --- | --- |
| `rc 80020063` | The console refused the module. Check that you copied the converted file, not the original. |
| `QSSR unavailable. GTA VI kept TAA.` | QSSR did not start. The lines above it usually show why. |
| `set FGNG's Launch Render Size to As shipped` | Change that setting in FGNG, then restart the game |
| `FGNG is loaded but not in this game` | FGNG did not start in this game |
| No `active at` line and no error | QSSR is probably switched off, or you were not in the game long enough |

**Check by eye:** switch QSSR off and on in the menu while standing still. The picture should change slightly.

**Still not working?** [Open an issue](https://github.com/princ3-ali/VI.QSSR/issues) and share your full `payload.log`, along with your firmware version, game version and FGNG version, and I'll try to help. Copy the log before you load VI.QSSR again, because each load starts a new one. The previous one is kept as `payload.log.1`. Please don't share the module or any game files.

## Tested

| | |
| --- | --- |
| Ran on | base PS5 on 7.40, GTA VI `PPSA38500` 01.003.001, FGNG 1.0.1-lsfg4, 1.0.1-lsfg4-test8 and 1.0.1-lsfg4-test8-logs |
| Reported to work on | firmware 8.00, GTA VI `PPSA01547` 01.003.001, FGNG test 7 |
| Sizes tested | include 1008p input and 1800p output |
| Also worked with | [VIModLoader](https://github.com/flashierpeak/VIModLoader) and the Real Vehicles Pack, [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu/releases/tag/v0.8.1-menu) v0.8.1 |
| Not tested / not supported | Leonida Enhanced Edition |

## How it runs beside FGNG

- **Start order:** VI.QSSR waits until FGNG has finished its own launch changes, then goes in after it.
- **Code:** it looks for free space that FGNG left, instead of using its usual place. If there is not enough, only 123 bytes go there, and the rest goes into the memory block that the menu already uses.
- **Graphics memory:** it adds its share to what FGNG already reserved, instead of overwriting FGNG's values.
- **Menu:** its rows are added behind FGNG's, so both show up. For this, two jumps in FGNG's running menu code are pointed at VI.QSSR. FGNG's file on the console is not changed.
- **Safety:** if a place is not as expected, VI.QSSR does not turn QSSR on.

The fork also adds 1008p input, 1800p output and the QSSR Sharp Textures switch. [See all code changes](https://github.com/princ3-ali/VI.QSSR/compare/ace5421...qssr-fgng)

## The module converter

The original module fails on 7.40 for two reasons: its version fields say it was built for a newer SDK, and it imports functions that 7.40 does not export. The converter:

- lowers the two version fields
- adds replacements for the missing functions inside the module, so no fakelib is needed
- points two renamed functions at the older versions that 7.40 has

The upscaling code is not changed. Encrypted modules are refused.

| Import | Function | Handling |
| --- | --- | --- |
| `BfBDZGbti7A` | sceAgcGetIsTrinityMode | always "no" |
| `6nths4DHNrs` | sceAgcCbMemsetExclusive | DMA fill, see limits |
| `fPSCdQxgpSw`, `d4NZIlguzv0` | sceAgc(Async)WriteDataPatchSetAddressOrOffset | rewritten |
| `tmy-+rBpspY`, `EJBA4dbmvfg` | sceAgc(Async)WriteDataPatchSetDst | rewritten |
| `eAy8eGNsCuU`, `y5K5tPktiL8` | sceAgc(Async)WriteDataPatchSetCachePolicy | rewritten |
| `ICkECTBxrMw` | sceAgcGetGsPrimPayload | rewritten |
| `fxmF53LHALE` | \_\_std\_max\_4u | rewritten |
| `3sssb+7Wn9M` | \_\_std\_find\_trivial\_8 | rewritten |
| `dbOlWdppb4o` | sceAgcCreateInterpolantMapping\_10000 | older version, `pdEV7bI6COI` |
| `vieBRwlh1Lw` | sceAgcUpdateInterpolantMapping\_10000 | older version, `SbuY2jN+axQ` |

**Limits.** The memory clear only handles one repeated 32-bit value, and does nothing for other patterns. QSSR recorded two fills per frame in these tests. On this console the two interpolant functions exist, but nobody has checked whether QSSR calls them.

### Checksums

| File | SHA-256 |
| --- | --- |
| Original, the one VI.QSSR lists as tested | `3e038374368d196c9bc42cc0167e80a63f29d4413d7110e4233b3bfb3ae25a18` |
| Converted, the one that ran on 7.40 | `c70fa5037452c17a2f2b56e81e338f04438fff7c3ee96d3e27d8aac03c0ddf11` |

### Convert with Python instead

The script makes the same file as the page. It needs Python 3.9 or newer, a C++20 compiler, zlib and a copy of [vivr-qssr](https://github.com/johninnl-mirror/vivr-qssr) (tested with commit `3936cd9`), whose signing tool it uses.

```sh
cd vivr-qssr
python3 /path/to/converter/prepare_for_vi_qssr.py /path/to/libScePsmlMfsr2b.prx --add-missing
```

`converter/shim.c` is the source of the replacements, and `converter/build_shim.py` checks that it compiles to the bytes in the converter.

### Other firmware

I tested only 7.40, on one base PS5. Reported to work on 8.00 as well. The converter always makes the same file, whatever the firmware.

Facts that may help anyone who wants to try another version:

- The replacements are inside the module, and its calls go straight to them.
- The two older interpolant functions exist on 7.40 (this test) and on 11.60 ([AnyPS5](https://github.com/boykopovar/AnyPS5) notes from a console).
- [ps5-tools](https://github.com/CreamyG31337/ps5-tools) reports wrong colours in one other game after the same interpolant rename.
- [VI.QSSR #23](https://github.com/Clippy95/VI.QSSR/pull/23) has a different converter, which its author reports booting on 10.01.

## Results

One console, one game version, normal play.

### Does QSSR really run on the GPU?

QSSR keeps its picture history in a memory block that nothing else uses. The payload read 64 places in it, a few seconds to a minute apart.

| QSSR | Places that changed |
| --- | --- |
| On | 52 to 62 of 64, in every look |
| Off | 0 of 64, in every look |

One session lasted over 30 minutes with 16 display rebuilds and more than 19,000 QSSR frames, without a crash. Logs: [start](logs/gpu-proof-start.txt), [long run](logs/gpu-proof-long-run.txt).

### What did not work

| Idea | Result |
| --- | --- |
| Lower the render scale live, without a reset | The game kept rendering 1920x1080. No effect. |
| Change the input size with a graphics reset in busy places | Works, but the picture freezes 0.75 to 0.84 s. Not kept. |
| PSML option bit 4 (dilated motion vectors) | Refused. PS5_QSSRProbe saw the same, `0x8a8a0016` |
| PSML small particle mask input | The game leaves it empty. Its stencil tags ground, sky, vehicles, people, plants and props; no particle tag was seen. Four other 8 bit images were not examined. [Log](logs/particle-mask-search.txt) |
| PSML exposure input | The game's handle is empty on a base PS5, so QSSR's own exposure is used |

### Mistakes worth avoiding

- The address given to PSML for its context is a direct memory **offset**, not a virtual address. A GPU write to it as an address most likely caused one of the crashes.
- On 7.40 the physical address was that offset plus 4 GiB, and PSML mapped the whole block itself.
- A debugger read can report success without reading anything. Check that the data differs from place to place before trusting it.

## Build

Get the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) at the revision named in `build.py`, then:

```sh
python3 build.py --tools DIR
python3 test.py
python3 converter/test_converter.py
```

This branch starts at VI.QSSR v0.2.7 (`ace5421`), because that is the version that was tested. It does not include later VI.QSSR changes, except that the texture bias uses the method from b12. `main` follows the original project, whose [README](https://github.com/Clippy95/VI.QSSR#readme) covers everything not specific to this fork.

## Credits

This project only joins other people's work together. The two that matter most:

- **[FGNG](https://github.com/Swordpdf/ps5-fgng) by [Swordpdf](https://github.com/Swordpdf):** the frame generation this fork was made to run beside. All of the frame generation is FGNG's own work. It is not included here, and its public source showed which places in the game to keep clear. FGNG has [its own credits](https://github.com/Swordpdf/ps5-fgng#credits).
- **[VI.QSSR](https://github.com/Clippy95/VI.QSSR) by [Clippy95](https://github.com/Clippy95) and contributors:** the mod this is a fork of. It does the work of running QSSR in the game. The QSSR Sharp Textures switch uses the method from its b12 version. VI.QSSR has [its own credits](https://github.com/Clippy95/VI.QSSR#credits).

Also used for this fork:

- [ziernaht](https://github.com/ziernaht): support for FGNG on GTA VI 01.002.001 ([#2](https://github.com/princ3-ali/VI.QSSR/pull/2))
- [vivr-qssr](https://github.com/johninnl-mirror/vivr-qssr) (GPL-3.0-or-later): version values, signing tool and the preparation method, adapted there from Longshot-PS5 and Mihawk's PS5_Vulkan
- [AnyPS5](https://github.com/boykopovar/AnyPS5): reference for packet and structure layouts
- [ps5-tools](https://github.com/CreamyG31337/ps5-tools) (MIT): the first of the two renamed functions
- [PS5_QSSRProbe](https://github.com/johninnl-mirror/PS5_QSSRProbe) and [ViceTuner](https://github.com/HSgod/ViceTuner): earlier tests of the module's inputs and of live render scaling

The code and text of this fork were written with the help of an AI assistant and tested on the console by the repository owner.

## License

[GPL-3.0](LICENSE). Files from other projects keep their own notices. Not made or approved by Sony or Rockstar Games.
