#!/usr/bin/env python3
"""PES18-NX (2026-12-26): makes app/src/pes18_prompt_art.inc, the Switch's button pictures in place of the Xbox 360's.

    python tools/pes18_prompt_art.py GAME_FOLDER [--preview DIR]

GAME_FOLDER: the player's own extracted disc (dt11_x36.cpk is read for the pictures' sizes, places and colours; nothing of
the game's art goes into the output). Sources: tools/prompt_art (Kenney's Input Prompts, CC0; the angled Pro Controller,
CC0; see their notes). What is made:
  - the button font (common/menu/font/ext_fnt.bin): the buttons as 8-bit pictures of its own palette, in two styles:
    "switch" (Kenney's, on a dark backing: the menus have light and dark grounds) and "game" (the game's own look with the
    Switch's names, drawn here; A, B, X, Y and the D-pad stay the game's);
  - the Command Configuration's picture (keyConfig.bin) and Select Sides' controller (sideSelectX36.bin), LZSS-packed.
"""
import json, struct, sys, zlib
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
ART = ROOT / 'tools' / 'prompt_art'
KENNEY = {0xE000: 'button_b', 0xE001: 'button_a', 0xE002: 'button_y', 0xE003: 'button_x', 0xE004: 'button_r', 0xE005: 'button_zr',
          0xE006: 'button_l', 0xE007: 'button_zl', 0xE008: 'button_plus', 0xE009: 'button_minus', 0xE00A: 'stick_r',
          0xE00B: 'stick_l', 0xE00E: 'stick_r_press', 0xE00F: 'stick_l_press', 0xE085: 'dpad_down', 0xE086: 'dpad_left',
          0xE087: 'dpad_up', 0xE088: 'dpad_right', 0xE092: 'dpad_none', 0xE0D8: 'button_l', 0xE0D9: 'button_r',
          0xE0DA: 'button_zl', 0xE0DB: 'button_zr'}
GAME = {0xE004: 'R', 0xE005: 'ZR', 0xE006: 'L', 0xE007: 'ZL', 0xE008: '+', 0xE009: '-', 0xE00A: '(R', 0xE00B: '(L', 0xE00E: 'vR',
        0xE00F: 'vL', 0xE0D8: 'L', 0xE0D9: 'R', 0xE0DA: 'ZL', 0xE0DB: 'ZR'}


# ---- the game's archive (CRI CPK) and its packages ----
def utf(data, base):
    if data[base:base + 4] != b'@UTF':
        m, out = 0x655F, bytearray(len(data) - base)
        for i, x in enumerate(data[base:]):
            out[i] = x ^ (m & 0xFF); m = m * 0x4115 & 0xFFFF
        data = data[:base] + bytes(out)
    t = base + 8
    _, _, rows_off, str_off, data_off, _, ncols, rowlen, nrows = struct.unpack_from('>BBHIIIHHI', data, t)
    size = {0: 'B', 1: 'b', 2: 'H', 3: 'h', 4: 'I', 5: 'i', 6: 'Q', 7: 'q', 8: 'f', 10: 'I', 11: 'Q'}
    text = lambda o: data[t + str_off + o:data.index(b'\0', t + str_off + o)].decode('utf-8', 'replace')
    p, cols = t + 24, []
    for _ in range(ncols):
        f, n = data[p], text(struct.unpack_from('>I', data, p + 1)[0]); p += 5; k = None
        if f & 0xF0 == 0x30:
            k, = struct.unpack_from('>' + size[f & 15], data, p); p += struct.calcsize('>' + size[f & 15])
        cols.append((n, f & 15, f & 0xF0, k))
    rows = []
    for r in range(nrows):
        q, row = t + rows_off + r * rowlen, {}
        for n, ty, st, k in cols:
            if st == 0x50:
                k, = struct.unpack_from('>' + size[ty], data, q); q += struct.calcsize('>' + size[ty])
            row[n] = text(k) if ty == 10 and k is not None and st in (0x30, 0x50) else k
        rows.append(row)
    return rows


def files(cpk, names):
    out = {}
    with open(cpk, 'rb') as f:
        h = utf(f.read(0x2000), 16)[0]; f.seek(h['TocOffset']); toc = f.read(h['TocSize'])
        base = min(h['TocOffset'], h['ContentOffset'])
        for r in utf(toc, 16):
            if r['FileName'] in names:
                f.seek(base + r['FileOffset']); b = f.read(r['FileSize'])
                out[r['FileName']] = zlib.decompress(b[16:]) if b[3:8] == b'WESYS' else b
    return out


def lzss(d):
    """Konami's packing (LZSS: 4096 bytes back, 3-18 long), flag bit 1: a plain byte. Longest match by 3-byte chains."""
    out, i, n, heads, prev = bytearray(), 0, len(d), {}, [0] * len(d)
    def add(j):
        if j + 2 < n:
            k = d[j:j + 3]; prev[j] = heads.get(k, -1); heads[k] = j
    def match(j):
        best, at = 0, 0
        c, tries = heads.get(d[j:j + 3], -1) if j + 2 < n else -1, 0
        while c >= 0 and j - c <= 4095 and tries < 96:
            l = 0
            while l < 18 and j + l < n and d[c + l] == d[j + l]: l += 1
            if l > best: best, at = l, c
            if l == 18: break
            c = prev[c]; tries += 1
        return best, at
    items = []
    while i < n:
        l, at = match(i)
        if l >= 3:
            add(i); l2 = match(i + 1)[0] if l < 18 else 0  # one byte later a longer one: a plain byte first
            if l2 > l: items.append(d[i]); i += 1; continue
            items.append((at, l))
            for j in range(i + 1, i + l): add(j)
            i += l
        else:
            items.append(d[i]); add(i); i += 1
    for k in range(0, len(items), 8):
        flags, body = 0, bytearray()
        for b, x in enumerate(items[k:k + 8]):
            if isinstance(x, int): flags |= 1 << b; body.append(x)
            else:
                p = (x[0] + 0xFEE) & 4095; body += bytes((p & 255, p >> 4 & 0xF0 | x[1] - 3))
        out.append(flags); out += body
    return bytes(out)


def unlzss(s, n):
    ring, w, out, i = bytearray(4096), 0xFEE, bytearray(), 0
    while len(out) < n:
        f = s[i]; i += 1
        for b in range(8):
            if len(out) >= n: break
            if f >> b & 1: run = [s[i]]; i += 1; out += bytes(run); ring[w] = run[0]; w = w + 1 & 4095
            else:
                p, l = s[i] | (s[i + 1] & 0xF0) << 4, (s[i + 1] & 15) + 3; i += 2
                for k in range(l): x = ring[p + k & 4095]; out.append(x); ring[w] = x; w = w + 1 & 4095
    return bytes(out[:n])


def texture(pkg):
    t = pkg.index(b'TXP2'); u = lambda o: struct.unpack_from('>I', pkg, o)[0]
    e = t + u(t + 0x1C); at = t + u(e + 8); raw, packed = u(at), u(at + 4)
    d = unlzss(pkg[at + 8:at + 8 + packed], raw)
    return at, d[:64], struct.unpack_from('>HH', d, 16), d


# ---- drawing ----
def visible(im): return im.getchannel('A').getbbox()


def put(im, size, box):
    """The visible part scaled evenly to fit box, in its middle."""
    im = im.crop(visible(im)); s = min((box[2] - box[0]) / im.width, (box[3] - box[1]) / im.height)
    n = (max(1, round(im.width * s)), max(1, round(im.height * s))); im = im.resize(n, Image.LANCZOS)
    o = Image.new('RGBA', size); o.alpha_composite(im, (round((box[0] + box[2] - n[0]) / 2), round((box[1] + box[3] - n[1]) / 2)))
    return o


def backed(im):
    """Kenney's white picture on a dark shape: its holes filled, a rim around it."""
    pad = 10; big = Image.new('RGBA', (im.width + 2 * pad, im.height + 2 * pad)); big.alpha_composite(im, (pad, pad))
    solid = big.getchannel('A').point(lambda v: 255 if v > 96 else 0)
    outside = solid.copy(); ImageDraw.floodfill(outside, (0, 0), 128)
    shape = outside.point(lambda v: 0 if v == 128 else 255).filter(ImageFilter.MaxFilter(13)).filter(ImageFilter.GaussianBlur(1.2))
    o = Image.new('RGBA', big.size, (38, 40, 46, 0)); o.putalpha(shape); o.alpha_composite(big); return o


def drawn(name, size, box):
    """The game's own look, with the Switch's names: a light plate or a dark stick, 8 times the size, then reduced."""
    k = 8; W, H = size[0] * k, size[1] * k; im = Image.new('RGBA', (W, H)); d = ImageDraw.Draw(im)
    x0, y0, x1, y1 = (v * k for v in box); rim, inner, plate, ink = (150, 150, 150, 255), (70, 70, 70, 255), (222, 222, 222, 255), (40, 40, 40, 255)
    def word(t, px, colour, cx, cy):
        f = ImageFont.load_default(px * k); b = d.textbbox((0, 0), t, font=f, stroke_width=k * 2 // 3)
        d.text((cx - (b[0] + b[2]) / 2, cy - (b[1] + b[3]) / 2), t, font=f, fill=colour, stroke_width=k * 2 // 3, stroke_fill=colour)
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    if name[0] in '(v':
        top = y0 + (3 * k if name[0] == 'v' else 0); r = min(x1 - x0, y1 - top) / 2; cy = top + r if name[0] == '(' else (top + y1) / 2
        d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=rim); d.ellipse((cx - r + 2 * k, cy - r + 2 * k, cx + r - 2 * k, cy + r - 2 * k), fill=(92, 92, 92, 255))
        word(name[1], 12, (255, 255, 255, 255), cx, cy)
        if name[0] == 'v': d.polygon([(cx - 5 * k, y0), (cx + 5 * k, y0), (cx, y0 + 5 * k)], fill=(255, 196, 0, 255))
    elif name in '+-':
        r = min(x1 - x0, y1 - y0) / 2
        for q, c in ((0, rim), (1.6 * k, inner), (2.6 * k, plate)): d.ellipse((cx - r + q, cy - r + q, cx + r - q, cy + r - q), fill=c)
        a, b = 5.5 * k, 1.3 * k; d.rectangle((cx - a, cy - b, cx + a, cy + b), fill=ink)
        if name == '+': d.rectangle((cx - b, cy - a, cx + b, cy + a), fill=ink)
    else:
        left = name.endswith('L'); big = 10 * k
        for q, c in ((0, rim), (1.6 * k, inner), (2.6 * k, plate)):  # one corner rounder, as the shoulder's
            b = (x0 + q, y0 + q, x1 - q, y1 - q); m = Image.new('L', (W, H)); g = ImageDraw.Draw(m); g.rounded_rectangle(b, 4 * k, fill=255)
            cut = (b[0], b[1], b[0] + big, b[1] + big) if left else (b[2] - big, b[1], b[2], b[1] + big); g.rectangle(cut, fill=0)
            g.pieslice((b[0], b[1], b[0] + 2 * big, b[1] + 2 * big) if left else (b[2] - 2 * big, b[1], b[2], b[1] + 2 * big), 180 if left else 270, 270 if left else 360, fill=255)
            im.paste(c, (0, 0), m)
        word(name, 14 if len(name) == 1 else 13, ink, cx, cy)
    return im.resize(size, Image.BOX)


def diagram(size):
    """Command Configuration: the eight boxes where the game writes its actions, the Pro Controller, a line from each box."""
    im = Image.new('RGBA', size); d = ImageDraw.Draw(im); a = json.loads((ART / 'anchors.json').read_text())['controls']
    pad = Image.open(ART / 'pro_controller_angled.png').convert('RGBA'); v = visible(pad); pad = pad.crop(v); s = 392 / pad.width
    ox, oy = 374, 76; im.alpha_composite(calm(pad.resize((392, round(pad.height * s)), Image.LANCZOS)), (ox, oy))
    at = lambda n: (round(ox + (a[n][0] - v[0]) * s), round(oy + (a[n][1] - v[1]) * s))
    for y in (30, 100, 170, 240):
        for x in (31, 836): d.rectangle((x, y, x + 272, y + 57), fill=(246, 246, 246, 255))
    zl, l, zr, r, bx, by, ba, bb = map(at, ('ZL', 'L', 'ZR', 'R', 'X', 'Y', 'A', 'B')); e = 16
    for path in ([(304, 59), (318, 59), (318, 45), (zr[0], 45), (zr[0], zr[1] - 8)], [(304, 129), (333, 129), (333, 65), (641, 65), (641, r[1]), (r[0] - 10, r[1])],
                 [(304, 199), (348, 199), (348, zl[1]), (zl[0] - 14, zl[1])], [(304, 269), (363, 269), (363, l[1]), (l[0] - 10, l[1])],
                 [(836, 59), (777, 59), (777, 129), (by[0], 129), (by[0], by[1] - e)], [(836, 129), (792, 129), (792, bx[1]), (bx[0] + e, bx[1])],
                 [(836, 199), (792, 199), (792, ba[1]), (ba[0] + e, ba[1])], [(836, 269), (777, 269), (777, bb[1]), (bb[0] + e, bb[1])]):
        for p, q in zip(path, path[1:]): d.rectangle((min(p[0], q[0]), min(p[1], q[1]), max(p[0], q[0]) + 1, max(p[1], q[1]) + 1), fill=(255, 255, 255, 255))
        x, y = path[-1]; d.ellipse((x - 3, y - 3, x + 4, y + 4), fill=(255, 255, 255, 255))
    return im


def calm(im, step=8):
    """Fewer shades (the packed picture must fit where the game's was), nothing under the transparent parts; a little lighter."""
    px = [(0, 0, 0, 0) if p[3] < 10 else tuple(min(255, (int(c * 1.15) + 10) // step * step) for c in p[:3]) + (255 if p[3] > 246 else p[3] // 8 * 8,) for p in im.get_flattened_data()]
    im = im.copy(); im.putdata(px); return im


def sides(size, old):
    """Select Sides: a shade, an outline and the controller, each in the middle of the game's own."""
    im = Image.new('RGBA', size); pad = Image.open(ART / 'pro_controller_angled.png').convert('RGBA'); pad = pad.crop(visible(pad))
    parts = [(0, 0, 118, 84), (118, 0, 236, 84), (0, 84, 118, 168)]; boxes = []
    for p in parts:
        b = old.crop(p).getchannel('A').point(lambda v: 255 if v > 16 else 0).getbbox(); boxes.append((b[0] + p[0], b[1] + p[1], b[2] + p[0], b[3] + p[1]))
    w = boxes[2][2] - boxes[2][0]; h = round(pad.height * w / pad.width); small = pad.resize((w, h), Image.LANCZOS)
    mid = lambda b, n: (round((b[0] + b[2] - n[0]) / 2), round((b[1] + b[3] - n[1]) / 2))
    colour = old.getpixel(((boxes[0][0] + boxes[0][2]) // 2, (boxes[0][1] + boxes[0][3]) // 2))
    shade = Image.new('RGBA', (w, h), colour[:3] + (0,)); shade.putalpha(small.getchannel('A').point(lambda v: v * colour[3] // 255)); im.alpha_composite(shade, mid(boxes[0], (w, h)))
    k = 4; m = Image.new('L', ((w + 16) * k, (h + 16) * k)); m.paste(pad.getchannel('A').resize((w * k, h * k), Image.LANCZOS), (8 * k, 8 * k))
    ring = Image.composite(Image.new('L', m.size, 0), m.filter(ImageFilter.MaxFilter(8 * k + 1)), m).resize((w + 16, h + 16), Image.BOX)
    line = Image.new('RGBA', ring.size, (255, 255, 255, 0)); line.putalpha(ring); im.alpha_composite(line, mid(boxes[1], line.size))
    im.alpha_composite(calm(small, 4), mid(boxes[2], (w, h))); return im


def main():
    game = Path(sys.argv[1]); preview = Path(sys.argv[sys.argv.index('--preview') + 1]) if '--preview' in sys.argv else None
    f = files(game / 'dt11_x36.cpk', ('ext_fnt.bin', 'keyConfig.bin', 'sideSelectX36.bin'))
    font = f['ext_fnt.bin']; w = font.index(b'WFNT'); count, pal_at, rec_at = struct.unpack_from('>III', font, w + 12)
    pal = [tuple(font[w + pal_at + 4 * i:w + pal_at + 4 * i + 4]) for i in range(256)]; rec, users = {}, [set() for _ in range(256)]
    for i in range(count):
        r = struct.unpack_from('>I8BI', font, w + rec_at + 16 * i); c = (r[0] >> 16 & 15) << 12 | (r[0] >> 8 & 63) << 6 | r[0] & 63
        rec[c] = (r[3], r[4], w + r[9])
        for x in font[rec[c][2]:rec[c][2] + r[3] * r[4]]: users[x].add(c)
    old = lambda c: (lambda W, H, o: (lambda im: (im.putdata([pal[x] for x in font[o:o + W * H]]), im)[1])(Image.new('RGBA', (W, H))))(*rec[c])
    out = ['// Made by tools/pes18_prompt_art.py from tools/prompt_art (CC0: Kenney; the angled Pro Controller) and its own drawing: no art of the game.', '']
    sheets = []
    def bytes_of(name, b):
        out.append('constexpr uint8_t %s[%d] = {' % (name, len(b))); out.extend('  ' + ','.join(map(str, b[i:i + 40])) + ',' for i in range(0, len(b), 40)); out.append('};')
    for style, table in (('Switch', KENNEY), ('Game', GAME)):
        new = {}
        for c, n in table.items():
            W, H, _ = rec[c]; box = visible(old(c))
            if style == 'Switch':
                src = Image.open(ART / 'kenney' / ('switch_%s.png' % n)).convert('RGBA'); new[c] = put(backed(src), (W, H), (0, 0, W, H) if W == H else box)
            else: new[c] = drawn(n, (W, H), box)
        free = [i for i in range(256) if users[i] <= set(table)]  # colours only the replaced pictures use
        px = [p for im in new.values() for p in im.get_flattened_data() if p[3]]; patch = {}
        # the free entries: the most frequent colours (4 bits a channel) the palette lacks, each the mean of its pixels
        near = lambda p, P: min(range(len(P)), key=lambda i: sum((a - b) ** 2 for a, b in zip(p, P[i])) if P[i][3] or not p[3] else 1 << 30)
        cells = {}
        for p in px: cells.setdefault(tuple(v >> 4 for v in p), []).append(p)
        P = [pal[i] if i not in free else (0, 0, 0, 0) for i in range(256)]; spare = list(free)
        for q in sorted(cells.values(), key=len, reverse=True):
            if not spare: break
            m = tuple(round(sum(p[k] for p in q) / len(q)) for k in range(4))
            if sum((a - b) ** 2 for a, b in zip(m, P[near(m, P)])) > 60: i = spare.pop(0); P[i] = m; patch[i] = m
        memo, blob, recs, worst = {}, bytearray(), [], 0
        clear = next(i for i in range(256) if P[i][3] == 0 and i not in patch)
        for c, im in new.items():
            recs.append((c, rec[c][0], rec[c][1], rec[c][2], len(blob)))
            for p in im.get_flattened_data():
                if p not in memo: memo[p] = near(p, P) if p[3] else clear
                blob.append(memo[p]); worst = max(worst, max(abs(a - b) for a, b in zip(p, P[memo[p]])) if p[3] else 0)
        print(style, len(new), 'pictures,', len(free), 'free colours,', len(patch), 'used, worst difference', worst)
        out.append('constexpr FontPicture kFont%s[%d] = {  // code, width, height, place in the file, place in the pixels' % (style, len(recs))); out.extend('  {0x%X, %d, %d, %d, %d},' % r for r in recs); out.append('};')
        out.append('constexpr FontColour kFont%sColours[%d] = {' % (style, len(patch))); out.append('  ' + ' '.join('{%d, {%d, %d, %d, %d}},' % ((i,) + m) for i, m in patch.items())); out.append('};')
        bytes_of('kFont%sPixels' % style, blob)
        q = dict(zip(new, recs)); s = Image.new('RGBA', (len(new) * 40, 150), (30, 34, 40, 255)); ImageDraw.Draw(s).rectangle((0, 50, s.width, 100), fill=(235, 235, 235, 255)); ImageDraw.Draw(s).rectangle((0, 100, s.width, 150), fill=(40, 90, 170, 255))
        for i, (c, W, H, _, o) in enumerate(recs):
            g = Image.new('RGBA', (W, H)); g.putdata([P[x] for x in blob[o:o + W * H]])
            for r in range(3): s.alpha_composite(g, (4 + i * 40, 12 + 50 * r))
        sheets.append(s.resize((s.width * 2, 300), 0))
    out.append('constexpr uint32_t kFontSize = %d, kFontCrc = 0x%08X, kFontPalette = %d;' % (len(font), zlib.crc32(font), w + pal_at))
    for name, key, make in (('KeyConfig', 'keyConfig.bin', diagram), ('SideSelect', 'sideSelectX36.bin', None)):
        pkg = f[key]; at, head, (W, H), d = texture(pkg); was = Image.frombytes('RGBA', (W, H), d[64:], 'raw', 'ARGB')
        im = make((W, H)) if make else sides((W, H), was)
        raw = head + b''.join(bytes((p[3], p[0], p[1], p[2])) if p[3] else b'\0\0\0\0' for p in im.get_flattened_data()); raw += bytes(len(d) - len(raw)); z = lzss(raw)
        assert unlzss(z, len(raw)) == raw and len(raw) == len(d)
        print(name, (W, H), 'packed', len(z), 'whole file', at + 8 + len(z), 'of', len(pkg))
        out.append('constexpr uint32_t k%sSize = %d, k%sCrc = 0x%08X, k%sAt = %d, k%sRaw = %d;' % (name, len(pkg), name, zlib.crc32(pkg), name, at, name, len(raw))); bytes_of('k%sPacked' % name, z); sheets.append(im)
    (ROOT / 'app/src/pes18_prompt_art.inc').write_text('\n'.join(out) + '\n', encoding='utf-8', newline='\n')
    if preview:
        W = max(s.width for s in sheets); im = Image.new('RGBA', (W, sum(s.height + 10 for s in sheets)), (70, 110, 70, 255)); y = 0
        for s in sheets: im.alpha_composite(s, (0, y)); y += s.height + 10
        im.convert('RGB').save(preview / 'prompt_art.png')


main()
