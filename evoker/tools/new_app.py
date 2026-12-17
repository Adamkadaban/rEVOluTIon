#!/usr/bin/env python3
"""Scaffold a new EVOKER app.

Usage:
    python3 evoker/tools/new_app.py <name> <TITLE> <description> [icon_hex]

  name         lowercase file/C name, e.g. "mytool" -> apps/mytool/mytool.c
  TITLE        launcher title (1..12 printable ASCII chars)
  description  launcher description (<=32 printable ASCII chars)
  icon_hex     optional 8x8 1bpp icon as 16 hex digits (row-major, MSB first)

The script appends the app to apps/apps.json and creates apps/<name>/<name>.c from
api/template/app_template.c. Run evoker/tools/build_all.py --apps <name> to rebuild
the installer package.
"""
import json, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

def main():
    if len(sys.argv) not in (4, 5):
        print(__doc__)
        return 1
    name, title, desc = sys.argv[1], sys.argv[2], sys.argv[3]
    icon = sys.argv[4] if len(sys.argv) > 4 else "00ff81818181ff00"
    if not re.fullmatch(r'[a-z][a-z0-9_]{0,15}', name):
        print('name must be lowercase letters/digits/underscore, starting with a letter (max 16)')
        return 1
    if name in {'launcher', 'resident', 'resident_core', 'stub', 'alloc_payload'}:
        print(f'{name!r} is reserved for build outputs')
        return 1
    if not title.strip() or len(title) > 12:
        print('title must contain visible text (max 12 characters)')
        return 1
    if len(desc) > 32:
        print('description too long (max 32 characters)')
        return 1
    if any(not ' ' <= c <= '~' for c in title + desc):
        print('use printable ASCII characters for the display font')
        return 1
    if not re.fullmatch(r'[0-9a-fA-F]{16}', icon):
        print('icon must be 16 hex digits (8 bytes)')
        return 1
    manifest_path = ROOT / 'apps/apps.json'
    manifest = json.loads(manifest_path.read_text())
    if any(a['name'] == name for a in manifest):
        print(f'app {name!r} already exists in apps/apps.json')
        return 1
    if len(manifest) >= 16:
        print('maximum of 16 apps reached')
        return 1
    src_path = ROOT / 'apps' / name / f'{name}.c'
    if src_path.exists():
        print(f'{src_path} already exists')
        return 1
    template = (ROOT / 'api/template/app_template.c').read_text()
    labels = {'"MY APP"': title, '"Short description"': desc}
    template = re.sub(r'"MY APP"|"Short description"',
                      lambda m: json.dumps(labels[m[0]]).replace('?', r'\?'), template)
    src_path.parent.mkdir(parents=True, exist_ok=True)
    src_path.write_text(template)
    manifest.append({'name': name, 'title': title, 'desc': desc, 'icon': icon.lower()})
    manifest_path.write_text('[\n' + ',\n'.join('  ' + json.dumps(a) for a in manifest) + '\n]\n')
    print(f'created {src_path}')
    print(f'added {name!r} to apps/apps.json')
    print(f'Next: edit the app, then rebuild with python3 evoker/tools/build_all.py --apps {name}')
    return 0

if __name__ == '__main__':
    raise SystemExit(main())
