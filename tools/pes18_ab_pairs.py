#!/usr/bin/env python3
"""PES18-NX (2026-12-12): a console log's in-run A/B ("[renut A/B] ... (target N, ...): on X fps, render thread R ms a
frame, GPU G ms a frame ... off ...") per target: the pairs from --from (HH:MM:SS, the bench's start: the kick-off
wait), each pair's GPU difference (off - on: positive when the target saves GPU time), their mean, spread and range,
and the render thread's. The control (target 1) shows the bench's noise; a target's mean must stand well outside it.

  python tools/pes18_ab_pairs.py LOG [--from 22:38:00] [--min-gpu 20]
--min-gpu drops pairs with a half below it (a pair caught outside the bench: menus, the intro).
"""
import argparse
import collections
import re
import statistics as st

PAT = re.compile(r'^\[[0-9-]+ ([0-9:]+)\.[0-9]+\].*\(target (\d+),.*?on ([\d.]+) fps, render thread ([\d.]+) ms a frame, '
                 r'GPU ([\d.]+) ms.*?off ([\d.]+) fps, render thread ([\d.]+) ms a frame, GPU ([\d.]+) ms')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('log')
    ap.add_argument('--from', dest='start', default='')
    ap.add_argument('--min-gpu', type=float, default=0.0)
    a = ap.parse_args()
    pairs = collections.defaultdict(list)
    for line in open(a.log, encoding='utf-8', errors='replace'):
        if 'renut A/B' not in line:
            continue
        m = PAT.search(line)
        if not m:
            continue
        t = m.group(1)
        if a.start and t < a.start:
            continue
        fon, ron, gon, foff, roff, goff = (float(x) for x in m.groups()[2:])
        if min(gon, goff) < a.min_gpu:
            continue
        pairs[int(m.group(2))].append((fon, ron, gon, foff, roff, goff))
    print('target pairs  GPU on   GPU off  saved(off-on)  sd     range            render saved  fps on/off')
    for tgt, v in sorted(pairs.items()):
        d = [x[5] - x[2] for x in v]
        r = [x[4] - x[1] for x in v]
        sd = st.pstdev(d) if len(d) > 1 else 0.0
        print(f'{tgt:6d} {len(v):5d}  {st.mean(x[2] for x in v):6.2f}  {st.mean(x[5] for x in v):6.2f}   {st.mean(d):+7.3f}'
              f'  {sd:6.3f}  [{min(d):+.2f}, {max(d):+.2f}]  {st.mean(r):+6.3f}   '
              f'{st.mean(x[0] for x in v):5.1f}/{st.mean(x[3] for x in v):5.1f}')


if __name__ == '__main__':
    main()
