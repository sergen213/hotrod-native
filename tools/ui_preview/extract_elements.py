#!/usr/bin/env python3
"""Extract cpMenu element registrations from the Ghidra dump of HotRod.exe.

Reads analysis/decomp/HotRod/{decomp*.c,strings.tsv}; writes analysis/ui/elements.json:
{ "<func addr>": [ {"call": "rollover|static|popup", "image": path, "args": [...]}, ... ] }
call kinds (see docs/re/ui.md):
  FUN_00430bf0(this, img, rid, pickKey, var, value, blend)  -> rollover
  FUN_00430620(this, img, rid, var, value, blend)           -> static (conditional overlay)
  FUN_00430890(this, img, flagPtr, kind, x, y)              -> popup
"""
import json, re, sys, pathlib
root = pathlib.Path(__file__).resolve().parents[2]
d = root / 'analysis/decomp/HotRod'
strings = {}
for line in open(d / 'strings.tsv', encoding='utf-8', errors='replace'):
    p = line.rstrip('\n').split('\t')
    if len(p) >= 2:
        strings[p[0].lower()] = p[1][1:-1].replace('\\\\', '\\')
kinds = {'FUN_00430bf0': 'rollover', 'FUN_00430620': 'static', 'FUN_00430890': 'popup'}
out, cur = {}, None
call = re.compile(r'(FUN_00430bf0|FUN_00430620|FUN_00430890)\(([^;]*)\);', re.S)
src = ''.join(open(f, encoding='utf-8', errors='replace').read() for f in sorted(d.glob('decomp*.c')))
for chunk in re.split(r'\n// ===== ', src)[1:]:
    addr = chunk[:8]
    for m in call.finditer(chunk):
        args = [a.strip() for a in re.sub(r'\s+', ' ', m.group(2)).split(',')]
        img = args[1]
        sm = re.search(r'_([0-9a-f]{8})$', img)
        img = strings.get(sm.group(1), img) if sm else img
        out.setdefault(addr, []).append({'call': kinds[m.group(1)], 'image': img, 'args': args[2:]})
(root / 'analysis/ui').mkdir(parents=True, exist_ok=True)
json.dump(out, open(root / 'analysis/ui/elements.json', 'w'), indent=1)
print(sum(len(v) for v in out.values()), 'calls in', len(out), 'functions')
