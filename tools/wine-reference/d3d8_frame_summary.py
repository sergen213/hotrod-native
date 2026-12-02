#!/usr/bin/env python3
"""Summarise one frame of an `apitrace dump` (Direct3D 8) as a per-draw state table.

Usage: apitrace dump --calls=A-B trace | d3d8_frame_summary.py > frame.md
Tracks render states, texture-stage states, textures, FVF, viewport, transforms, material and lights, and prints
for every Draw* call only the state that changed since the previous draw (Markdown).
"""
import re, sys

CALL = re.compile(r'^(\d+) (IDirect3D\w+)::(\w+)\((.*)\)(?: = (.*))?$')


def args(s):
    """Top-level 'Name = value' pairs (values may contain nested braces)."""
    out, depth, cur = [], 0, ''
    for ch in s:
        if ch in '{(':
            depth += 1
        elif ch in '})':
            depth -= 1
        if ch == ',' and depth == 0:
            out.append(cur); cur = ''
        else:
            cur += ch
    if cur.strip():
        out.append(cur)
    d = {}
    for a in out:
        if ' = ' in a:
            k, v = a.split(' = ', 1)
            d[k.strip()] = v.strip()
    return d


state, last, rows = {}, {}, []
lights, n_draw = {}, 0
for line in sys.stdin:
    m = CALL.match(line.rstrip())
    if not m:
        continue
    no, iface, fn, a = int(m.group(1)), m.group(2), m.group(3), args(m.group(4))
    if fn == 'SetRenderState':
        state['RS.' + a['State'].replace('D3DRS_', '')] = a['Value']
    elif fn == 'SetTextureStageState':
        state[f"TSS{a['Stage']}.{a['Type'].replace('D3DTSS_', '')}"] = a['Value']
    elif fn == 'SetTexture':
        state[f"TEX{a['Stage']}"] = a['pTexture']
    elif fn == 'SetVertexShader':
        state['FVF'] = a['Handle'].replace('D3DFVF_', '')
    elif fn == 'SetViewport':
        state['VIEWPORT'] = a['pViewport'].replace('&', '')
    elif fn == 'SetTransform':
        state['T.' + a['State'].replace('D3DTS_', '')] = a['pMatrix'].replace('&{m = ', '').rstrip('}')
    elif fn == 'SetMaterial':
        state['MATERIAL'] = a['pMaterial'].replace('&', '')
    elif fn == 'SetLight':
        lights[a['Index']] = a['pLight'].replace('&', '')
        state[f"LIGHT{a['Index']}"] = lights[a['Index']]
    elif fn == 'LightEnable':
        state[f"LIGHTON{a['Index']}"] = a['Enable']
    elif fn == 'SetStreamSource':
        state['STREAM0'] = f"{a.get('pStreamData')} stride {a.get('Stride')}"
    elif fn == 'SetIndices':
        state['INDICES'] = a.get('pIndexData')
    elif fn == 'Clear':
        rows.append((no, 'Clear', {k: v for k, v in a.items() if k != 'this'}))
    elif fn.startswith('Draw'):
        n_draw += 1
        diff = {k: v for k, v in state.items() if last.get(k) != v}
        prim = {k: v for k, v in a.items() if k in ('PrimitiveType', 'PrimitiveCount', 'NumVertices', 'MinIndex',
                                                      'StartIndex', 'StartVertex', 'VertexStreamZeroStride')}
        rows.append((no, fn, {**prim, **diff}))
        last = dict(state)

print(f'# frame summary: {n_draw} draws\n')
for no, fn, d in rows:
    print(f'## {no} {fn}')
    for k, v in d.items():
        print(f'- {k} = {v}')
    print()
