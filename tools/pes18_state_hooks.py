#!/usr/bin/env python3
"""PES18-NX (2026-12-11): Renut's render and sampler state hooks at PES 2018's addresses, by table index.

The XDK's Direct3D keeps a render state table and a sampler state table: records of {getter, setter, default}, 12
bytes each, copied into the device by D3D_InitializeApiState (tools/renut_state_tables.py's method; feedingfrenzy2-nx's
"found by Peggle 1's defaults at stride 12"). The base's state hooks name their state by its table index
(SetRenderStateHook<N>, GetSamplerStateHook<N>, and the comment "render state N setter"), so each moves to the record
at that index in this game's table. PES 2018 (XDK 2.0.21256): the render table at 0x83DA3118 (101 records; indexes
0-9 the shared stub 0x83B1E110 / 0x83C365B8, as at 2.0.5632), the sampler table at 0x83DA35D8 (20 records), found by
out/find_state_tables.py (getter and setter both function starts inside the Direct3D library, 0x823C0000-0x82460000).

  python tools/pes18_state_hooks.py [--check] [--image out/renut_image.bin]

Rewrites app/src/renut_engine/gpu/d3d/hooks/state.cpp's state hook lines (idempotent: the Katamari address is kept in
the line's "katamari sub_X" note), and prints each state with its default, for a check against the state names.
"""
import argparse
import os
import re
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STATE = os.path.join(ROOT, 'app', 'src', 'renut_engine', 'gpu', 'd3d', 'hooks', 'state.cpp')
BASE = 0x82000000
RENDER, RENDER_N = 0x83DA3118, 101
SAMPLER, SAMPLER_N = 0x83DA35D8, 20

LINE = re.compile(r'^BANJO_RENUT_HOOK\(sub_([0-9A-F]{8}), (Set|Get)(Render|Sampler)StateHook<(\d+)>\);(.*)$')


def table(img, addr, n):
    w = struct.unpack_from('>%dI' % (3 * n), img, addr - BASE)
    return [(w[3 * i], w[3 * i + 1], w[3 * i + 2]) for i in range(n)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--image', default=os.path.join(ROOT, 'out', 'renut_image.bin'))
    ap.add_argument('--check', action='store_true', help='print the changes only')
    a = ap.parse_args()
    img = open(a.image, 'rb').read()
    tabs = {'Render': table(img, RENDER, RENDER_N), 'Sampler': table(img, SAMPLER, SAMPLER_N)}
    out, changed = [], 0
    for line in open(STATE, encoding='utf-8').read().split('\n'):
        m = LINE.match(line)
        if not m:
            out.append(line)
            continue
        addr, kind, which, idx, rest = m.group(1), m.group(2), m.group(3), int(m.group(4)), m.group(5)
        get, sett, default = tabs[which][idx]
        new = get if kind == 'Get' else sett
        note = re.search(r'katamari sub_([0-9A-F]{8})', rest)
        kat = note.group(1) if note else addr
        if not note:
            rest += '  // PES18-NX: katamari sub_%s; %s state %d %s from the table at 0x%08X (default 0x%08X)' % (
                kat, which.lower(), idx, 'getter' if kind == 'Get' else 'setter',
                RENDER if which == 'Render' else SAMPLER, default)
        nl = 'BANJO_RENUT_HOOK(sub_%08X, %sStateHook<%d>);%s' % (new, kind + which, idx, rest)
        if nl != line:
            changed += 1
            if a.check:
                print('%s %s %d: sub_%s -> sub_%08X (default 0x%08X)' % (kind, which, idx, addr, new, default))
        out.append(nl)
    if not a.check:
        open(STATE, 'w', encoding='utf-8', newline='\n').write('\n'.join(out))
    print('pes18_state_hooks: %d hook lines %s' % (changed, 'would change' if a.check else 'changed'))


if __name__ == '__main__':
    main()
