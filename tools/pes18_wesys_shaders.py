#!/usr/bin/env python3
"""The shader containers inside PES 2018's WESYS blocks (Konami's own zlib wrapper: "WESYS", the packed and the unpacked
size, the stream), stored as they are in the CPKs or inside a CRILAYLA entry. tools/pes18_cpk_shaders.py and
tools/pes18_crilayla_shaders.py see neither: without this pass the match's final passes are missing and the pitch is black.

  python tools/pes18_wesys_shaders.py --game app/assets --out out/renut_shader_dump

Game data: the containers stay in out/ (never committed or distributed).
"""
import argparse
import glob
import mmap
import os
import struct
import sys
import zlib
from multiprocessing import Pool

import xxhash

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pes18_crilayla_shaders import crilayla  # noqa: E402
from renut_shader_dump import find_shader_headers  # noqa: E402


def containers(data):
    if b'\x10\x2a\x11' not in data and b'\x10\x2a\x10' not in data:
        return
    for h in find_shader_headers(data, aligned=False):
        virt, phys = struct.unpack_from('>II', data, h + 4)
        blob = data[h:h + virt + phys]
        if len(blob) == virt + phys:
            yield ('vs' if struct.unpack_from('>I', data, h)[0] & 1 else 'ps'), bytes(blob)


def wesys(data):
    pos = 0
    while True:
        i = data.find(b'WESYS', pos)
        if i < 0:
            return
        pos = i + 5
        if i + 15 > len(data) or data[i + 13] != 0x78:
            continue
        for size in struct.unpack_from('<I', data, i + 5) + struct.unpack_from('>I', data, i + 5):
            if 0 < size <= len(data) - i - 13:
                try:
                    yield zlib.decompressobj().decompress(data[i + 13:i + 13 + size])
                    break
                except zlib.error:
                    pass


def entry(job):
    path, start, end = job
    with open(path, 'rb') as f:
        f.seek(start)
        try:
            data = bytes(crilayla(f.read(end - start)))
        except (IndexError, struct.error):
            return []
    return [c for block in wesys(data) for c in containers(block)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--game', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 2) // 2))
    ap.add_argument('--packed', action='store_true', help='CRILAYLA entries too (slow)')
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    new = seen = 0

    def keep(found):
        nonlocal new, seen
        for kind, blob in found:
            out = os.path.join(a.out, '%s_%s.bin' % (kind, xxhash.xxh3_64_hexdigest(blob)))
            if os.path.exists(out):
                seen += 1
            else:
                with open(out, 'wb') as f:
                    f.write(blob)
                new += 1

    with Pool(a.jobs) as pool:
        for path in sorted(glob.glob(os.path.join(a.game, '*.cpk'))):
            blocks, jobs = 0, []
            with open(path, 'rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as data:
                for block in wesys(data):
                    blocks += 1
                    keep(containers(block))
                pos = 0
                while a.packed and (i := data.find(b'CRILAYLA', pos)) >= 0:
                    pos = i + 8
                    if i + 16 <= len(data):
                        end = i + 0x10 + struct.unpack_from('<I', data, i + 12)[0] + 0x100
                        if end <= len(data):
                            jobs.append((path, i, end))
            for found in pool.imap_unordered(entry, jobs, chunksize=8):
                keep(found)
            print('%-22s %5d WESYS blocks, %5d CRILAYLA entries' % (os.path.basename(path), blocks, len(jobs)), flush=True)
    print('pes18_wesys_shaders: %d new, %d already in %s' % (new, seen, a.out))


if __name__ == '__main__':
    main()
