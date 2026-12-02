#!/usr/bin/env python3
"""Offline menu compositor: verifies decoded REF/HIT placement without the engine.

For every screen: background + every rollover/static element of its init function drawn at
REF[rid].(x0,y0) (see docs/re/ui.md), plus a debug view with REF rects (green, labelled rid)
and HIT rects (red, labelled pick key). Writes analysis/ui_preview/<screen>_{all,refs}.png and
prints, per element, whether the image size equals the REF rect size.

Needs: _orig/rod (resource.rod unzipped), analysis/ui/elements.json (extract_elements.py), PIL.
"""
import json, pathlib, struct, sys
from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parents[2]
ROD = ROOT / '_orig/rod'
OUT = ROOT / 'analysis/ui_preview'

# screen id -> (name, init function (vtable slot 6), background, ref/hit basename)
SCREENS = {
    0x00: ('main', '00440940', 'menu/main/main_background.jpg', 'menu/main/main'),
    0x01: ('options', '00446120', 'menu/options/options_background.jpg', 'menu/options/options'),
    0x02: ('controls', '00436600', 'menu/controller/controls_background.jpg', 'menu/controller/controls'),
    0x03: ('display', '00439470', 'menu/display/display_background.jpg', 'menu/display/display'),
    0x04: ('sound', '00451fb0', 'menu/sound/sound_background.jpg', 'menu/sound/sound'),
    0x05: ('stats', '00452eb0', 'menu/stats/stats_background.jpg', 'menu/stats/stats'),
    0x06: ('quickstats', '00453a40', 'menu/quick stats/quickstats_background.jpg', 'menu/quick stats/quickstats'),
    0x07: ('credits', '004387e0', 'menu/credits/credits_background.jpg', 'menu/credits/credits'),
    0x09: ('map', '00441c10', 'menu/map/map_background.jpg', 'menu/map/map'),
    0x0a: ('profile', '0044d090', 'menu/profile/profile_background.jpg', 'menu/profile/profile'),
    0x0b: ('racers', '004548b0', 'menu/racers/racers_background.jpg', 'menu/racers/racers'),
    0x0c: ('garage', '0043df80', 'menu/garage/garage_background.jpg', 'menu/garage/garage'),
    0x0d: ('lastminute', '0043ffb0', 'menu/lastminute/lastmin_background.jpg', 'menu/lastminute/lastmin'),
    0x0e: ('dragstrip', '0043a550', 'menu/dragstrip/dragstrip_background.jpg', 'menu/dragstrip/dragstrip'),
    0x0f: ('calendar', '00434b20', 'menu/calendar/calendar_background.jpg', 'menu/calendar/calendar'),
    0x10: ('paintshop', '00447bf0', 'menu/paintshop/paint_background.jpg', 'menu/paintshop/paint'),
    0x11: ('partstore', '0044a090', 'menu/partstore/parts_background.jpg', 'menu/partstore/parts'),
    0x12: ('shopper_cars', '0044df80', 'menu/shopper_cars/shopper_cars_background.jpg', 'menu/shopper_cars/shopper_cars'),
    0x13: ('shopper_parts', '0044f3e0', 'menu/shopper_parts/shopper_parts_background.jpg', 'menu/shopper_parts/shopper_parts'),
    0x14: ('shopper_events', '00450630', 'menu/shopper_events/shopper_events_background.jpg', 'menu/shopper_events/shopper_events'),
    0x15: ('shopper_hr', '00451360', 'menu/shopper_hr/shopper_hr_background.jpg', 'menu/shopper_hr/shopper_hr'),
    0x16: ('multiset_host', '00445c00', 'menu/multiset/multiset_background.jpg', 'menu/multiset/multiset_host'),
    0x17: ('multiset_internet', '00445c00', 'menu/multiset/multiset_background.jpg', 'menu/multiset/multiset_internet'),
    0x18: ('multiset_network', '00445c00', 'menu/multiset/multiset_background.jpg', 'menu/multiset/multiset_network'),
    0x19: ('multilobby', '004442d0', 'menu/multiplayer lobby/multilobby_background.jpg', 'menu/multiplayer lobby/multilobby'),
    0x1d: ('career', '00459f40', 'menu/career/career_background.jpg', 'menu/career/career'),
    0x1e: ('magazine', '00438620', None, 'menu/magazine/magazine'),
    0x1f: ('hiscores', '0043f6c0', 'menu/hiscores/best_times_background.jpg', 'menu/hiscores/best_times'),
    0x20: ('splash', None, 'menu/splash/splash.jpg', 'menu/splash/splash'),
}

_index = None
def find(rel):
    """Case-insensitive lookup inside _orig/rod (the game ran on a case-insensitive FS)."""
    global _index
    if _index is None:
        _index = {str(p.relative_to(ROD)).lower(): p for p in ROD.rglob('*') if p.is_file()}
    return _index.get(rel.replace('\\', '/').lower())

def rects(path):
    d = path.read_bytes()
    return [struct.unpack_from('<4I4B', d, i) for i in range(0, len(d) - len(d) % 20, 20)]

def as_int(s):
    try:
        return int(s, 0)
    except ValueError:
        return None

def main():
    OUT.mkdir(parents=True, exist_ok=True)
    elems = json.loads((ROOT / 'analysis/ui/elements.json').read_text())
    bad = 0
    for sid, (name, fn, bg, base) in SCREENS.items():
        refp, hitp = find(base + '_ref.REF'), find(base + '_hit.HIT')
        refs = rects(refp) if refp else []
        hits = rects(hitp) if hitp else []
        bgp = find(bg) if bg else None
        canvas = Image.open(bgp).convert('RGB') if bgp else Image.new('RGB', (800, 600), (40, 40, 40))
        dbg = canvas.copy()
        for e in elems.get(fn, []) if fn else []:
            if e['call'] == 'popup':
                continue
            # statics with optVar 0 are drawn manually by screen code at their own coordinates
            if e['call'] == 'static' and as_int(e['args'][1]) == 0:
                continue
            rid = as_int(e['args'][0])
            img = find(e['image'])
            if rid is None or img is None or rid >= len(refs):
                print(f'{name}: skip {e["image"]} rid={e["args"][0]} (non-literal or missing)')
                continue
            x0, y0, x1, y1 = refs[rid][:4]
            im = Image.open(img).convert('RGBA')
            ok = im.size == (x1 - x0 + 1, y1 - y0 + 1)
            bad += not ok
            if not ok:
                print(f'{name}: SIZE {e["image"]} {im.size} vs ref[{rid}] {(x1 - x0 + 1, y1 - y0 + 1)}')
            canvas.paste(im, (x0, y0), im)
        dr = ImageDraw.Draw(dbg)
        for i, r in enumerate(refs):
            dr.rectangle(r[:4], outline=(0, 255, 0))
            dr.text((r[0] + 2, r[1] + 1), str(i), fill=(0, 255, 0))
        for r in hits:
            dr.rectangle(r[:4], outline=(255, 0, 0))
            dr.text((r[2] - 22, r[3] - 11), f'{r[6]:02x}', fill=(255, 0, 0))
        canvas.save(OUT / f'{sid:02x}_{name}_all.png')
        dbg.save(OUT / f'{sid:02x}_{name}_refs.png')
    print('size mismatches:', bad)
    return 0

if __name__ == '__main__':
    sys.exit(main())
