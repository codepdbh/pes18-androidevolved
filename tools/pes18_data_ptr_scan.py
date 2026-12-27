#!/usr/bin/env python3
"""PES18-NX (2026-12-11): code addresses stored in data that no function starts at, right after an unconditional
terminator (b, blr, bctr): entries the code generator merged into the function before them (a vtable or callback
table entry right after a tail branch). tools/pointer_fixpoint.py looks only in unclaimed gaps and
tools/built_ptr_scan.py only at addresses built in code, so neither sees these; PES 2018's second PC run stopped at
one (0x83370C30, stored at 0x83D5F3B8).

Also taken (2026-12-11, PES 2018's third PC run stopped at 0x8334B4C8, stored at 0x83D5DACC): an address right after
a call to a function that does not return (--noreturn: the C++ runtime's throws and the game's assert), and an address
whose two neighbouring data words both hold function starts (a table entry, whatever precedes it).

A candidate's first words must decode as instructions (up to its first terminator): data blocks inside the code range
(PES 2018's 0x83D0C1FC ... 0x83D0D00C, words like 0x010100CF) are left out. Check every hit by hand before
registering it in app/overrides.toml.

  python tools/pes18_data_ptr_scan.py [--image out/renut_image.bin] [--gen app/generated] [--code 82410000:83D0D434]
"""
import argparse, collections, glob, os, re, struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INVALID_OPCODES = (0, 1, 2, 5, 6, 9, 22, 56, 57, 60, 61)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--image', default=os.path.join(ROOT, 'out', 'renut_image.bin'))
    ap.add_argument('--gen', default=os.path.join(ROOT, 'app', 'generated'))
    ap.add_argument('--code', default='82410000:83D0D434')
    ap.add_argument('--base', default='82000000')
    ap.add_argument('--noreturn', default='83298178,83298140,832D45C8,83364460',
                    help='functions that never return (PES 2018: the C++ runtime throws, an assert)')
    a = ap.parse_args()
    B = int(a.base, 16)
    lo, hi = (int(x, 16) for x in a.code.split(':'))
    img = open(a.image, 'rb').read()
    init = glob.glob(os.path.join(a.gen, '*_init.cpp'))[0]
    starts = set(int(x, 16) for x in re.findall(r'\{ 0x([0-9A-F]{8}), sub_', open(init).read()))
    word = lambda x: struct.unpack_from('>I', img, x - B)[0]
    term = lambda x: (x >> 26 == 18 and not x & 1) or x in (0x4E800020, 0x4E800420)

    def plausible(v):
        for k in range(3):
            x = word(v + 4 * k)
            if x >> 26 in INVALID_OPCODES:
                return False
            if term(x):
                return True
        return True

    noret = set(int(x, 16) for x in a.noreturn.split(',') if x)

    def bl_target(x_at):
        x = word(x_at)
        if x >> 26 != 18 or not x & 1:
            return None
        off = x & 0x3FFFFFC
        if off & 0x2000000:
            off -= 0x4000000
        return (x_at + off) & 0xFFFFFFFF

    def entry_like(v, o):
        if term(word(v - 4)) or bl_target(v - 4) in noret:
            return True
        prev_w = struct.unpack_from('>I', img, o - 4)[0] if o >= 4 else 0
        next_w = struct.unpack_from('>I', img, o + 4)[0] if o + 8 <= len(img) else 0
        return prev_w in starts and next_w in starts

    hits = collections.defaultdict(list)
    for o in range(0, len(img) - 4, 4):
        at = B + o
        if lo <= at < hi:
            continue
        v = struct.unpack_from('>I', img, o)[0]
        if lo <= v < hi and not v & 3 and v not in starts and entry_like(v, o) and plausible(v):
            hits[v].append(at)
    for v in sorted(hits):
        print('0x%08X stored at %s' % (v, ' '.join('0x%08X' % x for x in hits[v][:4])))
    print('%d candidates' % len(hits))


if __name__ == '__main__':
    main()
