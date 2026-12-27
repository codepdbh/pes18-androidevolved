#!/usr/bin/env python3
"""PES18-NX (2026-12-14): the A/B/C core comparison's numbers, the same way for each run.

  python tools/pes18_cores_compare.py out/hw/cores_A out/hw/cores_B out/hw/cores_C

Each run folder holds checks.json (the checked driver) and logs/ (renut_NNN.log, rex_profile.log, rex_stderr.log).
Segments by the game's own clock from its first frame line: menus (< SPLIT s) and the rest (cinematics, match,
replays): the input script is the same in every run, so the same seconds show the same content.
"""
import json
import glob
import os
import re
import statistics as st
import sys

SPLIT = 200.0
STAMP = re.compile(r'^\[(\d\d\d\d-\d\d-\d\d) (\d\d):(\d\d):(\d\d\.\d+)\]')
PACE = re.compile(r'frame pacing .*?, 10\.0 s: (\d+) game frames, mean ([\d.]+) ms .*?1 % low ([\d.]+) fps.*?'
                  r'percentiles ([\d.]+) / ([\d.]+) / ([\d.]+)')
REN = re.compile(r'\[renut\] 10\.0 s: (\d+) game frames .*?render thread busy ([\d.]+) ms a frame.*?GPU ([\d.]+) ms a frame')
SLOW = re.compile(r'SLOW: read (\d+) bytes .*? took ([\d.]+) ms')
WIN = re.compile(r'^==== ([\d.]+) s \| mode: (\w+) \| game ([\d.]+) fps \| CPU total (\d+)%')
THR = re.compile(r'^-- thread \d+ "[^"]*": CPU ([\d.]+)% \| priority 0x[0-9A-F]+, preferred core (\d+), mask (0x[0-9A-F]+)')
AUDIO = re.compile(r'audio: (\d+) client blocks mixed, (\d+) requests without data, (\d+) silent gaps')


def secs(m):
    return int(m[2]) * 3600 + int(m[3]) * 60 + float(m[4])


def seg_stats(rows, key):
    out = {}
    # 200-450 s: the span every run of the comparison covered (A, B and C stopped at different times after 450 s)
    for name, sel in (('menus', lambda t: t < SPLIT), ('200-450', lambda t: SPLIT <= t < 450.0),
                      ('450+', lambda t: t >= 450.0)):
        v = [r for r in rows if sel(r['t'])]
        out[name] = key(v) if v else None
    return out


def run(folder):
    log = sorted(glob.glob(os.path.join(folder, 'logs', 'renut_*.log')))[-1]
    t0, pace, ren, slow = None, [], [], []
    for line in open(log, encoding='latin-1'):
        m = STAMP.match(line)
        if not m:
            continue
        t = secs(m)
        if t0 is None and 'game frames' in line:
            t0 = t
        if t0 is None:
            continue
        rel = t - t0
        if (p := PACE.search(line)):
            pace.append(dict(t=rel, frames=int(p[1]), mean=float(p[2]), low1=float(p[3]), p50=float(p[4]),
                             p90=float(p[5]), p99=float(p[6])))
        if (r := REN.search(line)):
            ren.append(dict(t=rel, rt=float(r[2]), gpu=float(r[3])))
        if (s := SLOW.search(line)):
            slow.append(dict(t=rel, ms=float(s[2])))
    res = {'log': os.path.basename(log)}
    res['fps'] = seg_stats(pace, lambda v: round(sum(x['frames'] for x in v) / (10.0 * len(v)), 1))
    res['1%low_mean'] = seg_stats(pace, lambda v: round(st.mean(x['low1'] for x in v), 1))
    res['p99_ms_median'] = seg_stats(pace, lambda v: round(st.median(x['p99'] for x in v), 1))
    res['p90_ms_median'] = seg_stats(pace, lambda v: round(st.median(x['p90'] for x in v), 1))
    res['render_thread_ms'] = seg_stats(ren, lambda v: round(st.mean(x['rt'] for x in v), 2))
    res['gpu_ms'] = seg_stats(ren, lambda v: round(st.mean(x['gpu'] for x in v), 2))
    res['slow_reads'] = seg_stats(slow, lambda v: f"{len(v)} (mean {st.mean(x['ms'] for x in v):.1f} ms, "
                                                  f"max {max(x['ms'] for x in v):.1f})")
    res['seconds_covered'] = round(pace[-1]['t'], 0) if pace else 0
    # per-core load from the profile: threads pinned to one core, by core; multi-core threads as 'floating'
    wins, cur = [], None
    audio = None
    for line in open(os.path.join(folder, 'logs', 'rex_profile.log'), encoding='latin-1'):
        if (w := WIN.match(line)):
            cur = dict(total=int(w[4]), cores=[0.0] * 4, floating=0.0)
            wins.append(cur)
        elif cur is not None and (th := THR.match(line)):
            mask = int(th[3], 16)
            if mask and mask & (mask - 1) == 0:
                cur['cores'][mask.bit_length() - 1] += float(th[1])
            else:
                cur['floating'] += float(th[1])
        if (a := AUDIO.search(line)):
            audio = dict(blocks=int(a[1]), no_data=int(a[2]), gaps=int(a[3]))
    wins = [w for w in wins if w['total'] > 0]
    if wins:
        res['cpu_total_pct_mean'] = round(st.mean(w['total'] for w in wins), 0)
        res['pinned_core_pct_mean'] = [round(st.mean(w['cores'][i] for w in wins), 1) for i in range(4)]
        res['pinned_core3_pct_max'] = round(max(w['cores'][3] for w in wins), 1)
        res['floating_pct_mean'] = round(st.mean(w['floating'] for w in wins), 1)
    res['audio_final'] = audio
    # the stall watch's hitches (frames over 100 ms), banjo_profiler.log
    hp = os.path.join(folder, 'logs', 'banjo_profiler.log')
    if os.path.exists(hp):
        h = re.findall(r'\[hitch\] (\d+) frames? over 100 ms since the last report, the longest (\d+) ms',
                       open(hp, encoding='latin-1').read())
        res['hitches_over_100ms'] = dict(frames=sum(int(a) for a, _ in h), longest_ms=max((int(b) for _, b in h),
                                                                                          default=0))
    err = open(os.path.join(folder, 'logs', 'rex_stderr.log'), encoding='latin-1').read()
    res['gm_fallback_lines'] = err.count('[gm watch] +')
    scans = re.findall(r'foreign blocks (\d+)', err)
    res['gm_foreign_blocks_max'] = max(map(int, scans)) if scans else None
    checks = [k for k in json.load(open(os.path.join(folder, 'checks.json')))['checks'] if k['kind'] == 'check']
    ms = [k['status_ms'] for k in checks if 'status_ms' in k]
    res['autopilot_status_ms'] = dict(n=len(ms), median=st.median(ms), p90=sorted(ms)[int(0.9 * len(ms))],
                                      max=max(ms)) if ms else None
    stop = json.load(open(os.path.join(folder, 'checks.json')))
    res['driver_result'] = f"{stop['code']}: {stop['why'][:90]}"
    return res


if __name__ == '__main__':
    for f in sys.argv[1:]:
        print('==', f)
        for k, v in run(f).items():
            print(f'  {k}: {v}')
