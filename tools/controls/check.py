#!/usr/bin/env python3
"""Checks the controls: prints the list from app/src/pes18_controls_table.h, runs the NXCI guide's checker over controls.json with it, and
compares the code that turns the match's faces (the mapping text in pes18_players.cpp, the picture table in pes18_prompts.cpp) with the table.

  python tools/controls/check.py [the guide's folder: out/nxci-guide]
"""
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HERE = os.path.join(ROOT, 'tools', 'controls')
guide = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'out', 'nxci-guide')
exe, out = os.path.join(ROOT, 'out', 'export_manifest.exe'), os.path.join(ROOT, 'out', 'controls_generated.json')
gxx = os.environ.get('CXX') or next((p for p in ('C:/devkitPro/msys2/usr/bin/g++.exe',) if os.path.exists(p)), 'g++')
env = dict(os.environ, PATH=os.path.dirname(gxx) + os.pathsep + os.environ['PATH'])
subprocess.run([gxx, '-std=c++17', '-Wall', '-Wextra', '-I', 'app/src', 'tools/controls/export_manifest.cpp', '-o', exe], cwd=ROOT, env=env, check=True)
text = subprocess.run([exe], env=env, capture_output=True, text=True, check=True).stdout
open(out, 'w', encoding='utf-8').write(text)
g = json.loads(text)
bad = subprocess.run([sys.executable, os.path.join(guide, 'tools', 'check_controls.py'), os.path.join(HERE, 'controls.json'), '--generated', out]).returncode

read = lambda f: open(os.path.join(ROOT, f), encoding='utf-8').read()  # noqa: E731
# The mapping text: logical 0-3 (Command Configuration's X, A, B, Y) from the pad's button 12 A, 13 B, 14 X, 15 Y.
turned = re.search(r'kMapSideways\[\] = "B0B(\d+)B1B(\d+)B2B(\d+)B3B(\d+)"', read('app/src/pes18_players.cpp')).groups()
got = [{'12': 'A', '13': 'B', '14': 'X', '15': 'Y'}[n] for n in turned]
want = [g['bindings']['gameplay'][o] for o in ('FaceLeft', 'FaceBottom', 'FaceRight', 'FaceTop')]
# The pictures: rows 2 Y, 3 B, 4 A, 5 X, in the same order.
rows = re.search(r'kPlaces\[4\] = \{(\d), (\d), (\d), (\d)\}', read('app/src/pes18_prompts.cpp')).groups()
shown = [{'2': 'Y', '3': 'B', '4': 'A', '5': 'X'}[n] for n in rows]
for what, have in (('the match reads', got), ('the prompts show', shown)):
    print(f'{what} {have}, the table says {want}: {"ok" if have == want else "WRONG"}')
    bad |= have != want
sys.exit(1 if bad else 0)
