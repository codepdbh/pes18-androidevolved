#!/usr/bin/env python3
"""PES18-NX (2026-12-12): the shader containers (0x102A11xx, tools/renut_shader_dump.py's check) stored in PES 2018's
CPK archives and nxeart, written as <out>/{vs,ps}_<xxh3_64>.bin (the names Renut looks shaders up by). The porting
prompt's step 3: Renut skips every draw whose shader the build lacks, so the build needs all of them, not only the
ones a run happened to capture. Reads the files in 64 MB windows with an overlap; counts CRILAYLA-compressed entries
(their containers are not visible to a raw scan; listed so a decompressing pass can follow if any hold shaders).

  python tools/pes18_cpk_shaders.py --game app/assets --out out/renut_shader_dump

Game data: the containers stay in out/ on this PC (never committed or distributed).
"""
import argparse
import glob
import os
import struct
import sys

import xxhash

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from renut_shader_dump import find_shader_headers  # noqa: E402

WINDOW = 64 << 20
OVERLAP = 2 << 20


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--game', required=True)
    ap.add_argument('--out', required=True)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    files = sorted(glob.glob(os.path.join(a.game, '*.cpk'))) + [os.path.join(a.game, 'nxeart')]
    total_new, total_seen = 0, 0
    seen = set()
    for path in files:
        if not os.path.exists(path):
            continue
        size = os.path.getsize(path)
        n_new = n_seen = layla = 0
        with open(path, 'rb') as f:
            pos = 0
            while pos < size:
                f.seek(pos)
                data = f.read(WINDOW + OVERLAP)
                layla += data[:WINDOW].count(b'CRILAYLA')
                for h in find_shader_headers(data, aligned=False):
                    if h >= WINDOW and pos + WINDOW < size:
                        continue  # the next window has it whole
                    virt, phys = struct.unpack_from('>II', data, h + 4)
                    blob = data[h:h + virt + phys]
                    if len(blob) != virt + phys:
                        continue
                    kind = 'vs' if struct.unpack_from('>I', data, h)[0] & 1 else 'ps'
                    name = '%s_%s.bin' % (kind, xxhash.xxh3_64_hexdigest(blob))
                    if name in seen:
                        continue
                    seen.add(name)
                    out = os.path.join(a.out, name)
                    if os.path.exists(out):
                        n_seen += 1
                    else:
                        open(out, 'wb').write(blob)
                        n_new += 1
                pos += WINDOW
        total_new += n_new
        total_seen += n_seen
        print('%-22s %6.1f MB: %5d new containers, %4d already there, %6d CRILAYLA entries' % (
            os.path.basename(path), size / 1048576, n_new, n_seen, layla))
    print('pes18_cpk_shaders: %d new, %d already in %s' % (total_new, total_seen, a.out))


if __name__ == '__main__':
    main()
