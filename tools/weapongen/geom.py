"""Geometria basica del generador de armas nativo (sin dependencias salvo numpy).

Sistema del arma (igual que los .glb de siempre): x = derecha, y = arriba, z = hacia el canon. Unidades: metros.
Triangulos en sentido antihorario visto desde fuera (normal hacia fuera); el motor invierte el sentido al cargar.
"""
import math

import numpy as np


class Part:
    """Geometria por material: {material: [bloques (posiciones Nx3, normales Nx3, indices locales Mx3)]}."""

    def __init__(self):
        self.m = {}

    def add(self, mat, pos, nrm, tri):
        self.m.setdefault(mat, []).append((np.asarray(pos, np.float32).reshape(-1, 3), np.asarray(nrm, np.float32).reshape(-1, 3),
                                           np.asarray(tri, np.int64).reshape(-1, 3)))

    def merge(self, other):
        for mat, blocks in other.m.items():
            self.m.setdefault(mat, []).extend(blocks)
        return self

    def tris(self):
        return sum(len(t) for blocks in self.m.values() for (_, _, t) in blocks)

    def arrays(self, mat):
        P, N, T, base = [], [], [], 0
        for p, n, t in self.m[mat]:
            P.append(p); N.append(n); T.append(t + base); base += len(p)
        return np.concatenate(P), np.concatenate(N), np.concatenate(T)

    def mats(self):
        return list(self.m.keys())

    def transformed(self, M):
        """Copia transformada por una matriz 4x4 (rotacion + traslacion)."""
        out = Part()
        R = M[:3, :3]
        for mat, blocks in self.m.items():
            for p, n, t in blocks:
                nn = n @ R.T
                nn = nn / np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9)
                out.add(mat, p @ R.T + M[:3, 3], nn, t)
        return out

    def bounds(self):
        a = np.concatenate([p for blocks in self.m.values() for (p, _, _) in blocks])
        return a.min(0), a.max(0)


def rot(rx=0.0, ry=0.0, rz=0.0, t=(0, 0, 0)):
    cx, sx, cy, sy, cz, sz = math.cos(rx), math.sin(rx), math.cos(ry), math.sin(ry), math.cos(rz), math.sin(rz)
    Rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    Rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    M = np.eye(4)
    M[:3, :3] = Rz @ Ry @ Rx
    M[:3, 3] = t
    return M


def _poly(part, mat, pts, center):
    """Poligono convexo plano (lista de puntos) orientado hacia fuera respecto a `center`."""
    pts = np.asarray(pts, np.float64)
    n = np.cross(pts[1] - pts[0], pts[2] - pts[0])
    if np.linalg.norm(n) < 1e-12:
        n = np.cross(pts[2] - pts[0], pts[-1] - pts[0])
    if np.dot(n, pts.mean(0) - center) < 0:
        pts = pts[::-1]
        n = -n
    n = n / max(np.linalg.norm(n), 1e-12)
    k = len(pts)
    tri = [[0, i, i + 1] for i in range(1, k - 1)]
    part.add(mat, pts, np.tile(n, (k, 1)), tri)


def box(part, mat, c, s, bevel=0.0, M=None):
    """Caja centrada en c de tamano s; bevel > 0 = aristas achaflanadas (26 caras)."""
    hx, hy, hz = s[0] / 2, s[1] / 2, s[2] / 2
    b = min(bevel, hx * 0.9, hy * 0.9, hz * 0.9)
    tmp = Part()
    o = np.zeros(3)
    if b <= 1e-6:
        for ax in range(3):
            for sg in (-1, 1):
                pts = []
                for u in (-1, 1):
                    for v in ((-1, 1) if u < 0 else (1, -1)):
                        p = [0, 0, 0]
                        p[ax] = sg
                        p[(ax + 1) % 3] = u
                        p[(ax + 2) % 3] = v
                        pts.append([p[0] * hx, p[1] * hy, p[2] * hz])
                _poly(tmp, mat, pts, o)
    else:
        h = np.array([hx, hy, hz])
        for ax in range(3):  # caras principales
            for sg in (-1, 1):
                pts = []
                for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    p = np.zeros(3)
                    p[ax] = sg * h[ax]
                    p[(ax + 1) % 3] = u * (h[(ax + 1) % 3] - b)
                    p[(ax + 2) % 3] = v * (h[(ax + 2) % 3] - b)
                    pts.append(p)
                _poly(tmp, mat, pts, o)
        for ax in range(3):  # chaflanes de arista (paralelos al eje ax)
            a1, a2 = (ax + 1) % 3, (ax + 2) % 3
            for s1 in (-1, 1):
                for s2 in (-1, 1):
                    pts = []
                    for e in (-1, 1):
                        p = np.zeros(3)
                        p[ax] = e * (h[ax] - b)
                        p[a1] = s1 * h[a1]
                        p[a2] = s2 * (h[a2] - b)
                        q = p.copy()
                        q[a1] = s1 * (h[a1] - b)
                        q[a2] = s2 * h[a2]
                        pts += [p, q] if e < 0 else [q, p]
                    _poly(tmp, mat, pts, o)
        for sx in (-1, 1):  # esquinas
            for sy in (-1, 1):
                for sz in (-1, 1):
                    sg = np.array([sx, sy, sz])
                    pts = []
                    for ax in range(3):
                        p = sg * (h - b)
                        p[ax] = sg[ax] * h[ax]
                        pts.append(p)
                    _poly(tmp, mat, pts, o)
    T = rot(t=c)
    if M is not None:
        T = M @ T
    part.merge(tmp.transformed(T))


def _ear(poly):
    """Triangulacion por orejas de un poligono simple 2D (antihorario)."""
    idx = list(range(len(poly)))
    out = []

    def area2(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])

    guard = 0
    while len(idx) > 3 and guard < 10000:
        guard += 1
        n = len(idx)
        for i in range(n):
            a, b, c = idx[i - 1], idx[i], idx[(i + 1) % n]
            if area2(poly[a], poly[b], poly[c]) <= 1e-12:
                continue
            ok = True
            for j in idx:
                if j in (a, b, c):
                    continue
                p = poly[j]
                if area2(poly[a], poly[b], p) >= 0 and area2(poly[b], poly[c], p) >= 0 and area2(poly[c], poly[a], p) >= 0:
                    ok = False
                    break
            if ok:
                out.append((a, b, c))
                idx.pop(i)
                break
        else:
            break
    if len(idx) == 3:
        out.append(tuple(idx))
    return out


def _signed_area(poly):
    return 0.5 * sum(poly[i - 1][0] * poly[i][1] - poly[i][0] * poly[i - 1][1] for i in range(len(poly)))


def _inset(poly, d):
    """Desplaza un poligono antihorario hacia dentro d (por bisectrices; valido para formas razonables)."""
    n = len(poly)
    out = []
    for i in range(n):
        p0, p1, p2 = np.array(poly[i - 1]), np.array(poly[i]), np.array(poly[(i + 1) % n])
        e0 = p1 - p0
        e1 = p2 - p1
        e0 /= max(np.linalg.norm(e0), 1e-12)
        e1 /= max(np.linalg.norm(e1), 1e-12)
        n0 = np.array([-e0[1], e0[0]])  # normal interior (antihorario)
        n1 = np.array([-e1[1], e1[0]])
        bis = n0 + n1
        L = np.linalg.norm(bis)
        if L < 1e-6:
            out.append(p1 + n0 * d)
            continue
        bis /= L
        cosh = max(np.dot(bis, n0), 0.35)
        out.append(p1 + bis * (d / cosh))
    return out


def profile(part, mat, prof, width, bevel=0.0, x0=0.0, M=None):
    """Extrusion de un perfil lateral (lista de (z, y)) a lo ancho en x, centrado en x0. bevel = chaflan en los bordes."""
    poly = [(float(z), float(y)) for z, y in prof]
    if _signed_area(poly) < 0:
        poly = poly[::-1]
    tris = _ear(poly)
    hw = width / 2
    b = min(bevel, hw * 0.8)
    inner = _inset(poly, b) if b > 1e-6 else poly
    tmp = Part()
    n = len(poly)

    def P3(pt, x):
        return [x, pt[1], pt[0]]

    # tapas (x = +-hw) con el perfil reducido
    for sg in (-1, 1):
        pts = [P3(p, sg * hw) for p in inner]
        nrm = np.tile([sg, 0, 0], (n, 1))
        # el perfil es antihorario en (z, y); visto desde +x, (z, y) se ve con z a la izquierda -> se invierte en +x
        tri = [(a, c, b) if sg > 0 else (a, b, c) for a, b, c in tris]
        tmp.add(mat, pts, nrm, tri)
    # paredes (y chaflanes)
    layers = [(-hw, inner), (-(hw - b), poly), ((hw - b), poly), (hw, inner)] if b > 1e-6 else [(-hw, poly), (hw, poly)]
    for li in range(len(layers) - 1):
        xa, pa = layers[li]
        xb, pb = layers[li + 1]
        for i in range(n):
            j = (i + 1) % n
            q = [P3(pa[i], xa), P3(pa[j], xa), P3(pb[j], xb), P3(pb[i], xb)]
            # normal: hacia fuera del perfil
            e = np.array(poly[j]) - np.array(poly[i])
            out2 = np.array([e[1], -e[0]])  # derecha de la arista = exterior (antihorario)
            q = np.array(q, np.float64)
            nn = np.cross(q[1] - q[0], q[3] - q[0])
            if np.linalg.norm(nn) < 1e-14:
                continue
            nn /= np.linalg.norm(nn)
            ref = np.array([0.0, out2[1], out2[0]])
            ref[0] = (xa + xb) / 2 * (1 if abs(xa + xb) > 1e-9 else 0)
            if np.dot(nn, ref) < 0:
                q = q[::-1]
                nn = -nn
            tmp.add(mat, q, np.tile(nn, (4, 1)), [[0, 1, 2], [0, 2, 3]])
    T = rot(t=(x0, 0, 0))
    if M is not None:
        T = M @ T
    part.merge(tmp.transformed(T))


def cyl(part, mat, c, r, length, seg=12, caps=True, r2=None, axis='z', M=None, smooth=True, inner=0.0):
    """Cilindro (o cono si r2) centrado en c a lo largo de `axis`. inner > 0 = tubo hueco (boca visible)."""
    r2 = r if r2 is None else r2
    tmp = Part()
    h = length / 2
    ang = [2 * math.pi * i / seg for i in range(seg)]
    slope = (r - r2) / length
    pos, nrm, tri = [], [], []
    for i, a in enumerate(ang):
        ca, sa = math.cos(a), math.sin(a)
        nn = np.array([ca, sa, slope])
        nn /= np.linalg.norm(nn)
        pos += [[r * ca, r * sa, -h], [r2 * ca, r2 * sa, h]]
        nrm += [nn, nn]
    for i in range(seg):
        j = (i + 1) % seg
        tri += [[2 * i, 2 * j, 2 * j + 1], [2 * i, 2 * j + 1, 2 * i + 1]]
    if not smooth:
        tri2, pos2, nrm2 = [], [], []
        for i in range(seg):
            j = (i + 1) % seg
            q = np.array([pos[2 * i], pos[2 * j], pos[2 * j + 1], pos[2 * i + 1]])
            nn = np.cross(q[1] - q[0], q[3] - q[0])
            nn /= np.linalg.norm(nn)
            k = len(pos2)
            pos2 += list(q)
            nrm2 += [nn] * 4
            tri2 += [[k, k + 1, k + 2], [k, k + 2, k + 3]]
        pos, nrm, tri = pos2, nrm2, tri2
    tmp.add(mat, pos, nrm, tri)
    if inner > 0:  # interior del tubo (se ve desde dentro) y anillos de las tapas
        ri = inner
        p, nn_, t = [], [], []
        for i, a in enumerate(ang):
            ca, sa = math.cos(a), math.sin(a)
            p += [[ri * ca, ri * sa, -h], [ri * ca, ri * sa, h]]
            nn_ += [[-ca, -sa, 0], [-ca, -sa, 0]]
        for i in range(seg):
            j = (i + 1) % seg
            t += [[2 * i, 2 * j + 1, 2 * j], [2 * i, 2 * i + 1, 2 * j + 1]]
        tmp.add('wVoid', p, nn_, t)
        for sg, rr in ((-1, r), (1, r2)):
            p, t = [], []
            for i, a in enumerate(ang):
                ca, sa = math.cos(a), math.sin(a)
                p += [[rr * ca, rr * sa, sg * h], [ri * ca, ri * sa, sg * h]]
            for i in range(seg):
                j = (i + 1) % seg
                t += [[2 * i, 2 * j, 2 * j + 1], [2 * i, 2 * j + 1, 2 * i + 1]] if sg > 0 else [[2 * i, 2 * j + 1, 2 * j], [2 * i, 2 * i + 1, 2 * j + 1]]
            tmp.add(mat, p, np.tile([0, 0, sg], (len(p), 1)), t)
    elif caps:
        for sg, rr in ((-1, r), (1, r2)):
            p = [[0, 0, sg * h]] + [[rr * math.cos(a), rr * math.sin(a), sg * h] for a in ang]
            t = [[0, i + 1, (i + 1) % seg + 1] if sg > 0 else [0, (i + 1) % seg + 1, i + 1] for i in range(seg)]
            tmp.add(mat, p, np.tile([0, 0, sg], (len(p), 1)), t)
    R = np.eye(4)
    if axis == 'x':
        R = rot(ry=math.pi / 2)
    elif axis == 'y':
        R = rot(rx=-math.pi / 2)
    T = rot(t=c) @ R
    if M is not None:
        T = M @ T
    part.merge(tmp.transformed(T))


def disc(part, mat, c, r, seg=16, axis='z', face=1, M=None):
    """Disco plano mirando hacia +axis (face=1) o -axis (face=-1)."""
    tmp = Part()
    ang = [2 * math.pi * i / seg for i in range(seg)]
    p = [[0, 0, 0]] + [[r * math.cos(a), r * math.sin(a), 0] for a in ang]
    t = [[0, i + 1, (i + 1) % seg + 1] if face > 0 else [0, (i + 1) % seg + 1, i + 1] for i in range(seg)]
    tmp.add(mat, p, np.tile([0, 0, face], (len(p), 1)), t)
    R = np.eye(4)
    if axis == 'x':
        R = rot(ry=math.pi / 2)
    elif axis == 'y':
        R = rot(rx=-math.pi / 2)
    T = rot(t=c) @ R
    if M is not None:
        T = M @ T
    part.merge(tmp.transformed(T))


def torus(part, mat, c, R, r, seg=16, rseg=6, axis='z', M=None):
    tmp = Part()
    p, n, t = [], [], []
    for i in range(seg):
        a = 2 * math.pi * i / seg
        for j in range(rseg):
            b = 2 * math.pi * j / rseg
            cx, cy = math.cos(a), math.sin(a)
            p.append([(R + r * math.cos(b)) * cx, (R + r * math.cos(b)) * cy, r * math.sin(b)])
            n.append([math.cos(b) * cx, math.cos(b) * cy, math.sin(b)])
    for i in range(seg):
        for j in range(rseg):
            a = i * rseg + j
            b = ((i + 1) % seg) * rseg + j
            c2 = ((i + 1) % seg) * rseg + (j + 1) % rseg
            d = i * rseg + (j + 1) % rseg
            t += [[a, b, c2], [a, c2, d]]
    tmp.add(mat, p, n, t)
    Rm = np.eye(4)
    if axis == 'x':
        Rm = rot(ry=math.pi / 2)
    elif axis == 'y':
        Rm = rot(rx=-math.pi / 2)
    T = rot(t=c) @ Rm
    if M is not None:
        T = M @ T
    part.merge(tmp.transformed(T))


def rail(part, mat, z0, z1, y, width=0.026, x=0.0, teeth=True, axis='top'):
    """Rail con dientes a lo largo de z (encima, a y)."""
    L = z1 - z0
    box(part, mat, (x, y + 0.004, (z0 + z1) / 2), (width, 0.008, L), bevel=0.002)
    if teeth:
        n = max(2, int(L / 0.012))
        for i in range(n):
            z = z0 + (i + 0.5) * L / n
            box(part, mat, (x, y + 0.0105, z), (width * 1.1, 0.005, L / n * 0.55))


def vents(part, mat, x, y, z0, z1, n, h=0.016, w=0.008, side=1, depth=0.002):
    """Ranuras de ventilacion (cajas finas oscuras) sobre una cara lateral (x = +-)."""
    for i in range(n):
        z = z0 + (i + 0.5) * (z1 - z0) / n
        box(part, mat, (x + side * depth / 2, y, z), (depth, h, w))
