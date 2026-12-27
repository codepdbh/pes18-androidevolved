#!/usr/bin/env python3
"""PES18-NX (2026-12-18): the graphical regression suite (PC build, app/out/pc/renut.exe through tools/run_pc.ps1).

Each scenario is a fixed input script and capture rate. A run writes out/gfx_regress/<tag>/<scenario>/ (the log,
the captures, sheet.jpg: every capture on one contact sheet for review) and report.json with what the log and the
pictures say:
  flash          textures made from guest memory over a resolve destination (the stale-card path, textures.cpp)
  first_sight    of those, written back before the texture was made (pes18_flash_first_writeback)
  unsupported    texture formats the renderer refused
  white_blocks   16x16 blocks of pure white (255,255,255) across the captures: the cards' first-sight white boxes
  magenta        16x16 blocks of pure magenta (a missing texture's colour in some paths)
  black_frames   captures almost entirely black after the title (a lost present)
With --compare <tag> the report puts each number beside that run's and exits 1 when a count grew past its margin.

  python tools/pes18_gfx_regress.py --tag NAME [--scenario menus,match] [--compare OLDTAG] [--extra "--key=value ..."]
Run with out/venv/Scripts/python.exe (Pillow). One PC run at a time; nothing touches the console.
"""
import argparse
import glob
import json
import os
import re
import subprocess
import sys

from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))


def match_route(play_s=900):
    # The MATCH tab's PLAY NOW -> Exhibition Match (no save), side select, Live Update "No" (out/hw/route_matchtab5.txt:
    # one RB at 170 s; the HOME tab's tiles rotate between boots, LB wraps the tab bar), then B only every 4 s. Never X
    # or A in the match: in a replay X is "Save Replay" and A then creates a replay save (console run fix767_d1 wrote
    # REPLAY00000000/1 that way).
    r = ['40:START', '60:A', '170:RB', '178:A', '190:A'] + [f'{t}:A' for t in range(205, 326, 15)]
    r += [f'{t}:B' for t in range(334, play_s, 4)]
    return ','.join(r)


SCENARIOS = {
    # The title, the main menu and its five tabs (the user's "menus are particularly affected").
    'menus': dict(seconds=222, every=2, script='40:START,60:A,170:RB,176:RB,182:RB,188:RB,194:LB,200:LB,206:LB,212:LB'),
    # Kick-off and four minutes of play with the HUD, name bands and the first replays.
    'match': dict(seconds=560, every=4, script=match_route()),
}

# Margins from two runs of the same build (2026-12-18): flash 26 / 31 and white blocks 108 / 971 (the match's scenes
# differ from run to run: other teams' panels, replays). A count grows past old * (1 + ratio) + margin to be flagged.
LIMITS = {'flash': (0.5, 6), 'unsupported': (0, 0), 'white_blocks': (2.0, 200), 'magenta': (0, 0),
          'black_frames': (0, 2)}


def picture_stats(paths, skip_s=45):
    white = magenta = black = 0
    for p in paths:
        m = re.search(r'_(\d+)s\.png$', p)
        if m and int(m.group(1)) < skip_s:
            continue
        im = Image.open(p).convert('RGB').resize((480, 270))
        px = im.load()
        dark = 0
        for by in range(0, 270 - 6, 6):
            for bx in range(0, 480 - 6, 6):
                c = [px[bx + i, by + j] for i in (0, 3, 5) for j in (0, 3, 5)]
                if all(v == (255, 255, 255) for v in c):
                    white += 1
                if all(v[0] > 250 and v[1] < 5 and v[2] > 250 for v in c):
                    magenta += 1
        for y in range(0, 270, 10):
            for x in range(0, 480, 10):
                if sum(px[x, y]) < 12:
                    dark += 1
        if dark > 0.995 * 27 * 48:
            black += 1
    return white, magenta, black


def sheet(paths, out):
    if not paths:
        return
    cols, w, h = 6, 320, 180
    rows = (len(paths) + cols - 1) // cols
    s = Image.new('RGB', (cols * w, rows * h))
    for i, p in enumerate(paths):
        im = Image.open(p).convert('RGB')
        im.thumbnail((w, h))
        s.paste(im, ((i % cols) * w, (i // cols) * h))
    s.save(out, quality=85)


def run(tag, name, sc, extra):
    run_name = f'gfx_{tag}_{name}'
    keys = f'--input_script={sc["script"]} {extra}'.strip()
    cmd = ['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', os.path.join(ROOT, 'tools', 'run_pc.ps1'),
           '-Seconds', str(sc['seconds']), '-Name', run_name, '-Every', str(sc['every']), '-MaxCaptures', '400',
           '-Extra', keys]
    subprocess.run(cmd, cwd=ROOT, check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    src = os.path.join(ROOT, 'out', 'pc_runs', run_name)
    log = open(os.path.join(src, run_name + '.log'), encoding='utf-8', errors='replace').read()
    caps = sorted(glob.glob(os.path.join(src, 'captura_*.png')))
    white, magenta, black = picture_stats(caps)
    out = os.path.join(ROOT, 'out', 'gfx_regress', tag, name)
    os.makedirs(out, exist_ok=True)
    sheet(caps, os.path.join(out, 'sheet.jpg'))
    return {
        'flash': len(re.findall(r'\[flash\] frame', log)),
        'first_sight': len(re.findall(r'\[pes18 writeback\] first sight', log)),
        'unsupported': len(re.findall(r'not supported', log)),
        'white_blocks': white, 'magenta': magenta, 'black_frames': black,
        'captures': len(caps), 'run_dir': src,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--tag', required=True)
    ap.add_argument('--scenario', default=','.join(SCENARIOS))
    ap.add_argument('--compare')
    ap.add_argument('--extra', default='')
    a = ap.parse_args()
    report = {}
    for name in a.scenario.split(','):
        report[name] = run(a.tag, name, SCENARIOS[name], a.extra)
        print(name, json.dumps(report[name]))
    base = os.path.join(ROOT, 'out', 'gfx_regress', a.tag)
    json.dump(report, open(os.path.join(base, 'report.json'), 'w'), indent=1)
    if not a.compare:
        return 0
    old = json.load(open(os.path.join(ROOT, 'out', 'gfx_regress', a.compare, 'report.json')))
    worse = False
    for name, r in report.items():
        for k, (ratio, margin) in LIMITS.items():
            o = old.get(name, {}).get(k)
            if o is None:
                continue
            flag = r[k] > o * (1 + ratio) + margin
            worse |= flag
            print(f'{name:6} {k:13} {o:6} -> {r[k]:6}{"  WORSE" if flag else ""}')
    return 1 if worse else 0


if __name__ == '__main__':
    sys.exit(main())
