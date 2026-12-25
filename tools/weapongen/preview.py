#!/usr/bin/env python3
"""Vista previa rapida de las armas generadas (rasterizador por software, sin GPU): lamina con vista lateral y 3/4.

    python3 tools/weapongen/preview.py salida.png [arma ...] [--att ranura=id,...]
"""
import json
import math
import os
import struct
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.normpath(os.path.join(HERE, '..', '..', 'data', 'weapons'))


def read_glb(path):
    b = open(path, 'rb').read()
    jl = struct.unpack('<I', b[12:16])[0]
    g = json.loads(b[20:20 + jl])
    binb = b[20 + jl + 8:]

    def acc(i):
        a = g['accessors'][i]
        bv = g['bufferViews'][a['bufferView']]
        n = {'SCALAR': 1, 'VEC3': 3}[a['type']]
        dt = {5126: np.float32, 5123: np.uint16, 5125: np.uint32}[a['componentType']]
        o = bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        arr = np.frombuffer(binb, dt, a['count'] * n, o)
        return arr.reshape(-1, n) if n > 1 else arr

    world = {}

    def walk(i, M):
        n = g['nodes'][i]
        T = np.eye(4)
        if 'translation' in n:
            T[:3, 3] = n['translation']
        W = M @ T
        world[i] = W
        for c in n.get('children', []):
            walk(c, W)

    for r in g['scenes'][0]['nodes']:
        walk(r, np.eye(4))
    tris, cols, emit = [], [], []
    for i, n in enumerate(g['nodes']):
        if 'mesh' not in n:
            continue
        W = world[i]
        for p in g['meshes'][n['mesh']]['primitives']:
            P = acc(p['attributes']['POSITION']) @ W[:3, :3].T + W[:3, 3]
            I = acc(p['indices']).reshape(-1, 3)
            m = g['materials'][p['material']]
            e = m.get('emissiveFactor')
            if e and sum(e) > 0.01:
                c, em = e, True
            else:
                c, em = [x ** (1 / 2.2) for x in m['pbrMetallicRoughness']['baseColorFactor'][:3]], False
            if m['name'] == 'tcPrev':
                c, em = [0.25, 0.45, 0.95], False
            tris.append(P[I])
            cols += [c] * len(I)
            emit += [em] * len(I)
    return np.concatenate(tris), np.array(cols), np.array(emit)


def render(T, C, E, yaw, pitch, w, h):
    cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
    R = np.array([[cy, 0, -sy], [0, 1, 0], [sy, 0, cy]]) @ np.eye(3)
    R = np.array([[1, 0, 0], [0, cp, -sp], [0, sp, cp]]) @ R
    V = T @ R.T
    mn, mx = V.reshape(-1, 3).min(0), V.reshape(-1, 3).max(0)
    sc = min((w - 40) / (mx[0] - mn[0]), (h - 40) / (mx[1] - mn[1]))
    ctr = (mn + mx) / 2
    X = (V[..., 0] - ctr[0]) * sc + w / 2
    Y = h / 2 - (V[..., 1] - ctr[1]) * sc
    Z = V[..., 2]
    img = np.zeros((h, w, 3), np.float32)
    img[:] = (0.80, 0.82, 0.85)
    zb = np.full((h, w), 1e9, np.float32)
    nrm = np.cross(V[:, 1] - V[:, 0], V[:, 2] - V[:, 0])
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)
    L = np.array([0.4, 0.7, -0.6])
    L /= np.linalg.norm(L)
    for t in range(len(V)):
        if nrm[t, 2] >= 0:  # de espaldas (la camara mira hacia +z)
            continue
        x, y, z = X[t], Y[t], Z[t]
        x0, x1 = int(max(0, math.floor(x.min()))), int(min(w - 1, math.ceil(x.max())))
        y0, y1 = int(max(0, math.floor(y.min()))), int(min(h - 1, math.ceil(y.max())))
        if x1 < x0 or y1 < y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        d = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(d) < 1e-9:
            continue
        a = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / d
        b = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / d
        c = 1 - a - b
        m = (a >= 0) & (b >= 0) & (c >= 0)
        if not m.any():
            continue
        zz = a * z[0] + b * z[1] + c * z[2]
        sub = zb[y0:y1 + 1, x0:x1 + 1]
        m &= zz < sub
        if not m.any():
            continue
        sub[m] = zz[m]
        if E[t]:
            col = C[t]
        else:
            n2 = nrm[t]
            dif = max(0.0, float(-(n2 @ L)))
            hemi = 0.5 + 0.5 * float(n2[1])
            col = np.array(C[t]) * (0.55 + 1.6 * dif + 0.5 * hemi) + 0.05
        img[y0:y1 + 1, x0:x1 + 1][m] = col
    return (np.clip(img, 0, 1) * 255).astype(np.uint8)


def main():
    out = sys.argv[1]
    keys = [a for a in sys.argv[2:] if not a.startswith('--')] or ['rifle', 'pistol', 'smg', 'carbine', 'shotgun', 'rail', 'launcher', 'arc']
    att = {}
    if '--att' in sys.argv:
        for kv in sys.argv[sys.argv.index('--att') + 1].split(','):
            k, v = kv.split('=')
            att[k] = v
        keys = [k for k in keys if k != sys.argv[sys.argv.index('--att') + 1]]
    W, H = 760, 300
    tiles = []
    for k in keys:
        T, C, E = read_glb(os.path.join(DATA, k + '.glb'))
        if att:
            meta = json.load(open(os.path.join(DATA, 'attachments.json')))['weapons'][k]
            keep = np.ones(len(T), bool)
            extra = []
            for s, oid in att.items():
                o = meta['slots'].get(s, {}).get(oid)
                if not o:
                    continue
                for a, n in o['hide']:
                    keep[a:a + n] = False
                if 'file' in o:
                    extra.append(read_glb(os.path.join(DATA, o['file'])))
            T, C, E = T[keep], C[keep], E[keep]
            for t2, c2, e2 in extra:
                T, C, E = np.concatenate([T, t2]), np.concatenate([C, c2]), np.concatenate([E, e2])
        side = render(T, C, E, -math.pi / 2, 0.0, W, H)  # lado derecho: canon a la derecha
        tq = render(T, C, E, -math.pi / 2 + 0.6, 0.35, W, H)
        tiles.append(np.concatenate([side, tq], 1))
    Image.fromarray(np.concatenate(tiles, 0)).save(out)


if __name__ == '__main__':
    main()
