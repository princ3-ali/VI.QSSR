# VI.QSSR for FGNG

Runs Sony's QSSR upscaler and [FGNG](https://github.com/Swordpdf/ps5-fgng) frame generation **side by side** in GTA VI, on a base PS5.

I built this fork so that [VI.QSSR](https://github.com/Clippy95/VI.QSSR) by Clippy95 and [FGNG](https://github.com/Swordpdf/ps5-fgng) by Swordpdf can run together. VI.QSSR brings QSSR to the game, and FGNG brings the frame generation. Both wanted the same places in the game's memory, so I changed VI.QSSR to make room for FGNG. FGNG's own files are used as released.

From there I built on it, with wider compatibility and a number of new features. I use it on firmware **7.40** and **4.03**, and some others were reported to work, see [Tested](#tested). If yours is not listed, it may or may not work. Send me your `/data/VI-QSSR/payload.log` and I may be able to help.

**Features**

- **QSSR and FGNG together:** both run in the game at the same time. If FGNG's optional patches or other mods use up the space QSSR needs, it gets its own.
- **Converter for older firmware:** the [converter](#the-module-converter) makes your own copy of the QSSR module work on older firmware. It runs in your browser and uploads nothing. You choose 4.03, 7.00 to 11.60, or 12.00 and newer. The 4.03 file was also reported to work on 6.02.
- **Two game versions:** 01.003.001, and 01.002.001 with FGNG 1.0.1-lsfg4 or newer. I test on both.
- **Night flicker fix:** stops the picture from flickering at night with QSSR on, for example near street lamps or headlights. The fix for 01.003.001 is by [Gaarasu](https://github.com/Gaarasu), and I added 01.002.001.
- **Settings in the game menu:** turn QSSR on or off and change the sizes, sharpness and textures under **Settings → Display → Upscaling**.
- **Settings page on port 8112 (off by default):** change the same settings from your phone or PC, to compare the picture without going through the in-game menus. See [Settings page](#settings-page).
- **Choose your sizes:** QSSR Input from 480p to 1440p, and QSSR Output at 1440p, 1800p or 2160p. This fork added 1008p input, 1800p output and the **QSSR Sharp Textures** switch.
- **Change QSSR Input while you play:** the picture freezes for under a second. Only QSSR Output needs a restart.
- **Fixes file problems by itself:** wrong permissions on the QSSR file, or a file marked as newer than your game (experimental).
- **Stays off when unsure:** if something in the game is not as expected, VI.QSSR does not turn QSSR on, and the log says why.
- **Clear messages and log:** if QSSR does not start, you get an error code on screen, and `payload.log` helps to find out why.
- **Works without FGNG too:** it does not need FGNG, but it is designed to work alongside it.

> [!IMPORTANT]
> A research project, provided as is, with no guarantee of support. I tested it on two consoles only. Save your game first. No Sony or Rockstar files are included, and none will be provided.

**On this page:** [Setup](#setup) · [Settings](#settings) · [Check that it works](#how-to-check-that-qssr-is-working) · [Tested](#tested) · [How it runs beside FGNG](#how-it-runs-beside-fgng) · [The module converter](#the-module-converter) · [Results](#results) · [Build](#build) · [Credits](#credits)

## Setup

1. Convert your own `libScePsmlMfsr2b.prx` (decrypted or fake-signed) with the **[converter](https://princ3-ali.github.io/VI.QSSR/)**. Choose your firmware there. It runs in your browser and uploads nothing. If you already have a converted file that works, keep it.
2. With the game closed, copy the result to `/data/VI-QSSR/libScePsmlMfsr2b.prx` on the PS5.
3. Get latest FGNG elf from sword's Discord, and the `.elf` file from the [latest release](https://github.com/princ3-ali/VI.QSSR/releases/latest). Load both, then start the game. Keep FGNG's **Launch Render Size** at **As shipped**. Keep FGNG's **TAA Live Sizes** at **Off** too. Use QSSR Input and QSSR Output instead. On GTA VI 01.002.001 you need FGNG 1.0.1-lsfg4 or newer: test versions such as test7 and test8 do not start beside QSSR there.
4. Under **Settings → Display → Upscaling**, turn on QSSR and choose your settings. Only the output size needs a game restart.

VI.QSSR saves its settings and `payload.log` in `/data/VI-QSSR/`.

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
| QSSR Input | 480p to 1440p, including 1008p | live, the picture freezes for under a second |
| QSSR Output | 1440p, 1800p, 2160p | on restart |
| QSSR Sharpness | 0 to 100 | live |
| QSSR Sharp Textures | On, Off | live |

Turning QSSR off returns the game to its normal 1440p picture.

**QSSR Sharp Textures** is the automatic texture mip bias from the original VI.QSSR. It has been in this fork since the first build.

If the QSSR settings can't be added to the menu, you get the message `No QSSR menu this time`. You can then change them in `/data/VI-QSSR/settings.txt` and restart the game.

### Settings page

You can change the QSSR settings from a phone or PC in your home network, on port 8112. This makes it easier to compare the picture and troubleshoot, without going through the in-game menus. The page is off by default.

1. Load VI.QSSR and start the game once. Then close the game.
2. In `/data/VI-QSSR/settings.txt`, change `SettingsPage=Off` to `SettingsPage=On`.
3. Start the game and open `http://` followed by your PS5's IP address and `:8112` in a browser.

It has the same five settings as the game menu, and a change shows up in both. The page has no password, so turn it off if you don't trust everyone in your network.

## How to check that QSSR is working

1. Turn on QSSR under **Settings → Display → Upscaling** and restart the game if you changed the output size.
2. Load into the game and play for about a minute.
3. Open `/data/VI-QSSR/payload.log`. Copy it from the PS5 with FTP and open it in any text editor, or, if you already use [ps5upload](https://github.com/phantomptr/ps5upload), view the log file there.

**Look for this line:**

```
QSSR: active at 1706x960 to 2560x1440
```

It means QSSR has replaced the game's own upscaler (TAA). The first size is what the game renders, and the second is what QSSR outputs. Yours should match the sizes you chose. The line is written once per game start. When you change the input size while playing, `QSSR: input active at ...` shows the new one.

When you turn QSSR off or on in the menu, the log also shows the real sizes, for example `QSSR: switched off, 2560x1440 to 2560x1440`.

Since build 29, `Night flicker fix: on, QSSR uses the game's own brightness` comes a few seconds later. It means the fix for flickering at night is working.

**These lines should come before it:**

| Line | Meaning |
| --- | --- |
| `Selected ... (converted for ...) SHA-256 ...` | Your converted module was found. Compare the number with the [checksums](#checksums). `not a file we know` only means that it is not one of those. |
| `Module label: ...` and `Game label: ...` | The SDK version of the module and of your game. If the module's is newer, the PS5 refuses it. |
| `FGNG is in this game. QSSR goes in after it` | FGNG and QSSR are in the game together |
| `Display > Upscaling ready (behind FGNG)` | The QSSR settings were added to the menu |

**If QSSR is not working, you may see:**

| Line | Meaning |
| --- | --- |
| `rc 80020063` | The PS5 refused the module, because it is marked as newer than your game. VI.QSSR then makes a matching copy in `/data/VI-QSSR/matched/`. Your own file is not changed. Let the game load fully, then restart it. |
| `rc 8002000d` | The PS5 was not allowed to load the module. Since build 28, VI.QSSR fixes the permissions when the game starts. If you still see this, set the `/data/VI-QSSR` folder and the file to 777, then restart the game. |
| `rc 80020002` | The game did not find the file. Check that it is `/data/VI-QSSR/libScePsmlMfsr2b.prx`. If it is, the game may not be able to see `/data`. Make sure ShadowMountPlus is running |
| `This libScePsmlMfsr2b.prx is ...` | The file is for a newer firmware than yours. Convert it again and choose your own firmware. |
| `FGNG skipped this launch` | FGNG leaves one launch alone after a game that closed very early. Close the game and start it again. |
| `QSSR unavailable (...). GTA VI kept TAA.` | QSSR did not start. The second number is the error code, for example `8002000d`. The lines above it usually show why. |
| `set FGNG's Launch Render Size to As shipped` | Change that setting in FGNG, then restart the game |
| `FGNG is loaded but not in this game` | FGNG did not start in this game |
| `Night flicker fix: off, ...` | Only this fix is off, QSSR still works. The text after it says why. |
| `Settings page: port 8112 cannot be used` | Something else on the PS5 uses that port. QSSR still works. |
| No `active at` line and no error | QSSR is probably switched off, or you were not in the game long enough |

**Check by eye:** switch QSSR off and on in the menu while standing still. The picture should change slightly.

**Still not working?** [Open an issue](https://github.com/princ3-ali/VI.QSSR/issues) and share your full `payload.log`, along with your firmware version, game version and FGNG version, and I'll try to help. Copy the log before you load VI.QSSR again, because each load starts a new one. The previous one is kept as `payload.log.1`. Please don't share the module or any game files.

## Tested

| | |
| --- | --- |
| **Firmware** | 4.03 · 6.02 \* · 7.40 · 8.00 \* · 12.02 \* · 13.60 \* |
| **Game ID** | `PPSA38500` · `PPSA01547` \* |
| **Game version** | 01.003.001 · 01.002.001 |

\* Not tested by me. Reported to work. [6.02](https://github.com/princ3-ali/VI.QSSR/issues/8) was with the original VI.QSSR and without FGNG. [12.02](https://github.com/princ3-ali/VI.QSSR/issues/4) and 13.60 used a module that was not made with my converter.

Not every combination was tested. On 4.03, see [these notes](#firmware-403).

**Also works with:** [VIModLoader](https://github.com/flashierpeak/VIModLoader) and the Real Vehicles Pack, [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu/releases/tag/v0.8.1-menu) v0.8.1

**Not tested / not supported:** PS5 Pro, Leonida Enhanced Edition

## How it runs beside FGNG

- **Start order:** VI.QSSR waits until FGNG has finished its own launch changes, then goes in after it.
- **Code:** it looks for free space that FGNG left, instead of using its usual place. If there is not enough, only 123 bytes go there, and the rest goes into the memory block that the menu already uses.
- **Graphics memory:** it adds its share to what FGNG already reserved, instead of overwriting FGNG's values.
- **Menu:** its rows are added behind FGNG's, so both show up. For this, two jumps in FGNG's running menu code are pointed at VI.QSSR. FGNG's file on the console is not changed.
- **Safety:** if a place is not as expected, VI.QSSR does not turn QSSR on.

The fork also adds 1008p input, 1800p output, the QSSR Sharp Textures switch and the settings page. [See all code changes](https://github.com/princ3-ali/VI.QSSR/compare/ace5421...qssr-fgng)

## The module converter

The original module fails on older firmware for two reasons: its version fields say it was built for a newer SDK, and it imports functions that the older firmware does not export. What the converter does depends on the firmware you choose:

| Firmware | What changes | Tested |
| --- | --- | --- |
| 4.03 | version, 20 functions added, 2 renamed | yes |
| 7.00 to 11.60 | version, 11 functions added, 2 renamed | yes, on 7.40 |
| 12.00 or newer | version only | no. The same file was [reported to work on 14.40](https://github.com/Clippy95/VI.QSSR/issues/15) |

- The version is set to SDK 4.00, which is what the backported game itself has.
- Until 31 December 2026 the converter set it to 2.00. That file also worked on 7.40, and was reported to work on 8.00. It is otherwise the same as the one for 7.00 to 11.60.
- The functions are added inside the module, so no fakelib is needed for them.
- Two renamed functions are pointed at their older versions.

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
| **Only for 4.03:** | | |
| `tU5e3f9gSiU` | sceKernelIsTrinityMode | always "no". The only one of these nine that QSSR was found to call |
| `W0WEyog0f74` | sceAgcAcquireMemSetEngine | rewritten |
| `hFQ9pUxoLQ4`, `NKIzURsgV7I` | sceAgcGetSemaphoreLabel, sceAgcGetGsOversubscription | return an error |
| `-KRzWekV120` | sceAgcDcbSetIndexSize\_0600 | does nothing |
| `pxx-GoOSdw4`, `8Kly1JrJUlw`, `BYcSvEsINWU`, `N7M3+N-sBCw` | sceAgc(Acb/Dcb)(Set/Push)MarkerSpan | do nothing |

**Limits.** The memory clear only handles one repeated 32-bit value, and does nothing for other patterns. QSSR recorded two fills per frame in these tests. On 7.40 the two interpolant functions exist, but nobody has checked whether QSSR calls them.

### Checksums

| File | SHA-256 |
| --- | --- |
| Original, the one VI.QSSR lists as tested | `3e038374368d196c9bc42cc0167e80a63f29d4413d7110e4233b3bfb3ae25a18` |
| Converted for 4.03, ran on 4.03 | `03f12be1f7fa6310abc07b6416fed9548bebe4e3a6bd31ad34bc45c15b5df5d6` |
| Converted for 7.00 to 11.60, ran on 7.40 | `421bc99ed46e4a329dd9db32480309ba77eb864d8936d9092846914722106033` |
| Converted for 12.00 or newer | `c386a4b246226c14611b22d98c578fe1bbbd2b3a83bd8b1c83ca0485fd84878b` |
| Converted for 12.00 or newer by another tool. Reported to work on 12.70 and 12.02 | `92e8bb32eb0da5f447e9a79dd5578333123a01e6f1bced77a723b4f591a3e387` |
| From the earlier converter, ran on 7.40 | `c70fa5037452c17a2f2b56e81e338f04438fff7c3ee96d3e27d8aac03c0ddf11` |

### Convert with Python instead

The script makes the same files as the page. It needs Python 3.9 or newer, a C++20 compiler, zlib and a copy of [vivr-qssr](https://github.com/johninnl-mirror/vivr-qssr) (tested with commit `3936cd9`), whose signing tool it uses.

```sh
cd vivr-qssr
python3 /path/to/converter/prepare_for_vi_qssr.py /path/to/libScePsmlMfsr2b.prx --firmware 7.40
```

`converter/shim.c` is the source of the replacements, and `converter/build_shim.py` checks that it compiles to the bytes in the converter.

### Firmware 4.03

- **Black screen at launch:** here GTA VI itself often starts with a black screen that never ends, also without any mods. Close the game and start it again.
- **The backport matters:** the one I tested brings its own newer `libSceAgc` and `libSceAgcDriver` in its `fakelib` folder. A backport without them is not tested.
- **Save often:** in early tests the game got stuck loading once with FGNG, and crashed once with both. The cause is not known.

### Other firmware

Facts that may help anyone who wants to try another version:

- The added functions are inside the module, and its calls go straight to them.
- The two older interpolant functions exist on 7.40 (this test) and on 11.60 ([AnyPS5](https://github.com/boykopovar/AnyPS5) notes from a console).
- [ps5-tools](https://github.com/CreamyG31337/ps5-tools) reports wrong colours in one other game after the same interpolant rename.
- [VI.QSSR #23](https://github.com/Clippy95/VI.QSSR/pull/23) has a different converter, which its author reports booting on 10.01.

## Results

On 7.40: one console, one game version, normal play.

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
| Change the input size automatically in busy places | Works, but the picture freezes 0.75 to 0.84 s each time. Kept only as a menu setting. |
| PSML option bit 4 (dilated motion vectors) | Refused. PS5_QSSRProbe saw the same, `0x8a8a0016` |
| PSML small particle mask input | The game leaves it empty. Its stencil tags ground, sky, vehicles, people, plants and props; no particle tag was seen. Four other 8 bit images were not examined. [Log](logs/particle-mask-search.txt) |
| PSML exposure input | The game's handle is empty on a base PS5. Since build 29, QSSR gets the game's brightness in another way, see [Credits](#credits) |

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

This branch starts at VI.QSSR v0.2.7 (`ace5421`), because that is the version that was tested. It does not include later VI.QSSR changes, except for the texture bias method from b12, the message for a missing menu, and the night flicker fix from [#35](https://github.com/Clippy95/VI.QSSR/pull/35). `main` follows the original project, whose [README](https://github.com/Clippy95/VI.QSSR#readme) covers everything not specific to this fork.

## Credits

This project only joins other people's work together. The two that matter most:

- **[FGNG](https://github.com/Swordpdf/ps5-fgng) by [Swordpdf](https://github.com/Swordpdf):** the frame generation this fork was made to run beside. All of the frame generation is FGNG's own work. It is not included here, and its public source showed which places in the game to keep clear. FGNG has [its own credits](https://github.com/Swordpdf/ps5-fgng#credits).
- **[VI.QSSR](https://github.com/Clippy95/VI.QSSR) by [Clippy95](https://github.com/Clippy95) and contributors:** the mod this is a fork of. It does the work of running QSSR in the game. The QSSR Sharp Textures switch uses the method from its b12 version. VI.QSSR has [its own credits](https://github.com/Clippy95/VI.QSSR#credits).

Also used for this fork:

- [ziernaht](https://github.com/ziernaht): support for FGNG on GTA VI 01.002.001 ([#2](https://github.com/princ3-ali/VI.QSSR/pull/2))
- [Billyym1](https://github.com/Billyym1): one more known module ([#7](https://github.com/princ3-ali/VI.QSSR/pull/7))
- [Gaarasu](https://github.com/Gaarasu): the night flicker fix for 01.003.001 ([VI.QSSR #35](https://github.com/Clippy95/VI.QSSR/pull/35)). I changed it to run beside FGNG and added 01.002.001
- Thanks for the compatibility reports: [nimiral](https://github.com/nimiral) for 6.02 ([#8](https://github.com/princ3-ali/VI.QSSR/issues/8)), [AmirHAskari](https://github.com/AmirHAskari) for 8.00, [dilalej](https://github.com/dilalej) for 12.02 ([#4](https://github.com/princ3-ali/VI.QSSR/issues/4)), and [alexmercury647](https://github.com/alexmercury647) for 01.002.001 on 4.03 ([#5](https://github.com/princ3-ali/VI.QSSR/issues/5))
- [vivr-qssr](https://github.com/johninnl-mirror/vivr-qssr) (GPL-3.0-or-later): version values, signing tool and the preparation method, adapted there from Longshot-PS5 and Mihawk's PS5_Vulkan
- [AnyPS5](https://github.com/boykopovar/AnyPS5): reference for packet and structure layouts
- [ps5-tools](https://github.com/CreamyG31337/ps5-tools) (MIT): the first of the two renamed functions
- [PS5_QSSRProbe](https://github.com/johninnl-mirror/PS5_QSSRProbe) and [ViceTuner](https://github.com/HSgod/ViceTuner): earlier tests of the module's inputs and of live render scaling

The code and text of this fork were written with the help of an AI assistant and tested on the console by the repository owner.

## License

[GPL-3.0](LICENSE). Files from other projects keep their own notices. Not made or approved by Sony or Rockstar Games.
