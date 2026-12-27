#!/usr/bin/env python3
"""PES18-NX (2026-12-18): diff two guest memory dumps (pes18_diag_mem_dump: blocks of u32 address, u32 length, bytes;
the guest's big-endian words as they are) for the eight-player work: what changes when one controller moves from the
HOME side to the AWAY side on the paused match's Select Sides screen.

Lists the changed 32-bit words, grouped into runs, the runs with few changes first (a side record is a handful of
words; animation and UI state change in bulk), each word's before and after value; small integers (side flags,
controller and team indices) are marked.

  python tools/pes18_dump_diff.py A.bin B.bin [--max-run-words 16] [--limit 200]
"""
import argparse
import struct
import sys

import numpy as np


def load(path):
    blocks = {}
    with open(path, 'rb') as f:
        while True:
            hdr = f.read(8)
            if len(hdr) < 8:
                break
            addr, length = struct.unpack('<II', hdr)
            blocks[addr] = np.frombuffer(f.read(length), dtype='>u4')
    return blocks


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('a')
    ap.add_argument('b')
    ap.add_argument('--max-run-words', type=int, default=16)
    ap.add_argument('--gap', type=int, default=64, help='bytes between changed words that still join one run')
    ap.add_argument('--limit', type=int, default=200)
    ap.add_argument('--back', help='a third dump taken after the change was undone: only words that went A -> B -> A')
    a = ap.parse_args()
    A, B = load(a.a), load(a.b)
    C = load(a.back) if a.back else None
    runs = []
    total = 0
    for addr in sorted(set(A) & set(B)):
        x, y = A[addr], B[addr]
        n = min(len(x), len(y))
        changed = x[:n] != y[:n]
        if C is not None:
            z = C.get(addr)
            if z is None:
                continue
            n = min(n, len(z))
            changed = changed[:n] & (z[:n] == x[:n])
        idx = np.nonzero(changed)[0]
        total += len(idx)
        if not len(idx):
            continue
        start = prev = idx[0]
        for i in list(idx[1:]) + [None]:
            if i is not None and (i - prev) * 4 <= a.gap:
                prev = i
                continue
            words = [j for j in idx[(idx >= start) & (idx <= prev)]]
            runs.append((addr + start * 4, addr + prev * 4 + 4, [(addr + j * 4, int(x[j]), int(y[j])) for j in words]))
            if i is not None:
                start = prev = i
    small = [r for r in runs if len(r[2]) <= a.max_run_words]
    print(f'{total} words differ in {len(runs)} runs; {len(small)} runs of {a.max_run_words} words or fewer')
    def score(r):
        # Runs whose words are small integers on both sides come first.
        return -sum(1 for _, u, v in r[2] if u < 64 and v < 64)
    for lo, hi, words in sorted(small, key=score)[: a.limit]:
        marks = ' '.join(f'{w:08X}:{u:X}->{v:X}{"*" if u < 64 and v < 64 else ""}' for w, u, v in words[:8])
        print(f'{lo:08X}-{hi:08X} ({len(words)}) {marks}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
