#!/usr/bin/env python3
"""El fondo y el icono del lanzador, dibujados aqui (sin marcas ni imagenes del juego): python tools/android/make_art.py"""
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

RES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../android/app/src/main/res")
RED = np.array([255, 59, 48], float)


def background(w=1920, h=1080):
    y, x = np.mgrid[0:h, 0:w].astype(float)
    horizon = h * 0.46
    img = np.zeros((h, w, 3))
    t = np.clip(y / horizon, 0, 1)[..., None]
    img += (1 - t) * np.array([6, 7, 14]) + t * np.array([34, 16, 24])
    # Grada: puntos de publico, mas densos cerca del cesped.
    rng = np.random.default_rng(18)
    crowd = rng.random((h, w)) ** 14 * np.clip((y - h * 0.2) / (horizon - h * 0.2), 0, 1) * (y < horizon)
    img += crowd[..., None] * np.array([150, 120, 125])
    # Cesped en perspectiva, con franjas de corte.
    depth = np.maximum(y - horizon, 1e-3)
    z, px = 260 / depth, (x - w / 2) / depth
    stripes = (np.floor(z * 9) % 2) * 0.16 + 0.84
    light = np.clip(1.15 - 0.35 * np.abs(px), 0.35, 1.2) * np.clip(0.45 + depth / h, 0, 1)
    grass = np.stack([18 * light, 74 * light, 38 * light], -1) * stripes[..., None]
    pitch = (y > horizon)[..., None]
    img = np.where(pitch, grass, img)
    # Lineas: medio campo y circulo central.
    line = np.zeros((h, w))
    line += np.exp(-((z - 0.95) / (0.0035 + 0.004 * z)) ** 2)
    r = np.hypot(px * 1.0, (z - 0.95) * 1.9)
    line += np.exp(-((r - 0.75) / 0.016) ** 2)
    img += (np.clip(line, 0, 1) * (y > horizon))[..., None] * 120
    # Focos y un barrido rojo.
    for cx in (0.08, 0.36, 0.64, 0.92):
        d = np.hypot(x - cx * w, (y - h * 0.13) * 1.3)
        img += (np.exp(-d / 26) * 255 + np.exp(-d / 210) * 62)[..., None] * np.array([1, .95, .9])
    sweep = np.exp(-((y - (h * 0.98 - (x / w) ** 1.6 * h * 0.62)) / (16 + 60 * x / w)) ** 2) * np.clip(x / w * 1.3 - .2, 0, 1)
    img += sweep[..., None] * RED * 0.55
    vignette = 1 - 0.45 * ((x / w - .5) ** 2 + (y / h - .5) ** 2) * 2
    return Image.fromarray(np.clip(img * vignette[..., None], 0, 255).astype("uint8"))


def ball(size, scale=0.72):
    """Un balon clasico (icosaedro truncado) sobre transparente."""
    s = size * 2
    phi = (1 + 5 ** .5) / 2
    centres = np.array([(0, a, b * phi) for a in (-1, 1) for b in (-1, 1)] + [(a, b * phi, 0) for a in (-1, 1) for b in (-1, 1)]
                       + [(b * phi, 0, a) for a in (-1, 1) for b in (-1, 1)]) / math.hypot(1, phi)
    ax, ay = 0.42, -0.36
    rot = np.array([[math.cos(ay), 0, math.sin(ay)], [0, 1, 0], [-math.sin(ay), 0, math.cos(ay)]]) @ np.array(
        [[1, 0, 0], [0, math.cos(ax), -math.sin(ax)], [0, math.sin(ax), math.cos(ax)]])
    centres = centres @ rot.T
    y, x = np.mgrid[0:s, 0:s].astype(float)
    r = s * scale / 2
    nx, ny = (x - s / 2 + .5) / r, (y - s / 2 + .5) / r
    d2 = nx ** 2 + ny ** 2
    nz = np.sqrt(np.clip(1 - d2, 0, 1))
    dots = np.stack([nx, ny, nz], -1) @ centres.T
    order = np.sort(dots, -1)
    penta = order[..., -1] > 0.925
    seam = (order[..., -1] - order[..., -2] < 0.022) & ~penta
    shade = np.clip(0.35 + 0.75 * (nx * -.35 + ny * -.55 + nz * .75), 0.12, 1.05)
    col = np.full((s, s, 3), 246.0)
    col[seam] = 120
    col[penta] = (214, 26, 24)
    out = np.dstack([np.clip(col * shade[..., None], 0, 255), np.clip((1 - np.sqrt(d2)) * r + .5, 0, 1) * 255]).astype("uint8")
    return Image.fromarray(out, "RGBA").resize((size, size), Image.LANCZOS)


def icon_back(size):
    y, x = np.mgrid[0:size, 0:size].astype(float) / size
    base = (1 - y)[..., None] * np.array([48, 10, 16]) + y[..., None] * np.array([10, 9, 15])
    sweep = np.exp(-((y - (1.05 - x * .75)) / .11) ** 2)[..., None]
    return Image.fromarray(np.clip(base + sweep * RED * .75, 0, 255).astype("uint8")).convert("RGBA")


def save(image, folder, name, **kw):
    path = os.path.join(RES, folder)
    os.makedirs(path, exist_ok=True)
    image.save(os.path.join(path, name), **kw)


if __name__ == "__main__":
    save(background(), "drawable-nodpi", "background.jpg", quality=88)
    save(ball(320, .96), "drawable-nodpi", "logo.png")
    save(icon_back(432), "drawable-nodpi", "ic_back.png")
    save(ball(432, .56), "drawable-nodpi", "ic_front.png")
    legacy = icon_back(192)
    legacy.alpha_composite(ball(192, .8))
    mask = Image.new("L", (768, 768))
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, 767, 767), 160, 255)
    legacy.putalpha(mask.resize((192, 192), Image.LANCZOS))
    save(legacy, "mipmap-xxxhdpi", "ic_launcher.png")
