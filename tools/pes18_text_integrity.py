#!/usr/bin/env python3
"""PES18-NX (2026-12-12): the generated text files a build compiles (app/generated, the build folders' generated shader
includes and sources), checked for binary content. On D: files were found holding old data of other files at 4 KiB-
aligned offsets (a 128 KiB block of renut_recomp.33.cpp, a whole shader include, object files and PNGs sharing one
stale block): writes that never reached the disk (the project moved to C: for it). A text file with control or
non-UTF-8 bytes is listed, with the offset of the first bad byte, rounded down to 4 KiB. Exit 1 when any is found.

  python tools/pes18_text_integrity.py [folders...]   (default: app/generated, app/out/*/generated-shaders)
"""
import glob
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXT = ('.cpp', '.h', '.hpp', '.inc', '.c', '.toml', '.txt', '.cmake', '.glsl', '.hlsl')
BAD = set(range(0, 9)) | {11, 12} | set(range(14, 32)) | {127}


def bad_offset(data):
    for i, b in enumerate(data):
        if b in BAD:
            return i
    try:
        data.decode('utf-8')
    except UnicodeDecodeError as e:
        return e.start
    return -1


def main():
    roots = sys.argv[1:] or [os.path.join(ROOT, 'app', 'generated')] + glob.glob(
        os.path.join(ROOT, 'app', 'out', '*', 'generated-shaders'))
    checked = found = 0
    for r in roots:
        for dp, _, fn in os.walk(r):
            for f in fn:
                if not f.endswith(EXT):
                    continue
                p = os.path.join(dp, f)
                with open(p, 'rb') as fh:
                    d = fh.read()
                checked += 1
                at = bad_offset(d)
                if at >= 0:
                    found += 1
                    print('DAMAGED %s: binary from byte %d (block 0x%X)' % (p, at, at & ~0xFFF))
    print('pes18_text_integrity: %d text files, %d damaged' % (checked, found))
    sys.exit(1 if found else 0)


if __name__ == '__main__':
    main()
