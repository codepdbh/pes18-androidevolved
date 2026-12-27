#!/usr/bin/env python3
"""PES18-NX (2026-12-19): registers and scratch of deko3d shaders (uam's DkshProgramHeader: num_gprs,
per_warp_scratch_sz), to flag register spilling (scratch above 0) and low occupancy (many registers) before the
optimisation phase.

  python tools/pes18_dksh_regs.py out/deko3d_shaders/dksh [--names D4E4AE8D,FC22A4F1] [--cache FILE.bin] [--top 25]

A folder: every *.dksh in it (named <stage>_<hash>...). --cache: a DKSH cache (deko3d_shaders.bin, BDKC versions 1/2;
zstd frames unpacked with tools/deko3d_variant_cache.py's reader), each entry ranked the same way.
Occupancy on the Tegra X1 (Maxwell, 64K registers, 2048 threads an SM): warps = min(64, 65536 // (32 * regs rounded
up to 8)); the table gives the fraction of 64.
"""
import argparse
import glob
import os
import struct
import sys

PROGRAM_TYPES = {0: 'vs', 1: 'ps', 2: 'gs', 3: 'tcs', 4: 'tes', 5: 'cs'}


def parse(blob):
    """(type, num_gprs, per_warp_scratch_sz, early_fragment_tests or None) of a DKSH's first program, or None."""
    if len(blob) < 24 or blob[:4] != b'DKSH':
        return None
    header_sz, control_sz, code_sz, programs_off, num_programs = struct.unpack_from('<5I', blob, 4)
    if not num_programs or programs_off + 24 > len(blob):
        return None
    ptype, entry, gprs, cb1_off, cb1_sz, scratch = struct.unpack_from('<6I', blob, programs_off)
    early = blob[programs_off + 24 + 1] if ptype == 1 and programs_off + 26 <= len(blob) else None
    return ptype, gprs, scratch, early


def occupancy(gprs):
    regs = max(8, (gprs + 7) // 8 * 8)
    return min(64, 65536 // (32 * regs)) / 64.0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('folder', nargs='?')
    ap.add_argument('--names', default='')
    ap.add_argument('--cache')
    ap.add_argument('--top', type=int, default=25)
    a = ap.parse_args()
    rows = []
    if a.folder:
        for path in glob.glob(os.path.join(a.folder, '*.dksh')):
            r = parse(open(path, 'rb').read())
            if r:
                rows.append((os.path.basename(path), *r))
    if a.cache:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        from deko3d_variant_cache import read_cache  # noqa: E402
        for key, body in read_cache(a.cache).items():
            r = parse(body)
            if r:
                rows.append(('%016X' % key, *r))
    names = [n.strip().upper() for n in a.names.split(',') if n.strip()]
    if names:
        print('== named shaders')
        for name, t, g, s, e in sorted(rows):
            if any(n in name.upper() for n in names):
                print('%-44s %-3s gprs %3d  occupancy %3.0f %%  scratch %5d%s' % (
                    name, PROGRAM_TYPES.get(t, t), g, 100 * occupancy(g), s,
                    '' if e is None else '  early_fragment_tests %d' % e))
    print('== %d programs; scratch above 0 (spilling): %d; 64+ registers: %d' % (
        len(rows), sum(1 for r in rows if r[3] > 0), sum(1 for r in rows if r[2] >= 64)))
    print('== the most registers')
    for name, t, g, s, e in sorted(rows, key=lambda r: (-r[2], -r[3]))[:a.top]:
        print('%-44s %-3s gprs %3d  occupancy %3.0f %%  scratch %5d' % (name, PROGRAM_TYPES.get(t, t), g,
                                                                        100 * occupancy(g), s))
    spill = [r for r in rows if r[3] > 0]
    if spill:
        print('== scratch (spilling)')
        for name, t, g, s, e in sorted(spill, key=lambda r: -r[3])[:a.top]:
            print('%-44s %-3s gprs %3d  scratch %5d' % (name, PROGRAM_TYPES.get(t, t), g, s))
    return 0


if __name__ == '__main__':
    sys.exit(main())
