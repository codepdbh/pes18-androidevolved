#!/usr/bin/env python3
"""PES18-NX (2026-12-13, the eight-player work): guest loop bounds of four users made eight, in the generated text.

PES 2018 loops over XInput users 0-3 in places where its middleware already answers "no such user" for users 4-7
whenever only four are enabled (sub_8360EF18 -> provider slot 3 -> sub_83618E40, hooked in app/src/pes18_players.cpp).
Each entry of app/config/pes18_guest_bounds.txt names a function, a guest instruction exactly as its comment in the
generated code shows it, the immediate there and its new value, and how many times that instruction occurs in the
function. The C++ line after each such comment has its immediate replaced:
  compare:  `cr6.compare<uint32_t>(ctx.rN.u32, 4, xer);`  -> `..., 8, xer);`
  addi:     `ctx.rA.s64 = ctx.rB.s64 + -4;`               -> `... + -8;`
  li:       `ctx.rA.s64 = 4;`                              -> `... = 8;` (2026-12-21)
A marker comment (`// pes18_guest_bounds`) goes after the patched line, so a second run leaves it alone. An entry whose
instruction is not found the given number of times stops the run (exit 1): the code generator's text changed and the
entry must be checked again. Run by tools/post_codegen.py after its restore steps, before the transforms, so every
later form (registers as locals, localized copies) is made from the patched text.

  python tools/pes18_guest_bounds.py --gen app/generated [--list app/config/pes18_guest_bounds.txt] [--check]
"""
import argparse
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MARK = '// pes18_guest_bounds'


def entries(path):
    out = []
    for n, line in enumerate(open(path, encoding='utf-8'), 1):
        line = line.split('#', 1)[0].strip()
        if not line:
            continue
        p = line.split('|')
        if len(p) != 5:
            sys.exit(f'pes18_guest_bounds: {path}:{n}: want "FUNC | asm | old | new | count"')
        fn, asm, old, new, count = (x.strip() for x in p)
        out.append((fn.upper(), asm, old, new, int(count)))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--gen', default=os.path.join(ROOT, 'app', 'generated'))
    ap.add_argument('--list', default=os.path.join(ROOT, 'app', 'config', 'pes18_guest_bounds.txt'))
    ap.add_argument('--check', action='store_true', help='count only, write nothing')
    a = ap.parse_args()
    if not os.path.isfile(a.list):
        print('pes18_guest_bounds: no list: nothing to do')
        return
    want = entries(a.list)
    by_fn = {}
    for e in want:
        by_fn.setdefault(e[0], []).append(e)
    done = {id(e): 0 for e in want}
    already = 0
    files = glob.glob(os.path.join(a.gen, '*_recomp.*.cpp'))
    for path in files:
        text = open(path, encoding='utf-8').read()
        if not any(f'DEFINE_REX_FUNC(sub_{fn})' in text for fn in by_fn):
            continue
        lines = text.split('\n')
        cur = None
        changed = False
        for i, line in enumerate(lines):
            m = re.match(r'^DEFINE_REX_FUNC\(sub_([0-9A-F]{8})\)', line)
            if m:
                cur = m.group(1)
                continue
            if cur not in by_fn:
                continue
            s = line.strip()
            for e in by_fn[cur]:
                if s != '// ' + e[1]:
                    continue
                j = i + 1
                code = lines[j]
                if j + 1 < len(lines) and lines[j + 1].strip() == MARK:
                    already += 1
                    done[id(e)] += 1
                    continue
                old, new = e[2], e[3]
                if 'compare<' in code:
                    pat = re.compile(r'(, )' + re.escape(old) + r'(, xer\);)')
                elif re.search(r'\+ ' + re.escape(old) + r';', code):
                    pat = re.compile(r'(\+ )' + re.escape(old) + r'(;)')
                elif e[1].startswith('li ') and re.search(r'= ' + re.escape(old) + r';', code):
                    pat = re.compile(r'(= )' + re.escape(old) + r'(;)')  # 2026-12-21: li (a sentinel bound)
                else:
                    sys.exit(f'pes18_guest_bounds: sub_{cur} "{e[1]}": the line after it is not a form this tool '
                             f'knows: {code.strip()}')
                rep, n = pat.subn(r'\g<1>' + new + r'\g<2>', code)
                if n != 1:
                    sys.exit(f'pes18_guest_bounds: sub_{cur} "{e[1]}": immediate {old} not found once in {code.strip()}')
                lines[j] = rep
                lines.insert(j + 1, '\t' + MARK)
                done[id(e)] += 1
                changed = True
        if changed and not a.check:
            open(path, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines))
    bad = [e for e in want if done[id(e)] != e[4]]
    for e in bad:
        print(f'pes18_guest_bounds: sub_{e[0]} "{e[1]}": found {done[id(e)]} times, the list says {e[4]}')
    print(f'pes18_guest_bounds: {sum(done.values())} instructions ({already} already patched) in '
          f'{len(by_fn)} functions{" (check only)" if a.check else ""}')
    if bad:
        sys.exit(1)


if __name__ == '__main__':
    main()
