#!/usr/bin/env python3
"""PES18-NX (2026-12-12): the vertex elements (usage, index) PES 2018's vertex shader containers declare, counted over
a shader dump (out/renut_shader_dump), to choose shader_common.h's port switches (RENUT_VERTEX_INPUTS_POSITION5_7,
_COLORS, NORMAL2, POSITION5_6) from the game's own shaders. Decodes XenosRecomp's VertexShader table (shader.h):
container -> shaderOffset -> field18 words, then vertexElementCount words (address:12, usage:4, index:4).

  python tools/pes18_vertex_usages.py out/renut_shader_dump
"""
import collections
import glob
import os
import struct
import sys

USAGE = ['POSITION', 'BLENDWEIGHT', 'BLENDINDICES', 'NORMAL', 'PSIZE', 'TEXCOORD', 'TANGENT', 'BINORMAL',
         'TESSFACTOR', 'POSITIONT', 'COLOR', 'FOG', 'DEPTH', 'SAMPLE']


def main():
    counts = collections.Counter()
    shaders = 0
    for path in glob.glob(os.path.join(sys.argv[1], 'vs_*.bin')):
        d = open(path, 'rb').read()
        shader_off = struct.unpack_from('>I', d, 0x18)[0]
        field18, n = struct.unpack_from('>II', d, shader_off + 0x18)
        base = shader_off + 0x24 + 4 * field18
        seen = set()
        for i in range(n):
            v = struct.unpack_from('>I', d, base + 4 * i)[0]
            seen.add('%s%d' % (USAGE[(v >> 12) & 0xF] if (v >> 12) & 0xF < len(USAGE) else '?', (v >> 16) & 0xF))
        counts.update(seen)
        shaders += 1
    print('%d vertex shaders' % shaders)
    for k, c in sorted(counts.items()):
        print('%-14s %d' % (k, c))


if __name__ == '__main__':
    main()
