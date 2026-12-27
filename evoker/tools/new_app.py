#!/usr/bin/env python3
"""Scaffold a new EVOKER app.

Usage:
    python3 evoker/tools/new_app.py <name> <TITLE> <description> [icon.png]

  name         lowercase file/C name, e.g. "mytool" -> apps/mytool/mytool.c
  TITLE        launcher title (1..12 printable ASCII chars)
  description  launcher description (<=32 printable ASCII chars)
  icon.png     optional 16x16 icon; you can add apps/<name>/icon.png later

The script appends the app to apps/apps.json and creates apps/<name>/<name>.c from
api/template/app_template.c. Run evoker/tools/build_all.py --apps <name> to rebuild
the installer package.
"""
import json, re, shutil, sys
from pathlib import Path

import icons

ROOT = Path(__file__).resolve().parents[2]

def main():
    if len(sys.argv) not in (4, 5):
        print(__doc__)
        return 1
    name, title, desc = sys.argv[1], sys.argv[2], sys.argv[3]
    icon = Path(sys.argv[4]) if len(sys.argv) > 4 else None
    if not re.fullmatch(r'[a-z][a-z0-9]{0,7}', name):
        print('name must be lowercase letters and digits, starting with a letter (max 8)')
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
    try:
        icons.load(icon)
    except ValueError as exc:
        print(exc)
        return 1
    manifest_path = ROOT / 'apps/apps.json'
    manifest = json.loads(manifest_path.read_text())
    if any(a['name'] == name for a in manifest):
        print(f'app {name!r} already exists in apps/apps.json')
        return 1
    if len(manifest) >= 32:
        print('maximum of 32 apps reached')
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
    if icon:
        shutil.copyfile(icon, src_path.with_name('icon.png'))
    manifest.append({'name': name, 'title': title, 'desc': desc})
    manifest_path.write_text('[\n' + ',\n'.join('  ' + json.dumps(a) for a in manifest) + '\n]\n')
    print(f'created {src_path}')
    print(f'added {name!r} to apps/apps.json')
    print(f'Next: edit the app, then rebuild with python3 evoker/tools/build_all.py --apps {name}')
    return 0

if __name__ == '__main__':
    raise SystemExit(main())
