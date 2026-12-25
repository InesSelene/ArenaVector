#!/usr/bin/env python3
"""Cielos equirrectangulares del nativo (originales, numpy). Uso: python3 tools/texgen/skies.py [mapa...]
Escribe data/native/skies/<mapa>.jpg (2048x1024, color sRGB; el cénit abajo, como los cielos de la web)."""
import json, os, sys
import numpy as np
from PIL import Image

W, H = 2048, 1024
ROOT = os.path.join(os.path.dirname(__file__), '..', '..')
u = (np.arange(W, dtype=np.float32) + 0.5) / W * 2 * np.pi
el = np.pi / 2 - (np.arange(H, dtype=np.float32) + 0.5) / H * np.pi
U, E = np.meshgrid(u, el)
DX, DY, DZ = np.cos(E) * np.cos(U), np.sin(E), np.cos(E) * np.sin(U)  # mundo nativo (sin el giro del cielo)


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def vol(seed, n=64):
    return np.random.default_rng(seed).random((n, n, n), dtype=np.float32)


def vn(v, x, y, z):
    n = v.shape[0]
    xi, yi, zi = np.floor(x), np.floor(y), np.floor(z)
    fx, fy, fz = x - xi, y - yi, z - zi
    fx, fy, fz = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy), fz * fz * (3 - 2 * fz)
    i, j, k = xi.astype(int) % n, yi.astype(int) % n, zi.astype(int) % n
    i1, j1, k1 = (i + 1) % n, (j + 1) % n, (k + 1) % n
    a = (v[i, j, k] * (1 - fx) + v[i1, j, k] * fx) * (1 - fy) + (v[i, j1, k] * (1 - fx) + v[i1, j1, k] * fx) * fy
    b = (v[i, j, k1] * (1 - fx) + v[i1, j, k1] * fx) * (1 - fy) + (v[i, j1, k1] * (1 - fx) + v[i1, j1, k1] * fx) * fy
    return a * (1 - fz) + b * fz


def fbm(v, x, y, z, o=6, g=0.5):
    s, a, t = 0, 1, 0
    for _ in range(o):
        s = s + a * vn(v, x, y, z); t += a; a *= g
        x, y, z = x * 2.03 + 3.1, y * 2.03 + 1.7, z * 2.03 + 5.3
    return s / t


def mix(a, b, m):
    m = np.asarray(m, np.float32)
    if m.ndim == 2:
        m = m[..., None]
    return np.asarray(a, np.float32) * (1 - m) + np.asarray(b, np.float32) * m


def grad(stops):
    e = np.degrees(E)
    p = [s[0] for s in stops]
    return np.stack([np.interp(e, p, [s[1][k] for s in stops]) for k in range(3)], -1).astype(np.float32)


def stars(col, seed, n, amt=1.0):
    r = np.random.default_rng(seed)
    for _ in range(n):
        x, y = int(r.random() * W), int((np.arcsin(r.random()) / np.pi) * H)
        b = r.random() ** 6 * 0.9 + 0.12
        col[H // 2 - 1 - y, x] = np.minimum(1, col[H // 2 - 1 - y, x] + b * amt * np.array([1, 1 - r.random() * .15, 1 - r.random() * .1]))
    return col


def clouds(col, sun, seed, cover, scale, lit, dark, stretch=1.0, dens=1.0, hi=0.06):
    """Capa plana a gran altura con autosombra aproximada hacia el sol."""
    v = vol(seed)
    k = 1 / (np.maximum(DY, 0) + 0.10)
    x, z = DX * k * scale, DZ * k * scale * stretch
    w = fbm(v, x * 0.6 + 9, z * 0.6, 0.5, 4)
    f = lambda x, z: fbm(v, x + w * 1.4, z + w * 1.1, 7.7, 7, 0.52)
    d = f(x, z)
    a = ss(1 - cover, 1 - cover + 0.17, d)
    l = np.hypot(sun[0], sun[2]) + 1e-4
    d2 = f(x + sun[0] / l * 0.35, z + sun[2] / l * 0.35)
    sh = np.clip(0.55 + (d - d2) * 3.6 - (d - (1 - cover)) * 0.9, 0, 1)
    glow = np.clip(DX * sun[0] + DY * sun[1] + DZ * sun[2], 0, 1) ** 6
    c = mix(np.array(dark, np.float32), np.array(lit, np.float32), np.clip(sh + glow * 0.35, 0, 1))
    return mix(col, c, a * dens * ss(0.0, hi * 2.4, DY))


def ridge(seed, freqs, sharp=1.0):
    r = np.random.default_rng(seed)
    h = np.zeros(W, np.float32)
    for f in range(freqs[0], freqs[1]):
        h += np.cos(f * u + r.random() * 2 * np.pi).astype(np.float32) / f ** 1.15 * r.normal(1, .3)
    h = (h - h.min()) / (h.max() - h.min())
    return h ** sharp


def mountains(col, seed, sun, layers):
    """layers: (altura mín°, máx°, color roca, color nieve o None, neblina 0..1, color neblina)"""
    v = vol(seed + 50)
    e = np.degrees(E)
    for i, (lo, hi, rock, snow, hz, hc) in enumerate(layers):
        r = ridge(seed + i, (3 + i, 170), 1.3)
        top = lo + (hi - lo) * r
        T = top[None, :]
        x = U / (2 * np.pi) * W / 26.0
        det = fbm(v, x, e * 1.5 + i * 7, np.full_like(x, i * 3.0), 6, 0.6)
        # relieve: diagonales de barrancos iluminadas por un lado
        g = fbm(v, x * 1.3 + e * 0.9, e * 0.35, np.full_like(x, 2.0 + i), 5, 0.55) - fbm(v, x * 1.3 + e * 0.9 + 0.22, e * 0.35 + 0.05, np.full_like(x, 2.0 + i), 5, 0.55)
        L = np.clip(0.55 + g * 5.0 + (det - 0.5) * 0.8, 0.12, 1.25)
        c = np.array(rock, np.float32)[None, None] * L[..., None]
        if snow is not None:
            s = ss(0.42, 0.62, det + (e - T * 0.45) * 0.05)
            c = mix(c, np.array(snow, np.float32)[None, None] * (0.45 + 0.6 * L)[..., None], s)
        c = mix(c, hc, np.clip(hz + (1 - hz) * 0.55 * np.exp(-np.maximum(e, 0) / 2.0), 0, 1))
        col = mix(col, c, ss(-0.09, 0.09, T - e))
    return col


def planet(col, az, elev, rad, sun, kind, atm, ring=None, seed=3, bright=1.0, haze=0.0):
    """Planeta visto como esfera iluminada. rad en grados."""
    a, b = np.radians(az), np.radians(elev)
    c = np.array([np.cos(b) * np.cos(a), np.sin(b), np.cos(b) * np.sin(a)])
    r = np.cross([0, 1, 0], c); r /= np.linalg.norm(r)
    up = np.cross(c, r)
    dc = DX * c[0] + DY * c[1] + DZ * c[2]
    k = 1 / np.maximum(dc, 1e-3) / np.tan(np.radians(rad))
    px, py = (DX * r[0] + DY * r[1] + DZ * r[2]) * k, (DX * up[0] + DY * up[1] + DZ * up[2]) * k
    front = dc > 0.2
    d = np.hypot(px, py)
    pz = np.sqrt(np.maximum(1 - d * d, 0))
    ls = np.array([sun[0] * r[0] + sun[1] * r[1] + sun[2] * r[2], sun[0] * up[0] + sun[1] * up[1] + sun[2] * up[2], 0.42]); ls /= np.linalg.norm(ls)
    ndl = px * ls[0] + py * ls[1] + pz * ls[2]
    v = vol(seed)
    t = 0.35
    qx, qy = px * np.cos(t) - py * np.sin(t), px * np.sin(t) + py * np.cos(t)
    if kind == 'gas':
        w = fbm(v, qx * 2.2 + 5, qy * 5, pz * 2.2, 5)
        band = qy * 7.5 + (w - .5) * 1.5
        f1, f2 = fbm(v, np.full_like(band, 1.5), band, np.full_like(band, 2.5), 4, .6), fbm(v, qx * 3 + w * 2, band * 2.4, pz * 3, 5, .6)
        s = mix([0.55, 0.36, 0.27], [0.93, 0.80, 0.66], ss(0.25, 0.75, f1 * 0.75 + f2 * 0.25))
        s = mix(s, [0.72, 0.42, 0.28], ss(0.55, 0.75, f2) * 0.6)
    elif kind == 'earth':
        q = fbm(v, qx * 1.7 + 11, qy * 1.7 + 4, pz * 1.7, 7, .55)
        s = mix([0.02, 0.09, 0.24], [0.17, 0.23, 0.10], ss(0.52, 0.55, q))
        s = mix(s, [0.42, 0.34, 0.22], ss(0.58, 0.68, q) * 0.8)
        w = fbm(v, qx * 2 + 2, qy * 3.4 + 7, pz * 2, 4)
        s = mix(s, [0.95, 0.97, 1.0], ss(0.50, 0.68, fbm(v, qx * 2.6 + w * 2.6, qy * 4.2 + w, pz * 2.6 + 9, 7, .56)))
    else:
        q = fbm(v, qx * 2.5 + 8, qy * 2.5, pz * 2.5, 7, .6)
        s = mix([0.34, 0.28, 0.40], [0.70, 0.62, 0.74], ss(0.3, 0.7, q))
    day = ss(-0.12, 0.55, ndl)
    limb = (1 - pz) ** 3
    s = s * (0.015 + 1.0 * day * (0.55 + 0.45 * np.clip(ndl, 0, 1)))[..., None] * bright
    s = s + np.array(atm, np.float32) * (limb * day * 0.8)[..., None]
    halo = np.exp(-np.maximum(d - 1, 0) * 16) * (d > 1) * ss(-0.35, 0.6, (px * ls[0] + py * ls[1]) / np.maximum(d, 1e-3)) * front
    col = col + np.array(atm, np.float32) * (halo * 0.35)[..., None]
    disc = ss(1.004, 0.992, d) * front
    out = mix(col, mix(s, col, haze), disc)
    if ring is not None:
        ti, q0, q1, rc = ring
        rx, ry = px * np.cos(.25) + py * np.sin(.25), (-px * np.sin(.25) + py * np.cos(.25)) / ti
        rr = np.hypot(rx, ry)
        dens = fbm(vol(seed + 9), rr * 26, np.zeros_like(rr), np.zeros_like(rr), 5, .7)
        al = ss(q0, q0 + .03, rr) * ss(q1, q1 - .05, rr) * (0.25 + 0.75 * ss(.3, .65, dens)) * (1 - 0.85 * (np.abs(rr - (q0 + (q1 - q0) * .68)) < .02)) * front
        shadow = 1 - 0.85 * ss(1.02, 0.98, np.hypot(px * ls[1] - py * ls[0], 0)) * ((px * ls[0] + py * ls[1]) < 0)
        behind = (ry > 0) & (d < 1)
        out = mix(out, np.array(rc, np.float32)[None, None] * (shadow * (0.5 + 0.7 * dens))[..., None], al * 0.8 * (~behind) * (1 - haze))
    return out


def city(col, seed, base, win, fogc):
    r = np.random.default_rng(seed)
    e = np.degrees(E)
    for layer, (n, hmin, hmax, hz) in enumerate([(120, 1.5, 9, .72), (90, 1, 13, .5), (60, 1, 10, .22)]):
        for _ in range(n):
            x0 = int(r.random() * W); w = int(r.uniform(6, 26) * (1 + layer * .5)); h = hmin + (hmax - hmin) * r.random() ** 2.4
            y0 = int((90 - h) / 180 * H); ys = slice(y0, H // 2 + 8); xs = (np.arange(w) + x0) % W
            nh = H // 2 + 8 - y0
            b = np.tile(np.array(base, np.float32) * r.uniform(.7, 1.3), (nh, w, 1))
            b *= np.linspace(1.35, .7, w)[None, :, None]
            m = (r.random((nh, w)) < .10) & (np.arange(nh)[:, None] % 3 == 1) & (np.arange(w)[None] % 2 == 0)
            b[m] = np.array(win[r.integers(len(win))]) * r.uniform(.4, 1)
            f = np.clip(hz + .5 * np.exp(-np.maximum(e[ys, 0], 0) / 2.5), 0, 1)[:, None, None]
            col[ys][:, xs] = 0  # (índice avanzado: se escribe abajo)
            col[np.arange(y0, H // 2 + 8)[:, None], xs[None]] = b * (1 - f) + np.array(fogc) * f
            if r.random() < .25:
                yy = max(y0 - int(r.uniform(6, 22)), 0); col[yy:y0, xs[w // 2]] = np.array(base) * .8 * (1 - hz) + np.array(fogc) * hz
                col[yy, xs[w // 2]] = [1, .25, .15]
    return col


def ground(col, c):
    return mix(col, np.array(c, np.float32), ss(0.0, -0.05, DY))


def aurora(col, seed):
    v = vol(seed)
    e = np.degrees(E)
    for i, (b, c0, c1) in enumerate([(24, (.10, .85, .50), (.25, .30, .85)), (38, (.08, .70, .60), (.55, .22, .75))]):
        wav = b + 9 * np.sin(U * 2 + i * 2) + 5 * np.sin(U * 5 + 1 + i) + 6 * (fbm(v, U * 5, np.full_like(U, i), np.zeros_like(U), 4) - .5)
        t = (e - wav) / 24
        ray = fbm(v, np.cos(U) * 34 + 40, np.sin(U) * 34 + 40, np.full_like(U, i * 4.0), 4, .7)
        a = ss(0, .45, t) * np.exp(-np.maximum(t, 0) * 3.6) * (0.25 + 1.2 * ss(.35, .75, ray)) * ss(.35, .65, fbm(v, np.cos(U) * 2 + 9, np.sin(U) * 2 + 9, np.full_like(U, i + 7.0), 3))
        col = col + mix(np.array(c0), np.array(c1), np.clip(t * 1.4, 0, 1)) * (a * .5)[..., None]
    return col


def sun_of(m):
    p = f'{ROOT}/data/maps/{m}.json'
    if not os.path.exists(p):
        p = f'{ROOT}/data/native/maps/{m}.json'
    d = np.array(j['ENV']['sun']['dir'], float); d[2] *= -1
    s = -d / np.linalg.norm(d)
    return s


def make(m):
    s = sun_of(m)
    if m == 'kepler':
        c = grad([(-90, (.30, .24, .22)), (0, (.86, .68, .56)), (5, (.82, .64, .57)), (16, (.60, .52, .58)), (38, (.30, .33, .47)), (90, (.10, .14, .27))])
        c = stars(c, 1, 900, .5)
        c = planet(c, 200, 27, 15, s, 'gas', (.95, .72, .55), (.24, 1.35, 2.15, (.86, .74, .62)), 5, 1.0, .20)
        c = clouds(c, s, 2, .44, 1.6, (1.0, .87, .76), (.52, .42, .45), 2.2, .85)
        c = mountains(c, 3, s, [(1.5, 8, (.44, .32, .29), None, .74, (.80, .64, .56)), (.6, 6, (.40, .27, .22), None, .46, (.78, .61, .53)), (0, 3.4, (.34, .22, .17), None, .18, (.74, .57, .48))])
        c = ground(c, (.42, .31, .26))
    elif m == 'foundry':
        c = grad([(-90, (.10, .04, .03)), (0, (.62, .24, .09)), (6, (.46, .17, .08)), (20, (.22, .10, .075)), (90, (.07, .045, .045))])
        c = clouds(c, s, 12, .62, 1.3, (.62, .30, .17), (.10, .055, .05), 1.0, .95)
        c = mountains(c, 13, s, [(1, 10, (.17, .10, .085), None, .55, (.50, .20, .09)), (0, 6, (.10, .06, .055), None, .15, (.42, .15, .06))])
        c = ground(c, (.12, .05, .035))
    elif m == 'glacier':
        c = grad([(-90, (.55, .62, .70)), (0, (.80, .87, .92)), (6, (.68, .80, .90)), (22, (.34, .54, .75)), (90, (.07, .20, .42))])
        c = stars(c, 21, 500, .35)
        c = aurora(c, 22)
        c = clouds(c, s, 23, .38, 1.7, (1, 1, 1), (.60, .70, .80), 2.6, .75)
        c = mountains(c, 24, s, [(3, 13, (.36, .43, .52), (.86, .92, .98), .55, (.78, .86, .92)), (1, 9, (.28, .34, .42), (.90, .95, 1), .28, (.78, .86, .92)), (0, 4, (.30, .36, .44), (.92, .96, 1), .10, (.78, .86, .92))])
        c = ground(c, (.74, .81, .87))
    elif m == 'garden':
        c = grad([(-90, (.05, .07, .10)), (0, (.10, .16, .25)), (12, (.045, .075, .14)), (40, (.015, .025, .06)), (90, (.006, .010, .028))])
        v = vol(33)
        n = fbm(v, DX * 3 + 9, DY * 3 + 9, DZ * 3 + 9, 7, .58)
        band = np.exp(-((DX * .5 + DY * .62 + DZ * .6) / .28) ** 2)
        c = c + mix([.10, .14, .30], [.42, .26, .34], ss(.4, .65, n)) * (band * ss(.38, .75, n) * .8)[..., None]
        c = stars(c, 31, 6500, .9)
        c = planet(c, 70, 30, 24, s, 'earth', (.40, .66, 1.0), None, 6, 1.25)
        c = planet(c, 250, 38, 3.2, s, 'rock', (.0, .0, .0), None, 7, 1.1)
        c = mountains(c, 34, s, [(0, 4.5, (.36, .37, .39), None, .12, (.14, .18, .24))])
        c = ground(c, (.24, .25, .27))
    else:
        c = grad([(-90, (.07, .06, .10)), (0, (.90, .52, .38)), (4, (.74, .40, .40)), (14, (.40, .26, .42)), (36, (.15, .13, .30)), (90, (.035, .04, .12))])
        c = stars(c, 41, 2600, .7)
        c = planet(c, 235, 30, 8, s, 'rock', (.62, .48, .85), (.16, 1.4, 2.2, (.78, .70, .86)), 8, 1.0, .10)
        c = clouds(c, s, 42, .43, 1.5, (.98, .60, .50), (.22, .16, .30), 2.4, .85)
        c = city(c.copy(), 43, (.13, .115, .17), [(1, .78, .45), (.55, .85, 1), (1, .55, .35)], (.72, .42, .40))
        c = ground(c, (.10, .085, .13))
    c = np.clip(c, 0, 1)
    c = np.clip(c + (np.random.default_rng(9).random(c.shape) - .5) / 255 * 1.6, 0, 1)
    Image.fromarray((c * 255 + .5).astype(np.uint8)[::-1]).save(f'{ROOT}/data/native/skies/{m}.jpg', quality=90, subsampling=0)
    print(m)


if __name__ == '__main__':
    os.makedirs(f'{ROOT}/data/native/skies', exist_ok=True)
    for m in (sys.argv[1:] or ['kepler', 'foundry', 'glacier', 'garden', 'zenith']):
        make(m)
