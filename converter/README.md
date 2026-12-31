# QSSR module converter

Makes your own copy of `libScePsmlMfsr2b.prx` load on PS5 firmware 7.40. It does not decrypt modules.

## Why the original module fails on 7.40

1. Two version fields say it was built for a newer SDK.
2. It imports functions that 7.40 does not export.

## What the converter does

- Lowers the two version fields.
- Adds replacements for the missing functions inside the module, so no fakelib is needed.
- Points two renamed functions at the older versions that 7.40 has.

The upscaling code is not changed.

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

## Other firmware

Only 7.40 has been tested, on one base PS5. The converter always makes the same file, whatever the firmware.

Facts that may help anyone who wants to try another version:

- The replacements are inside the module, and its calls go straight to them.
- The two older interpolant functions exist on 7.40 (this test) and on 11.60 ([AnyPS5](https://github.com/boykopovar/AnyPS5) notes from a console).
- [ps5-tools](https://github.com/CreamyG31337/ps5-tools) reports wrong colours in one other game after the same interpolant rename.
- [VI.QSSR #23](https://github.com/Clippy95/VI.QSSR/pull/23) has a different converter, which its author reports booting on 10.01.

Save your game first.

## Use the converter

**In a browser:** open the [converter page](https://princ3-ali.github.io/VI.QSSR/), or `docs/index.html` from a download, and choose your **decrypted** module. The page does all the work locally and makes no network requests. If the result has the checksum `c70fa5037452c17a2f2b56e81e338f04438fff7c3ee96d3e27d8aac03c0ddf11`, it says that the file is identical to the tested one.

**With Python:** both do the same conversion. `test_converter.py` compares them on made-up modules (needs Node).

You need Python 3.9 or newer, a C++20 compiler, zlib, your own **decrypted** module, and a copy of [vivr-qssr](https://github.com/johninnl-mirror/vivr-qssr) (tested with commit `3936cd9`), whose signing tool is used.

```sh
cd vivr-qssr
python3 /path/to/converter/prepare_for_vi_qssr.py /path/to/decrypted.prx --add-missing
```

Copy the result to `/data/VI-QSSR/libScePsmlMfsr2b.prx` with the game closed. VI.QSSR then reports an "untested module", because the file no longer matches the original.

`shim.c` is the source of the replacements. `python3 build_shim.py` compiles it and compares the result with the bytes in the converter.
