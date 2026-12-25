#!/usr/bin/env python3
"""Texturas del mapa nativo (originales, generadas con numpy). Uso: python3 tools/texgen/gen.py [nombre...]
Escribe data/native/textures/<n>_c.jpg (color sRGB con cavidades) y <n>_n.jpg (R,G = normal, B = rugosidad).
Todas son periódicas. Tras cambiarlas conviene repetir `arena_bake` (el rebote usa el color medio)."""
import os, sys
import numpy as np
from PIL import Image

S = 1024
OUT = os.path.join(os.path.dirname(__file__), '..', '..', 'data', 'native', 'textures')
Y, X = np.mgrid[0:S, 0:S].astype(np.float32) / S


def noise(seed, lo, hi, ax=1.0, ay=1.0, p=1.0):
    """Ruido periódico entre las frecuencias lo..hi (ciclos por textura), anisótropo con ax, ay. Media 0, desviación 1."""
    r = np.random.default_rng(seed)
    f = np.fft.fftfreq(S) * S
    k = np.hypot(f[None, :] * ax, f[:, None] * ay)
    m = np.where((k >= lo) & (k <= hi), 1.0 / np.maximum(k, 1) ** p, 0)
    n = np.fft.ifft2(np.fft.fft2(r.standard_normal((S, S))) * m).real
    return ((n - n.mean()) / n.std()).astype(np.float32)


def blur(a, s):
    f = np.fft.fftfreq(S) * S
    k = np.exp(-2 * (np.pi * s / S) ** 2 * (f[None, :] ** 2 + f[:, None] ** 2))
    return np.fft.ifft2(np.fft.fft2(a) * k).real.astype(np.float32)


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def box(x0, y0, x1, y1, r=0.0):
    """Distancia con signo (en fracción de textura) a un rectángulo redondeado; negativa dentro. Periódica."""
    cx, cy, w, h = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2 - r, (y1 - y0) / 2 - r
    dx = np.abs((X - cx + 0.5) % 1 - 0.5) - w
    dy = np.abs((Y - cy + 0.5) % 1 - 0.5) - h
    return np.hypot(np.maximum(dx, 0), np.maximum(dy, 0)) + np.minimum(np.maximum(dx, dy), 0) - r


def dots(pts, r):
    d = np.full((S, S), 9.0, np.float32)
    for (x, y) in pts:
        d = np.minimum(d, np.hypot((X - x + 0.5) % 1 - 0.5, (Y - y + 0.5) % 1 - 0.5))
    return 1 - ss(r * 0.75, r, d)


def scratches(seed, n, lmin, lmax, wid=0.8, ang=None):
    r = np.random.default_rng(seed)
    a = np.zeros((S, S), np.float32)
    for _ in range(n):
        x, y, t = r.random() * S, r.random() * S, (r.random() * np.pi if ang is None else ang + r.normal() * 0.25)
        L = r.uniform(lmin, lmax) * S
        k = np.arange(0, L, 0.5)
        c = r.normal() * 0.0008
        px, py = x + np.cos(t + c * k) * k, y + np.sin(t + c * k) * k
        v = np.sin(np.pi * k / L) * r.uniform(0.3, 1)
        np.maximum.at(a, (py.astype(int) % S, px.astype(int) % S), v.astype(np.float32))
    return np.clip(blur(a, wid) * 2.5 * wid, 0, 1)


def mix(a, b, m):
    m = m[..., None] if np.ndim(m) == 2 else m
    return np.asarray(a, np.float32) * (1 - m) + np.asarray(b, np.float32) * m


def save(name, col, h, rough, depth):
    """h en unidades de 1/1000 de la textura; depth ajusta la fuerza del relieve."""
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * depth
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * depth
    l = np.sqrt(gx * gx + gy * gy + 1)
    cav = np.clip((h - blur(h, 6)) * 0.16, -0.5, 0.12) + np.clip((h - blur(h, 24)) * 0.05, -0.25, 0.06)
    col = np.clip(col * (1 + cav)[..., None], 0, 1)
    n = np.stack([-gx / l * 0.5 + 0.5, -gy / l * 0.5 + 0.5, np.clip(rough, 0.04, 1)], -1)
    Image.fromarray((col * 255 + 0.5).astype(np.uint8)).save(f'{OUT}/{name}_c.jpg', quality=90, subsampling=0)
    Image.fromarray((np.clip(n, 0, 1) * 255 + 0.5).astype(np.uint8)).save(f'{OUT}/{name}_n.jpg', quality=90, subsampling=0)
    print(name, 'color medio', (col.mean((0, 1))).round(3), 'rugosidad', float(np.mean(rough).round(2)))


def panel(h, d, gap, bevel, depth):
    """Placa: dentro de la distancia d < 0 sube con un bisel; el hueco queda hundido `depth`."""
    return h - depth * ss(-gap - bevel, -gap, d)


def floor():
    # 4 m: losas de hormigón técnico de 2 m con una franja de rejilla y pernos
    h = np.zeros((S, S), np.float32)
    tone = np.zeros((S, S), np.float32)
    cells = [(0, 0, .5, .5), (.5, 0, 1, .5), (0, .5, .5, 1), (.5, .5, .75, 1), (.75, .5, 1, 1)]
    seam = np.full((S, S), 9.0, np.float32)
    for i, c in enumerate(cells):
        d = box(*c, 0.006)
        seam = np.minimum(seam, np.abs(np.where(d < 0, d, 9)))
        tone += np.where(d < 0, [0.0, 0.035, -0.03, 0.02, -0.045][i], 0)
    h -= 7 * (1 - ss(0.0025, 0.0055, seam))
    big, mid, fine = noise(1, 1, 6), noise(2, 8, 60), noise(3, 90, 420, p=0.3)
    pores = ss(1.9, 2.6, noise(4, 120, 300, p=0))
    h += fine * 0.16 + mid * 0.22 - pores * 1.6
    pts = [(x + a, y + b) for x in (0, .5) for y in (0, .5) for a in (.03, .47) for b in (.03, .47)]
    b1, b2 = dots(pts, 0.0095), dots(pts, 0.0058)
    h += -3.0 * b1 + 2.4 * b2
    g = 0.47 + tone + big * 0.016 + mid * 0.014 + fine * 0.012 - pores * 0.10
    col = np.stack([g * 1.015, g, g * 0.975], -1)
    grime = ss(0.2, 2.2, noise(5, 2, 40, p=1.1) + 1.1 * (1 - ss(0.0, 0.05, seam)))
    col = mix(col, col * np.array([0.62, 0.6, 0.57]), grime * 0.75)
    wear = ss(1.0, 2.4, noise(6, 3, 24)) * 0.5
    col = mix(col, col * 1.13, wear)
    sc = scratches(7, 70, 0.03, 0.25)
    col = mix(col, [0.66, 0.65, 0.63], sc * 0.35)
    col = mix(col, [0.30, 0.31, 0.33], b1 * 0.8)
    rough = 0.72 + grime * 0.12 - wear * 0.32 + mid * 0.03 - b2 * 0.3
    save('floor', col, h, rough, 0.75)


def wall():
    # 4 m: placas pintadas con rebaje, nervios horizontales y una banda técnica
    h = np.zeros((S, S), np.float32)
    tone = np.zeros((S, S), np.float32)
    edge = np.full((S, S), 9.0, np.float32)
    P = [(0, 0, .5, .34), (.5, 0, 1, .34), (0, .34, .25, .44), (.25, .34, .75, .44), (.75, .34, 1, .44), (0, .44, .34, 1), (.34, .44, .66, 1), (.66, .44, 1, 1)]
    T = [0.01, -0.012, -0.05, -0.035, -0.05, 0.0, 0.022, -0.01]
    for c, t in zip(P, T):
        d = box(*c, 0.008)
        edge = np.minimum(edge, np.abs(np.where(d < 0, d, 9)))
        tone += np.where(d < 0, t, 0)
    h -= 8 * (1 - ss(0.002, 0.007, edge))
    # rebajes interiores
    for c in [(.05, .06, .45, .28), (.55, .06, .95, .28), (.04, .52, .30, .92), (.70, .52, .96, .92)]:
        d = box(*c, 0.02)
        h -= 4.0 * (1 - ss(-0.006, 0.004, d))
        tone += np.where(d < 0, -0.018, 0)
    # rejilla de ventilación
    v = box(.40, .60, .60, .84, 0.01)
    inside = 1 - ss(-0.004, 0.0, v)
    lam = 0.5 + 0.5 * np.sin(Y * 2 * np.pi * 56)
    h += inside * (-7 + 5.0 * lam)
    # nervios de la banda
    rib = (np.abs(Y - .39) < .035) & (np.abs(X - .5) < .22)
    h += np.where(rib, 2.2 * ss(-0.2, 0.5, np.sin(X * 2 * np.pi * 40)), 0)
    pts = [(x, y) for x in (.02, .48, .52, .98) for y in (.025, .315)] + [(x, y) for x in (.02, .32, .36, .64, .68, .98) for y in (.465, .975)]
    b = dots(pts, 0.0065)
    h += 2.0 * b
    big, mid, fine = noise(11, 1, 5), noise(12, 10, 80), noise(13, 100, 450, p=0.2)
    h += fine * 0.10 + mid * 0.10
    g = 0.50 + tone + big * 0.012 + mid * 0.008 + fine * 0.006
    col = np.stack([g * 0.965, g * 0.995, g * 1.03], -1)
    drip = ss(0.3, 2.4, noise(14, 2, 200, ax=1.0, ay=9.0, p=0.9))
    col = mix(col, col * np.array([0.72, 0.70, 0.66]), drip * 0.55)
    col = mix(col, col * 0.62, (1 - ss(0.0, 0.028, edge)) * ss(-1.0, 1.4, mid) * 0.8)
    chip = ss(2.1, 2.7, noise(15, 14, 140, p=0.7) + 1.7 * (1 - ss(0.004, 0.016, edge)))
    col = mix(col, [0.36, 0.35, 0.35], chip * 0.75)
    h -= chip * 0.7
    col = mix(col, col * 0.42, inside * (1 - lam) * 0.9)
    sc = scratches(16, 40, 0.02, 0.14)
    col = mix(col, [0.62, 0.63, 0.65], sc * 0.35)
    rough = 0.52 + drip * 0.2 + mid * 0.03 - chip * 0.16
    save('wall', col, h, rough, 0.8)


def metal():
    # 2 m: acero cepillado con placas y remaches, aristas gastadas
    h = np.zeros((S, S), np.float32)
    edge = np.full((S, S), 9.0, np.float32)
    tone = np.zeros((S, S), np.float32)
    for c, t in zip([(0, 0, 1, .5), (0, .5, .5, 1), (.5, .5, 1, 1)], [0, .02, -.02]):
        d = box(*c, 0.012)
        edge = np.minimum(edge, np.abs(np.where(d < 0, d, 9)))
        tone += np.where(d < 0, t, 0)
    h -= 6 * (1 - ss(0.0025, 0.009, edge))
    pts = [(x, y) for x in (.035, .2, .35, .5, .65, .8, .965) for y in (.035, .465)] + [(x, y) for x in (.035, .25, .465, .535, .75, .965) for y in (.535, .965)]
    b = dots(pts, 0.010)
    h += 3.2 * b
    brush = noise(21, 4, 500, ax=0.03, ay=1.0, p=0.25)
    big, mid = noise(22, 1, 6), noise(23, 8, 70)
    h += brush * 0.12 + mid * 0.18
    g = 0.40 + tone + brush * 0.013 + big * 0.014 + mid * 0.012
    col = np.stack([g * 0.97, g * 0.995, g * 1.035], -1)
    grime = ss(0.0, 2.2, noise(24, 2, 50, p=1.0) + 1.0 * (1 - ss(0.0, 0.06, edge)))
    col = mix(col, [0.17, 0.165, 0.16], grime * 0.55)
    rust = ss(1.6, 2.6, noise(25, 4, 90, p=0.9) + 0.9 * (1 - ss(0.0, 0.03, edge)))
    col = mix(col, [0.34, 0.22, 0.14], rust * 0.55)
    w = ss(0.4, 1.4, mid) * (1 - ss(0.008, 0.02, edge)) * ss(0.003, 0.006, edge)
    col = mix(col, [0.66, 0.67, 0.69], w * 0.6)
    sc = scratches(26, 120, 0.03, 0.3, ang=0.0)
    col = mix(col, [0.6, 0.61, 0.63], sc * 0.3)
    rough = 0.40 + grime * 0.28 + rust * 0.3 + brush * 0.03 - w * 0.12 - sc * 0.05
    save('metal', col, h, rough, 0.8)


def trim():
    # 2 m: franja de seguridad pintada y descascarillada sobre acero
    big, mid, fine = noise(31, 1, 6), noise(32, 10, 90), noise(33, 100, 450, p=0.2)
    s = np.abs(((X + Y) * 4) % 1 - 0.5) * 2
    s = ss(0.47, 0.53, s + mid * 0.004)
    yel = np.array([0.80, 0.56, 0.10]) * (1 + big * 0.03 + fine * 0.015)[..., None]
    blk = np.array([0.105, 0.108, 0.115]) * (1 + big * 0.05 + fine * 0.04)[..., None]
    col = mix(blk, yel, s)
    chip = ss(1.25, 1.75, noise(34, 6, 160, p=0.75) + 0.25 * noise(35, 1, 4))
    steel = np.array([0.36, 0.36, 0.37]) * (1 + noise(36, 4, 400, ax=0.05) * 0.05)[..., None]
    col = mix(col, steel, chip)
    grime = ss(0.0, 2.4, noise(37, 2, 40, p=1.1))
    col = mix(col, col * np.array([0.5, 0.48, 0.45]), grime * 0.8)
    sc = scratches(38, 70, 0.03, 0.25)
    col = mix(col, [0.5, 0.49, 0.47], sc * 0.45)
    h = fine * 0.1 + mid * 0.12 - chip * 1.6 - sc * 0.8 + s * 0.25
    save('trim', col, h, 0.55 + grime * 0.22 - chip * 0.15, 0.8)


def crate():
    # una cara: contenedor con marco, refuerzos y panel hundido
    d = box(.075, .075, .925, .925, 0.03)
    ed = np.minimum(np.minimum(X, 1 - X), np.minimum(Y, 1 - Y))
    h = -9.0 * (1 - ss(-0.02, 0.0, d)) - 5 * (1 - ss(0.0, 0.012, ed))
    ins = d < -0.02
    ribs = ss(0.25, 0.6, np.sin((X - .5) * 2 * np.pi * 7 + np.pi / 2))
    h += np.where(ins & (np.abs(Y - .5) < .33), 5.0 * ribs * (1 - ss(0.29, 0.33, np.abs(Y - .5))), 0)
    band = box(.05, .455, .95, .545, 0.006)
    h = np.where(band < 0, np.maximum(h, -2.0 + 3 * (1 - ss(-0.008, 0, band))), h)
    lat = np.minimum(box(.2, .43, .28, .57, 0.01), box(.72, .43, .80, .57, 0.01))
    h += 5 * (1 - ss(-0.008, 0.002, lat))
    pts = [(x, y) for x in (.038, .27, .5, .73, .962) for y in (.038, .962)] + [(x, y) for x in (.038, .962) for y in (.27, .73)]
    b = dots(pts, 0.012)
    h += 3 * b
    big, mid, fine = noise(41, 1, 5), noise(42, 10, 90), noise(43, 100, 450, p=0.2)
    h += fine * 0.12 + mid * 0.15
    col = np.array([0.33, 0.37, 0.25]) * (1 + big * 0.035 + mid * 0.025 + fine * 0.02)[..., None]
    col = mix(col, col * 0.82, (d < -0.01).astype(np.float32))
    col = mix(col, [0.20, 0.205, 0.21], (1 - ss(-0.004, 0.0, np.minimum(band, lat))) * 0.75)
    e = np.maximum(1 - ss(0.0, 0.022, np.abs(d + 0.0)), 1 - ss(0.006, 0.03, ed))
    chip = ss(1.7, 2.3, noise(44, 14, 150, p=0.6) + 1.5 * e)
    col = mix(col, [0.42, 0.40, 0.37], chip * 0.8)
    grime = ss(0.0, 2.2, noise(45, 2, 40, p=1.1) + 0.8 * ss(0.6, 1.0, Y))
    col = mix(col, col * np.array([0.55, 0.52, 0.47]), grime * 0.7)
    sc = scratches(46, 60, 0.03, 0.2)
    col = mix(col, [0.52, 0.52, 0.48], sc * 0.4)
    save('crate', col, h, 0.6 + grime * 0.2 - chip * 0.15, 0.8)


def paint():
    # detalle neutro (media clara): se multiplica por el color base de piezas lisas, tubos, soldados y armas
    big, mid, fine = noise(51, 1, 6), noise(52, 8, 70), noise(53, 100, 450, p=0.15)
    g = 0.90 + big * 0.018 + mid * 0.016 + fine * 0.012
    col = np.stack([g, g, g], -1)
    grime = ss(0.3, 2.6, noise(54, 2, 60, p=1.0))
    col = mix(col, col * np.array([0.66, 0.64, 0.60]), grime * 0.7)
    chip = ss(2.0, 2.6, noise(55, 12, 160, p=0.6))
    col = mix(col, [0.60, 0.60, 0.60], chip * 0.7)
    sc = scratches(56, 70, 0.02, 0.18)
    col = mix(col, [1, 1, 1], sc * 0.35)
    h = fine * 0.10 + mid * 0.12 - chip * 0.9 - sc * 0.5
    save('paint', col, h, 0.5 + grime * 0.25 + mid * 0.03 - sc * 0.08, 0.8)


def leaf():
    # follaje: grupos de hojas superpuestas (celdas elípticas al azar)
    r = np.random.default_rng(61)
    h = np.zeros((S, S), np.float32); tone = np.zeros((S, S), np.float32); vein = np.zeros((S, S), np.float32)
    n = 1500
    for i in range(n):
        x, y, t = r.random() * S, r.random() * S, r.random() * 2 * np.pi
        L, W = r.uniform(34, 60), r.uniform(12, 20)
        R = int(L) + 2
        yy, xx = np.mgrid[-R:R + 1, -R:R + 1].astype(np.float32)
        u, v = (xx * np.cos(t) + yy * np.sin(t)) / L, (-xx * np.sin(t) + yy * np.cos(t)) / W
        prof = 1 - np.abs(v) / np.maximum(1 - u * u, 1e-3)
        m = (np.abs(u) < 1) & (prof > 0)
        iy, ix = (np.arange(-R, R + 1) + int(y)) % S, (np.arange(-R, R + 1) + int(x)) % S
        g = np.ix_(iy, ix)
        z = i / n * 14 + 3.0 * np.sqrt(np.maximum(prof, 0)) + u * 1.5
        k = m & (z > h[g] - 2)
        h[g] = np.where(k, z, h[g]); tone[g] = np.where(k, r.uniform(-1, 1), tone[g]); vein[g] = np.where(k, np.exp(-(v * 9) ** 2), vein[g])
    occ = np.clip((h - blur(h, 14)) * 0.10 + 0.75, 0.25, 1.1)
    g = (0.86 + tone * 0.13 + vein * 0.08) * occ
    col = np.stack([g * (1 + tone * 0.08), g, g * (0.86 - tone * 0.05)], -1)
    save('leaf', col, h, 0.55 + tone * 0.08, 0.55)


def snow():
    a, b, c = noise(71, 1, 10, p=1.4), noise(72, 10, 60, p=1.2), noise(73, 120, 500, p=0)
    g = 0.90 + a * 0.02 + b * 0.012 + c * 0.01
    save('snow', np.stack([g * 0.985, g, g * 1.015], -1), a * 1.6 + b * 0.35 + c * 0.08, 0.78 + b * 0.04 - ss(2.2, 3, c) * 0.5, 0.7)


ALL = dict(floor=floor, wall=wall, metal=metal, trim=trim, crate=crate, paint=paint, leaf=leaf, snow=snow)
if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for k in (sys.argv[1:] or ALL):
        ALL[k]()
