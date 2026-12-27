#!/usr/bin/env python3
"""PES18-NX (2026-12-12): Renut's Direct3D hooks (other than the render / sampler state hooks, tools/pes18_state_hooks.py)
moved from Beautiful Katamari's addresses (XDK 2.0.5632) to PES 2018's (XDK 2.0.21256, D3D9LTCG).

Every placement is read from PES 2018's own code (docs/pes18-ultimate-notes.md, "Renut's hooks"; the working tables are
out/renut_map/d3d_table.txt and pes18_ids.tsv): the game's call sites and their argument registers, the PM4 packets a
function builds, the device fields it writes (at the 2.0.21256 layout), its callers and callees, the base's signature
tables' leads (xdk_sigmatch) checked one by one. peggle2-nx's addresses (the same XDK) gave order hints only: LTCG
places the library's functions per game.

  MAP     Katamari address -> PES 2018 address(es) and the evidence: the line is rewritten (a second address, an LTCG
          copy of the same function, gets its own line).
  UNHOOK  Katamari address -> why it stays the game's own: the line becomes BANJO_RENUT_UNHOOKED_HOOK (the handler
          compiles, nothing is registered): not linked in PES 2018, reached only from inside Direct3D_CreateDevice
          (whose hook never runs the original), a pure helper over the guest headers, or not found yet.
  ON      an unhooked line of the base (Katamari has no such call) that PES 2018 needs, with its PES 2018 address.

  python tools/pes18_hook_map.py [--check]
"""
import argparse
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HOOKS = os.path.join(ROOT, 'app', 'src', 'renut_engine', 'gpu', 'd3d', 'hooks')

MAP = {
    # device.cpp
    0x824E0590: ([0x82417720], '(device, type, callback, context); calls 0x824171F0'),
    0x824D0430: ([0x82418210], 'stores the owner thread 0x2B08'),
    0x824D0470: ([0x82418250], 'eieio, then 0 into 0x2B08'),
    0x824E89E8: ([0x82418BA0], '(device, immediate); 0x824198D8 calls it with 0 before the game\'s Swap'),
    0x824DE218: ([0x82415678], '(device, flags, ramp): the 1,536-byte ramp into +0x3C30'),
    0x824D0598: ([0x82418038], 'allocates 0x6100, clears 0x6080; the game calls it at 0x83970518 / 0x8397BBA0'),
    0x824D0368: ([0x82418188], 'the game releases the device D3DResource_GetDevice (0x8241AA48) gave it'),
    0x824ED278: ([0x8242AD70], 'VdInitializeEngines, VdSetGraphicsInterruptCallback'),
    0x824E0298: ([0x82416FF0], '(device): the in-kick-off word 0x3520; every ring writer calls it when out of space'),
    0x824E0110: ([0x82416B10], 'reads the command buffer 0x3660'),
    0x824E04B0: ([0x82415960], '(device, dwords): the space check that calls KickOff'),
    0x824E8E90: ([0x824198E0], 'VdSwap, VdGetSystemCommandBuffer; (device, front buffer, parameters)'),
    0x824DFC48: ([0x824170F8], '(device, fence, type, no-kick); reads 0x2B10 / the fence tag'),
    0x824D0290: ([0x82417C38], 'the spin with `mr r31,r31` yield hints (pes2018-recomp\'s fence poll)'),
    0x824E03D0: ([0x82417628], '(fence)'),
    # draw.cpp
    0x824D9D08: ([0x8241ED50, 0x8241F5E0], '(device, type, start, count): DRAW_INDX auto-index; the second an LTCG copy'),
    0x824DA0F0: ([0x8241F168, 0x8241FA80], '(device, type, base vertex, start, count): DRAW_INDX indexed; LTCG copy'),
    0x824F3248: ([0x8241DCC0], '(device, flags, rect, colour*, Z, -, stencil r8): Clear\'s callee'),
    0x824F3370: ([0x8241DC00], '(device, count, rects, flags, colour, Z f1, -, stencil r9); colour scale constants'),
    0x824F12B8: ([0x824218A0], 'the public wrapper: its stack arguments to the internal resolve 0x824207C0'),
    0x824EFBC8: ([0x8241E090], 'BeginTiling: the count into 0x3344; Katamari\'s raw registers'),
    0x824F0150: ([0x8241E408], 'EndTiling: reads 0x3344; Katamari\'s raw registers'),
    0x824D4930: ([0x8241C3F8], 'stores 0x3310'),
    0x824D4630: ([0x8241BFD8], 'stores 0x330C'),
    # resource.cpp
    # 2026-12-12: 0x82411840 was SetSurfaceHeader (eight arguments, the header in the caller's memory); the hook moved
    # by hand to 0x82411E90 (a raw wrapper with no parameters) in resource.cpp, which this tool no longer rewrites.
    0x824D23F8: ([0x82411E90], 'D3DDevice_CreateSurface (width, height, format, multisample): alloc 48, header, EDRAM'),
    0x824DB028: ([0x8241A120], 'clears the HiZ owner 0x83ED4A08; Release reaches it'),
    0x824DB448: ([0x8241A738], 'the UnlockRect forms tail-call it'),
    0x824D0700: ([0x82412108], 'sigmatch lead, checked: the surface\'s texture, then UnlockResource'),
    0x824D19E0: ([0x82411410], 'the LockRect forms tail-call it'),
    0x824D1A70: ([0x824114A0], 'the LockBox forms tail-call it'),
    0x824D2148: ([0x82411B98], 'sigmatch lead, checked: face 0, then Lock2DSurface'),
    0x824D25B8: ([0x82412080], 'sigmatch lead, checked: then Lock2DSurface'),
    0x824D2620: ([0x824120E8], 'sigmatch lead, checked: then Lock3DSurface'),
    0x824DB550: ([0x8241A950], 'the atomic +1 at +4'),
    0x824DB5C8: ([0x8241A9C8], '12 game call sites; reaches the destroy'),
    0x824DAF98: ([0x8241AAC0], 'sigmatch lead, checked: the type from the common word'),
    0x824D2520: ([0x82411FE8], 'calls Get2DSurfaceDesc'),
    0x824D25D8: ([0x824120A0], 'calls Get3DSurfaceDesc'),
    0x824D1258: ([0x82410CD8], 'the GetLevelDesc forms tail-call it'),
    0x824D1358: ([0x82410DD8], 'the volume GetLevelDesc tail-calls it'),
    0x824D2080: ([0x82411AB0], 'sigmatch lead, checked: a header field + 1'),
    0x824D06E8: ([0x82411C68], 'sigmatch lead, checked: then UnlockResource'),
    0x824D2090: ([0x82411AC8], '(texture, level)'),
    0x824D2160: ([0x82411BB0], '(cube, face, level)'),
    0x824D2228: ([0x82411CA0], '(volume, level)'),
    0x824D22D8: ([0x82411D70], 'the 0x34-byte header; (width, height, depth, levels, usage, format, pool, type)'),
    0x824D1B18: ([0x82411548], 'CreateTexture\'s callee'),
    # shader.cpp
    0x824D6120: ([0x8241C308], 'its object is XGRegisterVertexShader\'s (type 6, 872 bytes)'),
    0x824D6010: ([0x8241BEE8], 'its object is XGRegisterPixelShader\'s (type 7)'),
    0x824D4C50: ([0x8241C740], 'scans the elements to the 0xFF end, allocates, calls 0x8241C650'),
    0x824D4838: ([0x8241C210], '(shader, physical): 872 cleared, type 6, count 1, BaseFlush, the physical part'),
    # state.cpp
    # 2026-12-12: 0x82415868 is a control packet register setter, not SetTexture (unhooked by hand in state.cpp);
    # PES's SetTexture is 0x824158C0 (copies the header's fetch words; no pointer array), left as the game's own.
    # 0x824D2640: ([0x82415868], '(device, sampler, texture) from the game\'s dispatcher'),
    0x824DDFE0: ([0x82414E58], 'index + 0x3224/4, strides 0x3268'),
    0x824DE188: ([0x82414F78], 'stores 0x320C'),
    0x824D4B48: ([0x8241C600], 'stores 0x2FD0 in 6 instructions'),
    0x824DE730: ([0x82414DB8], 'the integer viewport, calls D3D_SetViewport (0x82414E38, SetViewportF, tail-calls it too)'),
    0x824DE4B8: ([0x82412750], 'stores 0x32E0-0x32F8'),
    0x824DDEE0: ([0x82414CC0], 'stores 0x32FC-0x3308'),
    0x824DE868: ([0x82415010], 'index + 0x3210/4 (0x82415008 is a `b` to it)'),
    0x824DEBD0: ([0x824153A0], 'stores 0x3220'),
    0x824EFA58: ([0x8241DF20], '(device, mask): stores 0x331C / 0x3320'),
    0x824D4CD8: ([0x8241C9A8], '(device, flags, vertex, pixel): stores 0x2B28'),
    0x824D0488: ([0x824182F8], 'zeroes the declaration, streams, indices'),
    0x824D4470: ([0x8241BD68], '(device, start, data, count): the bool constant words'),
    0x824D44D0: ([0x8241BDC8], 'the pixel shader\'s bool constant words'),
}
ON = {  # base lines that are unhooked for Katamari, needed here
    0x826375A0: (0x8241BEB0, '(shader, physical): type 7, count 1, BaseFlush, the physical part at +0x18'),
    0x82640DE8: (0x82424448, '(device): reads the command buffer 0x3660; the game ends its recording with it'),
    0x821F1A78: (0x82425240, '(device, buffer, predication): the game\'s frame replays its buffer through it'),
    0x826411C0: (0x82424880, '(device, tile, run): sets the buffer\'s predication bit'),
}
UNHOOK = {
    0x824D01C8: 'not found yet (the device\'s reference count is the guest word either way)',
    0x824E6410: 'PES 2018\'s caps block not found yet (kDeviceCapsVa 0): the game\'s own runs',
    0x824DE2F8: 'not found yet',
    0x824E11A0: 'reached only from inside Direct3D_CreateDevice, whose hook never runs the original',
    0x824E1408: 'reached only from inside Direct3D_CreateDevice',
    0x824E1B50: 'reached only from the device\'s own release paths, which are hooked',
    0x8255A200: 'not found yet',
    0x824DF3F0: 'reached only from inside Direct3D_CreateDevice (0x82417778, VdInitializeRingBuffer)',
    0x824E05E8: 'reached only from inside Direct3D_CreateDevice',
    0x824DA9C0: 'not found (no tessellated draw among the game\'s calls)',
    0x824D9758: 'not found among the game\'s calls (its only DRAW_INDX_2 users are the export and clear paths)',
    0x824D92B8: 'not found among the game\'s calls',
    0x824E9428: 'the game presents with SynchronizeToPresentationInterval + Swap (both hooked); no Present call',
    0x824DB7B0: 'not found (the game\'s vertex data are not D3D vertex buffers it creates)',
    0x824DB210: 'not found yet',
    0x824DB760: 'not found',
    0x824DB870: 'not found',
    0x824D1918: 'not found yet',
    0x824D0E90: 'a pure helper over the guest header: the game\'s own computes the same',
    0x824D1458: 'a pure helper over the guest header',
    0x824DB8B8: 'not found',
    0x824DB698: 'not found among the game\'s calls',
    0x824DB7C0: 'not found among the game\'s calls',
    0x824D09C8: 'a pure helper over the format table 0x82370ED0',
    0x824D0820: 'a pure helper',
    0x824D0650: 'a pure helper',
    0x824D0788: 'a pure helper (0x82410070, the sigmatch lead)',
    0x824D08A8: 'a pure helper',
    0x824D0D38: 'a pure helper',
    0x824A3D40: 'not found (PES 2018\'s dispatcher sets textures through SetTexture)',
    0x824DB8C8: 'not found yet',
    0x824DE7D0: 'not found yet',
    0x824D3FE0: 'not found yet',
    0x824E67C8: 'its store of 0x2B24 is inside Direct3D_CreateDevice (0x82434138)',
    0x824DE3C0: 'not found yet',
    0x824E0518: 'not found yet',
}
LINE = re.compile(r'^(BANJO_RENUT_(?:UNHOOKED_)?HOOK(?:_RAW)?(?:_SHARED)?)\(sub_([0-9A-F]{8})(?:, ([A-Za-z0-9_]+))?\)(.*)$')

BEGIN_CB = ('// PES18-NX (2026-12-12): D3DDevice_BeginCommandBuffer at 2.0.21256 keeps pPersistTags (the game calls '
            '0x82423ED8 with r4-r9): (device, buffer, flags, inherit tags, persist tags, tiling rects, tile count).\n'
            'BANJO_RENUT_HOOK_RAW(sub_82423ED8) {\n'
            '  ctx.r3.u64 = D3DDevice_BeginCommandBuffer_hook(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, '
            'ctx.r8.u32, ctx.r9.u32);\n'
            '}')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    seen = set()
    for name in sorted(os.listdir(HOOKS)):
        if not name.endswith('.cpp'):
            continue
        path = os.path.join(HOOKS, name)
        raw = open(path, encoding='utf-8', newline='').read()
        nl = '\r\n' if '\r\n' in raw else '\n'
        out = []
        lines = raw.split(nl)
        i = 0
        while i < len(lines):
            line = lines[i]
            m = LINE.match(line)
            if not m or 'StateHook<' in line or 'PES18-NX' in line:
                out.append(line)
                i += 1
                continue
            macro, addr, fn, rest = m.group(1), int(m.group(2), 16), m.group(3), m.group(4)
            raw_hook = macro.endswith('_RAW') or macro.endswith('_RAW_SHARED')
            if addr in MAP:
                seen.add(addr)
                targets, why = MAP[addr]
                for k, t in enumerate(targets):
                    note = '  // PES18-NX: katamari sub_%08X; %s' % (addr, why)
                    if raw_hook:
                        out.append('BANJO_RENUT_HOOK_RAW(sub_%08X) {%s' % (t, note) if k == 0 else None)
                    else:
                        out.append('BANJO_RENUT_HOOK(sub_%08X, %s);%s' % (t, fn, note))
                out = [o for o in out if o is not None]
            elif addr in ON:
                seen.add(addr)
                t, why = ON[addr]
                out.append('BANJO_RENUT_HOOK(sub_%08X, %s);  // PES18-NX: base sub_%08X unhooked for Katamari; %s' % (
                    t, fn, addr, why))
            elif addr in UNHOOK and macro == 'BANJO_RENUT_HOOK':
                seen.add(addr)
                out.append('BANJO_RENUT_UNHOOKED_HOOK(sub_%08X, %s);  // PES18-NX: %s' % (addr, fn, UNHOOK[addr]))
            elif addr == 0x82640818:  # BeginCommandBuffer: the raw wrapper beside the base's unhooked line
                seen.add(addr)
                out.append(line)
                out.append(BEGIN_CB)
            else:
                out.append(line)
            i += 1
        if not a.check:
            open(path, 'w', encoding='utf-8', newline='').write(nl.join(out))
    missing = sorted(set(MAP) | set(ON) | set(UNHOOK) - seen)
    missing = [m for m in missing if m not in seen]
    print('pes18_hook_map: %d of %d entries found in the hook files%s' % (
        len(seen), len(MAP) + len(ON) + len(UNHOOK) + 1,
        '; not found: ' + ' '.join('%08X' % m for m in missing) if missing else ''))


if __name__ == '__main__':
    main()
