#!/usr/bin/env python3
"""PES18-NX (2026-12-12): the shader containers inside CRILAYLA-compressed entries of PES 2018's CPKs (dt15_x36.cpk
holds 9,973 such entries next to its 469 stored ones: tools/pes18_cpk_shaders.py). Each entry is decompressed (CRI's
CRILAYLA: a 0x100-byte stored prefix after the compressed stream, and a bit stream read backwards from the end, a
literal or a back reference with a variable-length size) and scanned with tools/renut_shader_dump.py's container
check. Writes <out>/{vs,ps}_<xxh3_64>.bin; already present names are left alone.

  python tools/pes18_crilayla_shaders.py --game app/assets --out out/renut_shader_dump [--files dt15_x36.cpk]

Game data: the containers stay in out/ (never committed or distributed).
"""
import argparse
import os
import struct
import sys

import xxhash

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from renut_shader_dump import find_shader_headers  # noqa: E402


def crilayla(src):
    """Decompress one CRILAYLA blob (src starts at the magic and runs to the end of its 0x100-byte prefix)."""
    size, header_off = struct.unpack_from('<II', src, 8)
    out = bytearray(size + 0x100)
    out[0:0x100] = src[header_off + 0x10:header_off + 0x10 + 0x100]
    pos = len(src) - 0x100 - 1
    pool = 0
    left = 0
    end = 0x100 + size - 1
    done = 0

    def bits(n):
        nonlocal pos, pool, left
        v = 0
        while n:
            if left == 0:
                pool = src[pos]
                pos -= 1
                left = 8
            take = min(left, n)
            v = (v << take) | ((pool >> (left - take)) & ((1 << take) - 1))
            left -= take
            n -= take
        return v

    while done < size:
        if bits(1):
            ref = end - done + bits(13) + 3
            length = 3
            for width in (2, 3, 5, 8):
                level = bits(width)
                length += level
                if level != (1 << width) - 1:
                    break
            else:
                while True:
                    level = bits(8)
                    length += level
                    if level != 255:
                        break
            for _ in range(length):
                out[end - done] = out[ref]
                ref -= 1
                done += 1
        else:
            out[end - done] = bits(8)
            done += 1
    return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--game', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--files', nargs='*', default=['dt15_x36.cpk'])
    a = ap.parse_args()
    found = new = bad = entries = 0
    for name in a.files:
        data = open(os.path.join(a.game, name), 'rb').read()
        at = data.find(b'CRILAYLA')
        while at >= 0:
            entries += 1
            try:
                size, header_off = struct.unpack_from('<II', data, at + 8)
                blob = data[at:at + 0x10 + header_off + 0x100]
                plain = crilayla(blob)
            except (IndexError, struct.error):
                bad += 1
                at = data.find(b'CRILAYLA', at + 8)
                continue
            for h in find_shader_headers(plain, aligned=False):
                virt, phys = struct.unpack_from('>II', plain, h + 4)
                c = plain[h:h + virt + phys]
                if len(c) != virt + phys:
                    continue
                kind = 'vs' if struct.unpack_from('>I', plain, h)[0] & 1 else 'ps'
                path = os.path.join(a.out, '%s_%s.bin' % (kind, xxhash.xxh3_64_hexdigest(c)))
                found += 1
                if not os.path.exists(path):
                    open(path, 'wb').write(c)
                    new += 1
            at = data.find(b'CRILAYLA', at + 8)
        print('%s: %d CRILAYLA entries, %d not decodable, %d containers (%d new)' % (name, entries, bad, found, new))


if __name__ == '__main__':
    main()
