# VI.QSSR on firmware 7.40, with FGNG

Runs Sony's QSSR upscaler in GTA VI on a base PS5 with firmware **7.40**, beside [FGNG](https://github.com/Swordpdf/ps5-fgng) frame generation. A fork of [VI.QSSR](https://github.com/Clippy95/VI.QSSR) by Clippy95.

> [!IMPORTANT]
> A research project, provided as is and without support. Tested on one console only. Save your game first. No Sony or Rockstar files are included, and none will be provided.

## Setup

1. Convert your own `libScePsmlMfsr2b.prx` (decrypted or fake-signed) with the **[converter](https://princ3-ali.github.io/VI.QSSR/)**. It runs in your browser and uploads nothing.
2. With the game closed, copy the result to `/data/VI-QSSR/libScePsmlMfsr2b.prx` on the PS5.
3. Load FGNG and `VI.QSSR-fgng.elf` from [Releases](https://github.com/princ3-ali/VI.QSSR/releases), then start the game. Keep FGNG's **Launch Render Size** at **As shipped**.
4. Under **Settings → Display → Upscaling**, turn on QSSR and choose your settings. Size changes need a game restart.

The "untested module" warning is expected.

## My recommended settings

| Setting | Value |
| --- | --- |
| QSSR | On |
| QSSR Input | 960p |
| QSSR Output | 1440p |
| QSSR Sharp Textures | On |
| QSSR Sharpness | 70 |

## Tested

| | |
| --- | --- |
| Ran on | base PS5 on 7.40, GTA VI `PPSA38500` 01.003.001, FGNG 1.0.1-lsfg4-test8 |
| Sizes tested | include 1008p input and 1800p output |
| Also worked with | [VIModLoader](https://github.com/flashierpeak/VIModLoader) and the Real Vehicles Pack |
| Not working yet | [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu/releases/tag/v0.8.0-menu) v0.8.0: the game crashed after a few minutes. Cause not known. |
| Not tested / not supported | Leonida Enhanced Edition |

## More

[Results and logs](RESULTS.md) · [How the converter works](converter/README.md) · [Settings, build and credits](DETAILS.md) · [Code changes](https://github.com/princ3-ali/VI.QSSR/compare/ace5421...fw7.40-fgng)

[GPL-3.0](LICENSE). Written with the help of an AI assistant. Not made or approved by Sony or Rockstar Games.
