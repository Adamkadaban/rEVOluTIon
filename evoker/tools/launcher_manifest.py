"""Generate pointer-free launcher display data using the shipped CE font."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def generate(output, source=ROOT / "apps/apps.json"):
    entries = json.loads(source.read_text())
    spacing = (ROOT / "api/font_ce_spacing.bin").read_bytes()

    def width(s):
        return sum(spacing[ord(c) - 32] for c in s)

    def label(s):
        return "".join(c if " " <= c <= "~" else "?" for c in s)

    def fit(s, limit):
        if width(s) <= limit:
            return s
        used = width("...")
        for i, c in enumerate(s):
            used += width(c)
            if used > limit:
                return s[:i] + "..."

    rows = []
    for app in entries:
        title = label(app["title"])
        scale = 2 if width(title) * 2 <= 134 else 1
        icon = bytes.fromhex(app.get("icon", "00ff81818181ff00"))[:8]
        # Description starts at x=172; reserve x=313 onward for the rail.
        rows.append((fit(title, 134 // scale), fit(label(app["desc"]), 141), scale, icon))

    header = [
        f"#define NAPPS {len(rows)}",
        "static const struct {",
        f"    char name[{1 + max((len(t) for t, _, _, _ in rows), default=0)}];",
        f"    char desc[{1 + max((len(d) for _, d, _, _ in rows), default=0)}];",
        "    u8 scale, icon[8];",
        "} apps[] = {",
    ]
    for title, desc, scale, icon in rows:
        pixels = ", ".join(map(str, icon)) or "0"
        # Escape '?' as well: C pre-C23 can translate ??/ into a backslash.
        t, d = (json.dumps(s).replace("?", r"\?") for s in (title, desc))
        header.append(f"    {{{t}, {d}, {scale}, {{{pixels}}}}},")
    if not rows:
        header.append("    {{0}, {0}, 1, {0}},")  # standard C, never indexed
    output.write_text("\n".join(header + ["};", ""]))


if __name__ == "__main__":
    build = ROOT / "evoker" / "build"
    build.mkdir(parents=True, exist_ok=True)
    generate(build / "apps_manifest.h")
