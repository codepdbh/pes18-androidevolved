#!/usr/bin/env python3
"""PES18-NX (2026-12-18): find one-frame flicker in a consecutive-frame video (banjo_video_s / banjo_video_frames:
capturas/video_<s>s.rgba + .txt "width height fps frames").

A frame is flagged when it differs from both neighbours in a 16x16 tile while the neighbours agree there (the tile
goes A -> B -> A): a flash, a stale texture for one frame, a broken triangle. Slow animation and camera moves change
the neighbours too and are not flagged. Each flagged frame is saved beside the video as flick_<n>.jpg (previous,
flagged and next frame side by side, the flagged tiles outlined).

  python tools/pes18_flicker_scan.py capturas/video_150s.rgba [--tile-threshold 40] [--max-save 24]
Run with out/venv/Scripts/python.exe (numpy, Pillow).
"""
import argparse
import os
import sys

import numpy as np
from PIL import Image, ImageDraw


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('video')
    ap.add_argument('--tile-threshold', type=float, default=40.0, help='mean abs difference of a tile (0-255)')
    ap.add_argument('--agree', type=float, default=0.35, help='neighbours agree: their difference below this share')
    ap.add_argument('--max-save', type=int, default=24)
    a = ap.parse_args()
    w, h, fps, n = open(a.video[:-5] + '.txt').read().split()
    w, h, n = int(w), int(h), int(n)
    raw = np.fromfile(a.video, dtype=np.uint8)
    n = min(n, raw.size // (w * h * 4))
    frames = raw[: n * w * h * 4].reshape(n, h, w, 4)[..., :3]
    t = 16
    th, tw = h // t, w // t

    def tiles(f):
        return f[: th * t, : tw * t].astype(np.int16)

    def tile_diff(x, y):
        d = np.abs(tiles(x) - tiles(y)).mean(axis=2)
        return d.reshape(th, t, tw, t).mean(axis=(1, 3))

    flagged = []
    for i in range(1, n - 1):
        d0 = tile_diff(frames[i - 1], frames[i])
        d1 = tile_diff(frames[i], frames[i + 1])
        dn = tile_diff(frames[i - 1], frames[i + 1])
        m = (d0 > a.tile_threshold) & (d1 > a.tile_threshold) & (dn < a.agree * np.minimum(d0, d1))
        if m.any():
            flagged.append((i, m))
    out_dir = os.path.dirname(os.path.abspath(a.video))
    print(f'{os.path.basename(a.video)}: {n} frames {w}x{h} at {float(fps):.1f} fps; {len(flagged)} flagged')
    for k, (i, m) in enumerate(flagged):
        ys, xs = np.nonzero(m)
        print(f'  frame {i}: {m.sum()} tiles, box x {xs.min() * t}-{(xs.max() + 1) * t} y {ys.min() * t}-{(ys.max() + 1) * t}')
        if k < a.max_save:
            strip = Image.new('RGB', (w * 3, h))
            for j, f in enumerate((frames[i - 1], frames[i], frames[i + 1])):
                strip.paste(Image.fromarray(np.ascontiguousarray(f)), (j * w, 0))
            d = ImageDraw.Draw(strip)
            for y, x in zip(ys, xs):
                d.rectangle([w + x * t, y * t, w + x * t + t - 1, y * t + t - 1], outline=(255, 0, 255))
            strip.save(os.path.join(out_dir, f'flick_{i:04d}.jpg'), quality=88)
    return 0


if __name__ == '__main__':
    sys.exit(main())
