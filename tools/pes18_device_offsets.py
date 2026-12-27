#!/usr/bin/env python3
"""PES18-NX (2026-12-12): Renut's hard-coded Direct3D device offsets, Beautiful Katamari's (XDK 2.0.5632, the base's)
rewritten to PES 2018's (XDK 2.0.21256, the layout of Peggle 2's 2.0.21256 and asura-nx's 2.0.20871).

The evidence for every zone (docs/pes18-ultimate-notes.md, "The device layout"):
  - peggle2-nx's named constants at 2.0.21256 against the base's same names (out/const_diff.py: kDeviceOffset*,
    kBlendState, kPointSize*, kMaxMipLevel, kHighPrecisionBlend, kExport*, kPresentInterval, kDeviceOffsetsMinusOne,
    kDeltaPrivateUnread*, kDeviceDeclarationOffset ...), and
  - PES 2018's own code: Direct3D_CreateDevice (sub_82418038: 0x6080 cleared, BehaviorFlags stored at 0x5F48, the
    owner thread 0x2B08), Swap (sub_824198E0: 0x2B30, 0x2B3D, 0x3BF0, 0x4248), the setters (SetIndices 0x320C,
    SetStreamSource 0x3224 / 0x3268, SetPixel/VertexShader 0x330C / 0x3310, SetVertexDeclaration 0x2FD0, SetScissorRect
    0x32FC, SetViewport 0x32E0, SetDepthStencilSurface 0x3220), Clear (sub_8241E090: 0x34FC, 0x3510, 0x3514), the
    render state setters by index (ZEnable 0x3014, StencilEnable 0x3018, blend 0x2FF8 / 0x2FFC, ColorWriteEnable
    0x3004-0x3010, ScissorTestEnable 0x3000, point sizes 0x301C-0x302C, HighPrecisionBlend 0x3078-0x3084,
    PresentInterval 0x36B0).
Below 0x2A70 (the public device) the layouts are the same. MaxAnisotropy and ZFilter moved into the public part
(0x2A70, 0x2A8A).

  python tools/pes18_device_offsets.py [--dry-run]

Only the code part of a line (not a // comment, not a string literal) is rewritten. Sites listed in SKIP are not
device offsets. Refuses to run on a tree whose d3d.h already has kDeviceAllocSize = 0x6080.
"""
import argparse
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GPU = os.path.join(ROOT, 'app', 'src', 'renut_engine', 'gpu')
NUM = re.compile(r'(?<![0-9A-Za-z_.])(0x[0-9A-Fa-f]+|\d+)((?:u|U|ull|ULL)?)(?![0-9A-Za-z_.])')

EXPLICIT = {
    0x5700: 0x6080,   # kDeviceAllocSize (CreateDevice clears 0x6080)
    22264: 24392,     # BehaviorFlags (0x56F8 -> 0x5F48: CreateDevice's store)
    11916: 0x2A70,    # MaxAnisotropy moved into the public device (peggle2-nx)
    11994: 0x2A8A,    # ZFilter likewise
    11776: 12224,     # kDeltaPrivateUnreadEnd (peggle2-nx)
}
ZONES = [  # (first, last, delta), Katamari values
    (10864, 10943, 128),    # owner thread, fence words, GPR allocation, swap flags, flags (peggle2-nx; PES CreateDevice)
    (11764, 11771, 440),    # the render state block's start (kStateTagChunks, draw.h's field bound 0x2DF8)
    (11812, 11812, 428),    # VertexDeclaration 0x2E24 -> 0x2FD0
    (11816, 11823, 432),
    (11824, 11915, 440),    # stream strides, blend, scissor, colour write, Z / stencil enable, point sprite / sizes
    (11917, 11993, 414),    # MaxMipLevel 0x2EA6 -> 0x3044, MinMipLevel 0x2EC0 -> 0x305E
    (11995, 12031, 388),    # HighPrecisionBlend 0x2EF4 -> 0x3078 (field bound 0x2EF8 -> 0x307C)
    (12179, 13216, 384),    # own declaration 0x2F98 -> 0x3118 ... index buffer, targets, depth, streams, textures,
                            # shaders, viewport, scissor, predication, tiling, clear, InKickOff 13216 -> 13600
    (13428, 13471, 416),    # VerticesRingEnd 0x3474 -> 0x3614
    (13472, 13491, 424),    # export count / NaN vertex / flags 0x34A8-0x34B0 -> 0x3650-0x3658
    (13492, 15015, 428),    # CommandBuffer 13492 -> 13920 ... present interval, scaler, fence ring bits,
                            # critical sections, present fence tag, gamma ramp
    (16500, 16800, 432),    # SwapCount 0x4098 -> 0x4248, SideBuffer 16704 -> 17136, gamma update flags
    (21500, 21599, 436),    # fence no-write, display mode words, the -1 words, perf frequency
    (21600, 22263, 2120),   # the title's -1 words 21672 -> 23792, 22244 / 22248 -> 24364 / 24368
]
# (file, line) of literals in range that are not device offsets: timers, masks, sizes, help text, other XDKs.
SKIP_VALUES = {15000, 15360, 16383, 16384, 20000, 21119}
SKIP_FILES = {'shaders/host/ffx/ffx_a.h', 'banjo_renut_tuning.cpp', 'render/pipeline.cpp'}
# d3d.h's Device struct: its public part (to 0x2AA4, m_MaxAnisotropy 0x2A70 / m_ZFilter 0x2A8A) is the same at both
# XDKs, and the padding / private_ arrays follow kDeviceAllocSize by themselves.
SKIP_LINE = re.compile(r'pad_2AA4|private_\[|offsetof\(Device, m_(MaxAnisotropy|ZFilter)\)')


def pes(v):
    if v in EXPLICIT:
        return EXPLICIT[v]
    for lo, hi, d in ZONES:
        if lo <= v <= hi:
            return v + d
    return None


def code_spans(line):
    """The parts of a line that are code: before a // comment, outside string literals."""
    spans, i, start, in_str = [], 0, 0, False
    while i < len(line):
        c = line[i]
        if in_str:
            if c == '\\':
                i += 2
                continue
            if c == '"':
                in_str = False
                start = i + 1
        else:
            if c == '"':
                spans.append((start, i))
                in_str = True
            elif line.startswith('//', i):
                spans.append((start, i))
                return spans
        i += 1
    if not in_str:
        spans.append((start, len(line)))
    return spans


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--dry-run', action='store_true')
    a = ap.parse_args()
    d3d_h = open(os.path.join(GPU, 'd3d', 'd3d.h'), encoding='utf-8').read()
    if re.search(r'kDeviceAllocSize = 0x6080', d3d_h):
        raise SystemExit('pes18_device_offsets: d3d.h already has PES 2018\'s layout (kDeviceAllocSize 0x6080)')
    changed, unknown = 0, []
    for dp, _, fs in os.walk(GPU):
        for name in sorted(fs):
            if not name.endswith(('.cpp', '.h', '.inc')):
                continue
            path = os.path.join(dp, name)
            rel = os.path.relpath(path, GPU).replace(os.sep, '/')
            if rel in SKIP_FILES:
                continue
            raw = open(path, encoding='utf-8', newline='').read()
            nl = '\r\n' if '\r\n' in raw else '\n'
            lines = raw.split(nl)
            dirty = False
            for n, line in enumerate(lines):
                if SKIP_LINE.search(line):
                    continue
                out, pos = [], 0
                for s, e in code_spans(line):
                    seg = line[s:e]

                    def rep(m):
                        txt, suf = m.group(1), m.group(2)
                        v = int(txt, 16) if txt.lower().startswith('0x') else int(txt)
                        if not (10864 <= v <= 22999) or v in SKIP_VALUES:
                            return m.group(0)
                        nv = pes(v)
                        if nv is None:
                            unknown.append('%s:%d %s' % (rel, n + 1, txt))
                            return m.group(0)
                        return ('0x%X' % nv if txt.lower().startswith('0x') else '%d' % nv) + suf

                    new = NUM.sub(rep, seg)
                    out.append(line[pos:s] + new)
                    pos = e
                out.append(line[pos:])
                nline = ''.join(out)
                if nline != line:
                    changed += 1
                    if a.dry_run:
                        print('%s:%d\n  - %s\n  + %s' % (rel, n + 1, line.strip()[:150], nline.strip()[:150]))
                    lines[n] = nline
                    dirty = True
            if dirty and not a.dry_run:
                open(path, 'w', encoding='utf-8', newline='').write(nl.join(lines))
    print('pes18_device_offsets: %d lines %s; %d literals in range with no zone: %s' % (
        changed, 'would change' if a.dry_run else 'changed', len(unknown), ' '.join(unknown[:40])))


if __name__ == '__main__':
    main()
