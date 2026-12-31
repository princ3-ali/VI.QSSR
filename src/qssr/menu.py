"""Display metadata for the standalone PS5 renderer."""
INPUTS = (1440,1112,1080,1008,960,900,846,720,480)
OUTPUTS = (1440,1800,2160)
DEFAULT_INPUT = 1080


def joaat(s):
    h = 0
    for b in s.encode("ascii"):
        h = (h + b) * 1025 & 0xffffffff
        h ^= h >> 6
    h = h * 9 & 0xffffffff
    h ^= h >> 11
    return h * 32769 & 0xffffffff


def generate(folder, *, live_input=False):
    # Both resolution rows use native list values. The title never changes.
    labels = [
        ("vip_sec_upscaling", "Upscaling"),
        ("vip_qssr", "QSSR"),
        ("vip_qssr_desc", "Off: the game's own 1440p picture."),
        ("vip_qssr_input", "QSSR Input"),
        ("vip_qssr_input_desc", "Experimental live resize." if live_input else
         "Scene resolution before upscaling. Applies on restart."),
        ("vip_qssr_output", "QSSR Output"),
        ("vip_qssr_output_desc", "Resolution after upscaling. Applies on restart."),
        ("vip_qssr_sharpness", "QSSR Sharpness"),
        ("vip_qssr_sharpness_desc", "Sharpen the QSSR image. Set to 0 to disable sharpening."),
        ("vip_qssr_textures", "QSSR Sharp Textures"),
        ("vip_qssr_textures_desc", "Load sharper textures. Turn off if surfaces shimmer."),
    ]
    choices = INPUTS + OUTPUTS
    rows = labels[1::2]
    first_size = len(labels)
    labels += [(f"vip_qssr_size_{i}", f"{size}p") for i,size in enumerate(choices)]
    keys = [joaat(k) for k, _ in labels]
    if (len(set(keys)) != len(labels) or DEFAULT_INPUT not in INPUTS or
            max(len(s.encode('ascii')) for _,s in labels) >= 64):
        raise ValueError("Bad menu definitions")
    lines = ["#pragma once",
             f"#define QS_INPUT_COUNT {len(INPUTS)}",
             f"#define QS_OUTPUT_COUNT {len(OUTPUTS)}",
             f"#define QS_SIZE_LABEL {first_size}",
             "#define QS_OUTPUT_LINES " + ", ".join(map(str,OUTPUTS)),
             f"#define QS_DEFAULT_INPUT {DEFAULT_INPUT}",
             "#define QS_INPUT_LINES " + ", ".join(map(str,INPUTS)),
             f"#define QS_LABELS {len(labels)}",
             "static const uint32_t label_keys[] = {" + ",".join(map(hex, keys)) + "};",
             "static const char *const label_text[] = {"]
    lines += [f'    "{s}",' for _,s in labels]
    lines += ["};","static const uint32_t row_keys[] = {" +
              ",".join(hex(joaat(k+"_row")) for k,_ in rows)+"};"]
    (folder/"qssr_sizes.h").write_text("\n".join(lines)+"\n", encoding="ascii")
