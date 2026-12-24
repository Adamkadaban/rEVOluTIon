#!/usr/bin/env python3
"""convimg-lite: CE-style PNG -> GraphX 8bpp sprites, 1555 palettes, tile data.

Supports the common convimg YAML subset used by CE game projects:
palettes (fixed-entries/max-entries/images), converts (images, palette,
transparent-color-index), outputs (type c, include-file, const). Run
`convimg.py config.yaml` or direct mode `convimg.py image.png --name foo`.
"""
import argparse
import glob
import os
import re
import sys

try:
    from PIL import Image
except ImportError:
    Image = None

try:
    import yaml
except ImportError:
    yaml = None

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zx7  # noqa: E402


def rgb1555(r, g, b):
    return (((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3) |
            (((g >> 2) & 1) << 15)) & 0xFFFF


XL_IBC_PALETTE = None


def xlibc_palette():
    """Default xlibc palette from GraphX's gfx_SetDefaultPalette formula."""
    global XL_IBC_PALETTE
    if XL_IBC_PALETTE is None:
        words = []
        for i in range(256):
            lo = (((((i >> 1) | (i << 7)) & 0xFF) ^ i) & 0xE0) ^ i
            hi = ((((i >> 5) & 1) << 7) | (i >> 1)) & 0xFF
            words.append(lo | (hi << 8))
        XL_IBC_PALETTE = words
    return XL_IBC_PALETTE


def palette_rgb(entry):
    r5 = (entry >> 10) & 31
    g5 = ((entry >> 5) & 31) | ((entry >> 15) & 1) << 5
    b5 = entry & 31
    r = (r5 * 255 + 15) // 31
    g = (g5 * 255 + 31) // 63
    b = (b5 * 255 + 15) // 31
    return r, g, b


def sanitize_name(path):
    base = os.path.splitext(os.path.basename(path))[0]
    name = re.sub(r"[^A-Za-z0-9_]", "_", base)
    if not name or name[0].isdigit():
        name = "_" + name
    return name


def load_rgba(path):
    if Image is None:
        raise SystemExit("Pillow is required for convimg.py")
    with Image.open(path) as im:
        return im.convert("RGBA")


def expand_images(patterns, base_dir):
    if isinstance(patterns, str):
        patterns = [patterns]
    out = []
    for pat in patterns or []:
        p = pat if os.path.isabs(pat) else os.path.join(base_dir, pat)
        matches = sorted(glob.glob(p))
        if matches:
            out.extend(matches)
        else:
            raise SystemExit(f"convimg: no images matched {pat!r}")
    return out


def parse_fixed_palette(entries):
    fixed = []
    for ent in entries or []:
        color = dict(ent)
        if isinstance(ent.get("color"), dict):
            color = dict(ent["color"])
        idx = color.get("index", ent.get("index", 0))
        fixed.append((int(idx), (int(color["r"]), int(color["g"]), int(color["b"]))))
    return fixed


def build_palette(spec, converts_for_palette, base_dir):
    """Return (rgba_palette list of (r,g,b) or None for xlibc, fixed_map)."""
    if spec == "xlibc":
        return [palette_rgb(w) for w in xlibc_palette()], {}
    fixed = parse_fixed_palette(spec.get("fixed-entries"))
    for ent in spec.get("fixed-color", []) or []:
        if isinstance(ent, dict) and "color" in ent:
            ent = ent["color"]
        fixed.append((int(ent.get("index", 0)),
                      (int(ent["r"]), int(ent["g"]), int(ent["b"]))))
    if isinstance(spec.get("fixed-color"), dict):
        ent = spec["fixed-color"]
        fixed.append((int(ent.get("index", 0)),
                      (int(ent["r"]), int(ent["g"]), int(ent["b"]))))
    max_entries = int(spec.get("max-entries", 256))
    max_entries = max(1, min(256, max_entries))
    out_pal = [None] * max_entries
    reserved = set()
    for idx, rgbc in fixed:
        if 0 <= idx < max_entries:
            out_pal[idx] = rgbc
            reserved.add(idx)
    for conv in converts_for_palette:
        if "_images" not in conv:
            conv["_images"] = expand_images(conv.get("images"), base_dir) if conv.get("images") else []
    images = spec.get("images")
    if images == "automatic":
        image_paths = []
        for conv in converts_for_palette:
            image_paths.extend(conv["_images"])
    elif images:
        image_paths = expand_images(images, base_dir)
    else:
        image_paths = []
        for conv in converts_for_palette:
            image_paths.extend(conv["_images"])
    unique = []
    seen = set()
    for path in image_paths:
        im = load_rgba(path)
        for r, g, b, a in im.getdata():
            if a >= 128 and (r, g, b) not in seen:
                seen.add((r, g, b))
                unique.append((r, g, b))
    fixed_rgb_map = {rgbc: idx for idx, rgbc in fixed if 0 <= idx < max_entries}
    opaque_unique = [c for c in unique if c not in fixed_rgb_map]
    free = [i for i in range(max_entries) if i not in reserved]
    if len(opaque_unique) > len(free):
        # Median-cut quantize the unique colors with Pillow.
        try:
            from PIL import Image
            n = len(opaque_unique)
            tmp = Image.new("RGB", (n, 1))
            tmp.putdata(opaque_unique)
            q = tmp.quantize(colors=max(1, len(free)), method=Image.Quantize.MEDIANCUT)
            raw = q.getpalette() or []
            qcolors = [(raw[i], raw[i + 1], raw[i + 2])
                       for i in range(0, min(len(raw), len(free) * 3), 3)]
            chosen = qcolors[:len(free)]
        except Exception:
            chosen = opaque_unique[:len(free)]
    else:
        chosen = opaque_unique
    for idx, rgbc in zip(free, chosen):
        if idx < max_entries:
            out_pal[idx] = rgbc
    return out_pal, fixed_rgb_map


def nearest_index(rgbc, pal, skip, cache):
    key = (rgbc, id(pal), skip if isinstance(skip, int) else -1)
    if key in cache:
        return cache[key]
    best_i, best_d = 0, 1 << 60
    for i, pc in enumerate(pal):
        if pc is None or i == skip:
            continue
        dr = rgpc_dr = rgbc[0] - pc[0]
        dg = rgbc[1] - pc[1]
        db = rgbc[2] - pc[2]
        d = dr * dr + dg * dg + db * db
        if d < best_d:
            best_d, best_i = d, i
    cache[key] = best_i
    return best_i


def convert_images(conv, palette, is_xlibc, fixed_rgb_map, base_dir):
    """Return list of (name, width, height, bytes) for a convert."""
    transparent = conv.get("transparent-color-index")
    if transparent is not None:
        transparent = int(transparent)
        if not (0 <= transparent < 256):
            raise SystemExit("convimg: transparent-color-index out of range")
    images = expand_images(conv.get("images"), base_dir)
    conv["_images"] = images
    entries = []
    transparent_rgb = None
    if transparent is not None and not is_xlibc:
        if 0 <= transparent < len(palette) and palette[transparent] is not None:
            transparent_rgb = palette[transparent]
    cache = {}
    pal_entries = (palette if not is_xlibc else palette)
    for path in images:
        im = load_rgba(path)
        w, h = im.size
        data = bytearray()
        for r, g, b, a in im.getdata():
            is_trans = a < 128 or (transparent_rgb is not None and
                                   (r, g, b) == transparent_rgb)
            if is_trans:
                if transparent is None:
                    # Auto-transparent: reserve index 0 for this image set.
                    idx = 0
                else:
                    idx = transparent
            else:
                rgbc = (r, g, b)
                if rgbc in fixed_rgb_map:
                    idx = fixed_rgb_map[rgbc]
                else:
                    idx = nearest_index(rgbc, pal_entries, transparent, cache)
            data.append(idx & 0xFF)
        if w > 255 or h > 255:
            raise SystemExit(f"convimg: {path} is {w}x{h}; GraphX sprites max 255x255")
        entries.append((sanitize_name(path), w, h, bytes(data)))
    return entries


def emit_byte_array(stream, ctype, name, data, qualifier="", per_line=16):
    stream.write(f"{qualifier}{ctype} {name}[{len(data)}] =\n{{\n")
    for i in range(0, len(data), per_line):
        chunk = data[i:i + per_line]
        stream.write("    " + ",".join(f"0x{b:02X}" for b in chunk) +
                     ("," if i + per_line < len(data) else "") + "\n")
    stream.write("};\n")


def write_sprite(out_dir, name, w, h, pixels, const=False):
    data = bytes([w & 0xFF, h & 0xFF]) + pixels
    qual = "const " if const else ""
    guard = f"{name}_include_file"
    with open(os.path.join(out_dir, f"{name}.h"), "w") as f:
        f.write(f"#ifndef {guard}\n#define {guard}\n\n#ifdef __cplusplus\nextern \"C\" {{\n#endif\n\n")
        f.write(f"#define {name}_width {w}\n#define {name}_height {h}\n"
                f"#define {name}_size {len(data)}\n"
                f"#define {name} ((gfx_sprite_t*){name}_data)\n"
                f"extern {qual}unsigned char {name}_data[{len(data)}];\n\n")
        f.write("#ifdef __cplusplus\n}\n#endif\n\n#endif\n")
    with open(os.path.join(out_dir, f"{name}.c"), "w") as f:
        f.write('#include "graphx.h"\n')
        f.write(f'#include "{name}.h"\n\n')
        emit_byte_array(f, "unsigned char", f"{name}_data", data, qual)


def write_palette(out_dir, name, palette, const=False):
    words = [0 if p is None else rgb1555(*p) for p in palette]
    data = bytearray()
    for w in words:
        data.extend((w & 0xFF, (w >> 8) & 0xFF))
    qual = "const " if const else ""
    guard = f"{name}_include_file"
    with open(os.path.join(out_dir, f"{name}.h"), "w") as f:
        f.write(f"#ifndef {guard}\n#define {guard}\n\n#ifdef __cplusplus\nextern \"C\" {{\n#endif\n\n")
        f.write(f"extern {qual}unsigned char {name}[{len(data)}];\n\n"
                "#ifdef __cplusplus\n}\n#endif\n\n#endif\n")
    with open(os.path.join(out_dir, f"{name}.c"), "w") as f:
        f.write(f'#include "{name}.h"\n\n')
        emit_byte_array(f, "unsigned char", name, data, qual)


def load_config(path):
    if yaml is None:
        raise SystemExit("PyYAML is required for convimg YAML configs")
    with open(path) as f:
        cfg = yaml.safe_load(f) or {}
    if not isinstance(cfg, dict):
        raise SystemExit("convimg: config root must be a mapping")
    return cfg


def run_config(config_path, output_dir=None, compress=False):
    base_dir = os.path.dirname(os.path.abspath(config_path))
    cfg = load_config(config_path)
    out_dir = output_dir or os.path.join(base_dir, "generated")
    os.makedirs(out_dir, exist_ok=True)

    converts = cfg.get("converts", []) or []
    for c in converts:
        c["_images"] = expand_images(c.get("images"), base_dir) if c.get("images") else []

    palette_specs = {}
    for ps in cfg.get("palettes", []) or []:
        if isinstance(ps, str):
            ps = {"name": ps}
        if not ps.get("name"):
            continue
        users = [c for c in converts if c.get("palette") == ps["name"]]
        palette_specs[ps["name"]] = (ps, users)
    if any(c.get("palette") == "xlibc" for c in converts):
        palette_specs.setdefault("xlibc", ({"name": "xlibc"}, []))

    built = {}
    for pname, (ps, users) in palette_specs.items():
        built[pname] = build_palette(ps, users, base_dir)

    outputs = cfg.get("outputs", []) or []
    if not outputs:
        outputs = [{"type": "c", "include-file": "gfx.h", "converts": [c["name"] for c in converts]}]
    written = set()
    generated_headers = []
    for out in outputs:
        otype = out.get("type", "c")
        if otype not in ("c",):
            if otype == "bin":
                # Minimal binary output: concatenate converted sprite payloads.
                data = bytearray()
                for cname in out.get("converts", []) or []:
                    conv = next((c for c in converts if c.get("name") == cname), None)
                    if not conv:
                        continue
                    pname = conv.get("palette", "xlibc")
                    pal, fixed = built[pname]
                    for n, w, h, pixels in convert_images(conv, pal, pname == "xlibc", fixed, base_dir):
                        data.extend(bytes([w, h]) + pixels)
                name = out.get("name", "assets")
                with open(os.path.join(out_dir, f"{name}.bin"), "wb") as f:
                    f.write(data)
                continue
            print(f"convimg: skipping unsupported output type {otype}", file=sys.stderr)
            continue
        const = bool(out.get("const", False))
        umbrellas = []
        for pname in out.get("palettes", []) or []:
            if pname == "xlibc" or pname not in built:
                continue
            if pname not in written or True:
                ps, _ = palette_specs[pname]
                pal, _ = built[pname]
                write_palette(out_dir, pname, pal, const)
                written.add(pname)
            generated_headers.append(pname)
        for cname in out.get("converts", []) or []:
            conv = next((c for c in converts if c.get("name") == cname), None)
            if not conv:
                continue
            pname = conv.get("palette", "xlibc")
            if pname not in built:
                raise SystemExit(f"convimg: convert {cname} references unknown palette {pname}")
            pal, fixed = built[pname]
            if conv.get("compress") == "zx7" or compress:
                if conv.get("compress") == "zx7":
                    print(f"convimg: {cname}: zx7 requested; raw sprites emitted (use zx7.py for archives)", file=sys.stderr)
            for n, w, h, pixels in convert_images(conv, pal, pname == "xlibc", fixed, base_dir):
                if n not in written:
                    write_sprite(out_dir, n, w, h, pixels, const)
                    written.add(n)
                generated_headers.append(n)
        inc_name = out.get("include-file")
        if inc_name:
            guard = sanitize_name(inc_name) + ("_include_file" if not inc_name.endswith(".h") else "")
            guard = re.sub(r"[^A-Za-z0-9_]", "_", guard)
            with open(os.path.join(out_dir, inc_name), "w") as f:
                f.write(f"#ifndef {guard}\n#define {guard}\n\n#ifdef __cplusplus\nextern \"C\" {{\n#endif\n\n")
                for h in generated_headers:
                    f.write(f'#include "{h}.h"\n')
                f.write("\n#ifdef __cplusplus\n}\n#endif\n\n#endif\n")
    return out_dir


def run_direct(args):
    if Image is None:
        raise SystemExit("Pillow is required for convimg.py")
    out_dir = args.output_dir or os.getcwd()
    os.makedirs(out_dir, exist_ok=True)
    spec = {"name": "palette", "max-entries": args.max_colors}
    conv = {"name": args.name or sanitize_name(args.input[0]),
            "images": args.input,
            "transparent-color-index": args.transparent_index}
    if args.transparent_index is None and any(
            a < 128 for p in args.input for _, _, _, a in load_rgba(p).getdata()):
        conv["transparent-color-index"] = 0
    ps, users = spec, [conv]
    pal, fixed = build_palette(ps, users, os.getcwd())
    for n, w, h, pixels in convert_images(conv, pal, False, fixed, os.getcwd()):
        write_sprite(out_dir, n, w, h, pixels)
    if not args.no_palette:
        write_palette(out_dir, args.palette_name, pal)
    return out_dir


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("config", nargs="?", help="convimg YAML config")
    ap.add_argument("image", nargs="*", help="images for direct mode")
    ap.add_argument("--input", nargs="+", default=[], help="input PNG files (direct mode)")
    ap.add_argument("--name", default=None)
    ap.add_argument("--output-dir", "-o", default=None)
    ap.add_argument("--palette-name", default="global_palette")
    ap.add_argument("--transparent-index", type=int, default=None)
    ap.add_argument("--max-colors", type=int, default=256)
    ap.add_argument("--no-palette", action="store_true")
    args = ap.parse_args(argv)
    if args.config and (args.config.endswith(".yaml") or args.config.endswith(".yml")):
        print(run_config(args.config, args.output_dir))
    else:
        images = ([args.config] if args.config else []) + args.image + args.input
        if not images:
            ap.error("provide a YAML config or PNG input files")
        args.input = images
        print(run_direct(args))


if __name__ == "__main__":
    main()
