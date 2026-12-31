# Details

## Settings

| Setting | Values | Applies |
| --- | --- | --- |
| QSSR | On, Off | live |
| QSSR Input | 480p to 1440p, including 1008p | on restart |
| QSSR Output | 1440p, 1800p, 2160p | on restart |
| QSSR Sharpness | 0 to 100 | live |
| QSSR Sharp Textures | On, Off | live |

1008p input and 1800p output have not been tested on a console.

VI.QSSR saves settings and `payload.log` in `/data/VI-QSSR/`.

## Build

Get the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) at the revision named in `build.py`, then:

```sh
python3 build.py --tools DIR
python3 test.py
python3 converter/test_converter.py
```

This branch starts at VI.QSSR v0.2.7 (`ace5421`), because that is the version that was tested. It does not include later VI.QSSR changes, except that the texture bias uses the method from b12. `main` follows the original project, whose [README](https://github.com/Clippy95/VI.QSSR#readme) covers everything not specific to this fork.

## Credits

VI.QSSR is by [Clippy95](https://github.com/Clippy95) and contributors. Its own credits:

- [exploitizm](https://github.com/exploitizm): GTA VI 01.002.001 support ([#8](https://github.com/Clippy95/VI.QSSR/pull/8))
- [Leonida Enhanced Edition 3.3.0](https://github.com/lowbit/leonida-enhanced-edition) and VI-Patch 1.9.5: startup and settings menu code ([original credits](https://github.com/lowbit/leonida-enhanced-edition/blob/v1.2.0/README.md#credits))
- Swordpdf: named settings using the option lists documented in [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg)
- Thomas Pornin: [BearSSL](https://bearssl.org/) SHA-256 ([MIT license](third_party/bearssl/LICENSE))
- [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk): build tools

Added for this fork:

- [vivr-qssr](https://github.com/johninnl-mirror/vivr-qssr) (GPL-3.0-or-later): version values, signing tool and the preparation method, adapted there from Longshot-PS5 and Mihawk's PS5_Vulkan
- [FGNG](https://github.com/Swordpdf/ps5-fgng) (GPL-3.0-or-later): the texture bias setting and notes on the game's renderer
- [AnyPS5](https://github.com/boykopovar/AnyPS5): reference for packet and structure layouts
- [ps5-tools](https://github.com/CreamyG31337/ps5-tools) (MIT): the first of the two renamed functions
- [PS5_QSSRProbe](https://github.com/johninnl-mirror/PS5_QSSRProbe) and [ViceTuner](https://github.com/HSgod/ViceTuner): earlier tests of the module's inputs and of live render scaling

The code and text of this fork were written with the help of an AI assistant and tested on the console by the repository owner.
