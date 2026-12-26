"""Manos y antebrazos de la vista en primera persona (guantes tacticos y manga).

Espacio de cada mano: origen en el nodo del arma donde agarra (grip o fore), ejes del arma (+z canon, y arriba, x derecha).
mano derecha: envuelve la empunadura con el dedo indice en el gatillo y el pulgar por encima del lado izquierdo.
mano izquierda: sujeta el guardamanos desde abajo, dedos subiendo por el lado derecho y pulgar por el izquierdo.
"""
import math

import numpy as np

from geom import Part, box, rot


def _frame(t, prev_n=None):
    t = t / max(np.linalg.norm(t), 1e-9)
    ref = prev_n if prev_n is not None else (np.array([0, 1.0, 0]) if abs(t[1]) < 0.9 else np.array([1.0, 0, 0]))
    b = np.cross(t, ref)
    if np.linalg.norm(b) < 1e-6:
        b = np.cross(t, np.array([0, 0, 1.0]))
    b /= np.linalg.norm(b)
    n = np.cross(b, t)
    return n, b


def tube(part, mat, pts, radii, seg=8, caps=True, flat=1.0):
    """Tubo liso que sigue una polilinea (dedos, munecas, antebrazos). flat < 1 aplana la seccion (dedos algo ovalados)."""
    pts = [np.asarray(p, float) for p in pts]
    if np.isscalar(radii):
        radii = [radii] * len(pts)
    pos, nrm, tri = [], [], []
    n_prev = None
    for i, p in enumerate(pts):
        t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)])
        n, b = _frame(t, n_prev)
        n_prev = n
        r = radii[i]
        for k in range(seg):
            a = 2 * math.pi * k / seg
            d = n * math.cos(a) * flat + b * math.sin(a)
            dn = n * math.cos(a) / flat + b * math.sin(a)
            pos.append(p + d * r)
            nrm.append(dn / np.linalg.norm(dn))
    for i in range(len(pts) - 1):
        for k in range(seg):
            a, b2 = i * seg + k, i * seg + (k + 1) % seg
            c, d = a + seg, b2 + seg
            tri += [(a, c, b2), (b2, c, d)]
    if caps:  # casquetes redondeados: un anillo menor y la punta
        for end, sgn in ((0, -1), (len(pts) - 1, 1)):
            p = pts[end]
            t = pts[end] - pts[end - sgn] if len(pts) > 1 else np.array([0, 0, 1.0])
            t = t / max(np.linalg.norm(t), 1e-9)
            ring0 = end * seg
            base = len(pos)
            r = radii[end]
            for k in range(seg):
                q = pos[ring0 + k]
                mid = p + (q - p) * 0.72 + t * r * 0.6
                pos.append(mid)
                dn = (mid - p) / max(np.linalg.norm(mid - p), 1e-9)
                nrm.append(dn)
            tip = len(pos)
            pos.append(p + t * r * 0.95)
            nrm.append(t)
            for k in range(seg):
                a, b2 = ring0 + k, ring0 + (k + 1) % seg
                c, d = base + k, base + (k + 1) % seg
                if sgn > 0:
                    tri += [(a, c, b2), (b2, c, d), (c, tip, d)]
                else:
                    tri += [(a, b2, c), (b2, d, c), (c, d, tip)]
    part.add(mat, pos, nrm, tri)


def _arc(c, rx, rz, a0, a1, n, y=0.0, dy=0.0, grow=0.0):
    out = []
    for i in range(n):
        u = i / (n - 1)
        a = math.radians(a0 + (a1 - a0) * u)
        k = 1 + grow * (1 - u)
        out.append((c[0] + math.cos(a) * rx * k, c[1] + y + dy * u, c[2] + math.sin(a) * rz * k))
    return out


FR = 0.0088  # radio de un dedo con guante


def knuckles(n, r):
    """Radios a lo largo de un dedo: nudillos algo mas gruesos y punta mas fina."""
    base = [1.08, 1.0, 1.07, 0.96, 1.04, 0.95, 0.92, 0.88, 0.85]
    return [r * base[min(i, len(base) - 1)] for i in range(n)]


def hand_right(lod=False):
    """Agarre de la empunadura (inclinada hacia atras 0.28 rad como pistol_grip)."""
    p = Part()
    seg = 6 if lod else 8
    # en el espacio de la empunadura: eje vertical = y; luego se inclina
    g = Part()
    # dedos medio, anular y menique: rodean la empunadura por delante y acaban en el lado izquierdo
    for i, y in enumerate((-0.012, -0.034, -0.055)):
        r = FR * (1 - 0.07 * i)
        pts = [(0.034, y + 0.004, -0.004)] + _arc((0, y, 0.004), 0.027, 0.033, -10, 205, 7)
        tube(g, 'hGlove', pts, knuckles(len(pts), r), seg)
    # dedo indice: por el lado derecho hasta el gatillo y doblado sobre el
    tube(g, 'hGlove', [(0.034, 0.012, 0.0), (0.03, 0.018, 0.035), (0.018, 0.022, 0.058), (0.004, 0.012, 0.07)], FR, seg)
    # dorso de la mano (lado derecho) con protector de nudillos
    box(g, 'hGlove', (0.036, -0.022, -0.016), (0.022, 0.082, 0.07), bevel=0.009)
    box(g, 'hPad', (0.046, -0.018, -0.006), (0.006, 0.06, 0.032), bevel=0.0025)
    # palma tras la empunadura
    box(g, 'hGlove', (0.012, -0.03, -0.036), (0.05, 0.075, 0.026), bevel=0.01)
    # pulgar: por encima de la empunadura hacia el lado izquierdo
    tube(g, 'hGlove', [(0.026, 0.008, -0.04), (0.008, 0.03, -0.036), (-0.016, 0.036, -0.016), (-0.024, 0.034, 0.012)], [0.011, 0.0105, 0.0095, 0.009], seg)
    p.merge(g.transformed(rot(rx=0.28)))
    # muneca, puno de la manga y antebrazo (salen hacia la camara: atras, abajo y a la derecha)
    tube(p, 'hGlove', [(0.026, -0.05, -0.05), (0.034, -0.075, -0.09)], [0.026, 0.026], seg, caps=False)
    tube(p, 'hPad', [(0.029, -0.059, -0.064), (0.031, -0.065, -0.074)], [0.0285, 0.0285], seg, caps=False)  # correa
    tube(p, 'hCuff', [(0.034, -0.073, -0.086), (0.038, -0.085, -0.11), (0.042, -0.094, -0.13)], [0.031, 0.034, 0.034], 10 if not lod else 7, caps=False)
    tube(p, 'tcPrev', [(0.042, -0.094, -0.13), (0.044, -0.098, -0.14)], [0.0345, 0.0345], 10 if not lod else 7, caps=False)
    tube(p, 'hSleeve', [(0.044, -0.098, -0.14), (0.07, -0.15, -0.26), (0.1, -0.21, -0.42)], [0.036, 0.041, 0.047], 10 if not lod else 7, caps=False)
    return p


def mirror_x(part):
    """Copia reflejada en x (mano izquierda a partir de la derecha); invierte el orden de los triangulos."""
    out = Part()
    for mat, blocks in part.m.items():
        for pp, n, t in blocks:
            out.add(mat, pp * [-1, 1, 1], n * [-1, 1, 1], t[:, ::-1])
    return out


def hand_left_vert(lod=False):
    """Mano izquierda en una empunadura vertical: la misma presa que la derecha, reflejada y con el indice tambien cerrado."""
    seg = 6 if lod else 8
    g = Part()
    for i, y in enumerate((0.012, -0.012, -0.034, -0.055)):
        r = FR * (1 - 0.06 * i)
        pts = [(0.03, y + 0.004, -0.004)] + _arc((0, y, 0.0), 0.022, 0.024, -10, 205, 7)
        tube(g, 'hGlove', pts, knuckles(len(pts), r), seg)
    box(g, 'hGlove', (0.032, -0.02, -0.014), (0.022, 0.085, 0.06), bevel=0.009)
    box(g, 'hPad', (0.042, -0.016, -0.006), (0.006, 0.06, 0.03), bevel=0.0025)
    box(g, 'hGlove', (0.01, -0.024, -0.03), (0.045, 0.08, 0.022), bevel=0.01)
    tube(g, 'hGlove', [(0.024, 0.016, -0.034), (0.006, 0.03, -0.03), (-0.014, 0.032, -0.012), (-0.02, 0.03, 0.01)], [0.011, 0.0105, 0.0095, 0.009], seg)
    tube(g, 'hGlove', [(0.024, -0.05, -0.04), (0.034, -0.07, -0.085)], [0.025, 0.025], seg, caps=False)
    tube(g, 'hCuff', [(0.034, -0.068, -0.08), (0.042, -0.08, -0.105), (0.048, -0.088, -0.125)], [0.03, 0.033, 0.033], 10 if not lod else 7, caps=False)
    tube(g, 'tcPrev', [(0.048, -0.088, -0.125), (0.051, -0.092, -0.135)], [0.0335, 0.0335], 10 if not lod else 7, caps=False)
    tube(g, 'hSleeve', [(0.051, -0.092, -0.135), (0.13, -0.13, -0.25), (0.24, -0.18, -0.4)], [0.035, 0.04, 0.046], 10 if not lod else 7, caps=False)
    return mirror_x(g)


def hand_left(lod=False):
    """Mano de apoyo bajo el guardamanos (el nodo fore esta en la cara de abajo): se modela con la palma en y = -0.01 y se sube."""
    return _hand_left(lod).transformed(rot(t=(0, 0.01, 0)))


def _hand_left(lod=False):
    p = Part()
    seg = 6 if lod else 8
    # cuatro dedos: de la palma (abajo a la izquierda) suben por el lado derecho del guardamanos
    for i, z in enumerate((0.036, 0.014, -0.008, -0.028)):
        r = FR * (1 - 0.05 * abs(i - 1))
        pts = [(-0.012, -0.012, z - 0.012), (0.012, -0.012, z - 0.004), (0.03, 0.002, z), (0.034, 0.024, z), (0.03, 0.04, z)]
        tube(p, 'hGlove', pts, knuckles(len(pts), r), seg)
    # palma bajo el guardamanos
    box(p, 'hGlove', (-0.012, -0.022, -0.004), (0.05, 0.026, 0.085), bevel=0.011)
    # dorso (lado izquierdo, abajo) con protector
    box(p, 'hGlove', (-0.032, -0.012, -0.01), (0.024, 0.04, 0.08), bevel=0.009)
    box(p, 'hPad', (-0.044, -0.01, 0.0), (0.006, 0.026, 0.05), bevel=0.0025)
    # pulgar sube por el lado izquierdo, apuntando adelante
    tube(p, 'hGlove', [(-0.03, -0.02, -0.04), (-0.036, 0.0, -0.02), (-0.034, 0.016, 0.01), (-0.03, 0.022, 0.034)], [0.011, 0.0105, 0.0095, 0.009], seg)
    # muneca y antebrazo hacia atras, abajo y a la izquierda
    tube(p, 'hGlove', [(-0.026, -0.03, -0.05), (-0.04, -0.05, -0.09)], [0.025, 0.025], seg, caps=False)
    tube(p, 'hPad', [(-0.03, -0.036, -0.062), (-0.034, -0.042, -0.073)], [0.0275, 0.0275], seg, caps=False)  # correa
    tube(p, 'hCuff', [(-0.038, -0.048, -0.086), (-0.046, -0.058, -0.11), (-0.052, -0.066, -0.13)], [0.03, 0.033, 0.033], 10 if not lod else 7, caps=False)
    tube(p, 'tcPrev', [(-0.052, -0.066, -0.13), (-0.055, -0.07, -0.14)], [0.0335, 0.0335], 10 if not lod else 7, caps=False)
    tube(p, 'hSleeve', [(-0.055, -0.07, -0.14), (-0.13, -0.11, -0.25), (-0.24, -0.16, -0.4)], [0.035, 0.04, 0.046], 10 if not lod else 7, caps=False)
    return p
