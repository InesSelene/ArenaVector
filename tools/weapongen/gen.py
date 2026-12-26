#!/usr/bin/env python3
"""Generador nativo de armas de Arena Vector.

Escribe data/weapons/<arma>.glb (fabrica), data/weapons/<arma>/att_<ranura>_<id>.glb (piezas de accesorio),
data/weapons/lod/<arma>.glb (version ligera para tercera persona) y data/weapons/attachments.json, con el formato que
consume native/engine/model.cpp (ver data/README.md). Solo necesita Python 3 y numpy:

    python3 tools/weapongen/gen.py [arma ...]
"""
import json
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import weapons as W  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, '..', '..'))
OUT = os.path.join(ROOT, 'data', 'weapons')
SLOTS = ['optic', 'muzzle', 'barrel', 'mag', 'grip', 'stock']
FACTORY = {'muzzle': 'none', 'barrel': 'std', 'mag': 'std', 'grip': 'none', 'stock': 'std'}
GROUP_ORDER = ['body', 'barrel', 'stock', 'optic', 'grip', 'mag', 'bolt', 'slide']

# Paleta comun (color base lineal como glTF; los emisivos van en gamma, como siempre). Mismo aspecto en todas las armas.
MATS = {
    'wAnod': dict(base=(0.075, 0.08, 0.09)),   # aluminio anodizado negro
    'wSteel': dict(base=(0.12, 0.125, 0.135)),  # acero pavonado
    'wPoly': dict(base=(0.095, 0.097, 0.09)),   # polimero gris oscuro
    'wLite': dict(base=(0.36, 0.37, 0.39)),      # acero claro (tornillos, palancas)
    'wVoid': dict(base=(0.03, 0.03, 0.035)),
    'tcPrev': dict(base=(0.01, 0.07, 0.34)),     # color del equipo (lo sustituye el motor)
    'wGlass': dict(base=(0.06, 0.12, 0.16)),  # cristal de las miras
    'gShell': dict(base=(0.62, 0.16, 0.12)),     # cartucho de escopeta
    'hGlove': dict(base=(0.085, 0.075, 0.058)),  # guante tactico (tela y cuero sintetico)
    'hPad': dict(base=(0.035, 0.035, 0.035)),      # protector de nudillos
    'hCuff': dict(base=(0.04, 0.042, 0.04)),     # puno elastico de la manga
    'hSleeve': dict(base=(0.085, 0.095, 0.075)), # manga del traje
}
MAT_ORDER = ['wAnod', 'wSteel', 'wPoly', 'tcPrev', 'wVoid', 'gEm', 'wLite', 'wGlass', 'gShell', 'hGlove', 'hPad', 'hCuff', 'hSleeve']


def load_json(rel):
    with open(os.path.join(ROOT, 'data', rel)) as f:
        return json.load(f)


WEAPONS = load_json('weapons.json')['WEAPONS']
ATT = load_json('attachments.json')


def hex_rgb(h):
    h = h.lstrip('#')
    return tuple(int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4))


def mat_def(name, key):
    if name.startswith('gEm'):
        return {'name': name, 'pbrMetallicRoughness': {'baseColorFactor': [0, 0, 0, 1], 'metallicFactor': 0, 'roughnessFactor': 1},
                'emissiveFactor': list(hex_rgb(WEAPONS[key]['col']))}
    c = MATS[name]['base']
    return {'name': name, 'pbrMetallicRoughness': {'baseColorFactor': [c[0], c[1], c[2], 1], 'metallicFactor': 0.6, 'roughnessFactor': 0.5}}


def mat_rank(name):
    return MAT_ORDER.index('gEm') if name.startswith('gEm') else MAT_ORDER.index(name)


class Glb:
    def __init__(self):
        self.nodes, self.meshes, self.acc, self.views = [], [], [], []
        self.bin = bytearray()
        self.mats = []

    def mat_index(self, name, key):
        for i, m in enumerate(self.mats):
            if m['name'] == name:
                return i
        self.mats.append(mat_def(name, key))
        return len(self.mats) - 1

    def _view(self, data, target):
        while len(self.bin) % 4:
            self.bin.append(0)
        off = len(self.bin)
        self.bin += data
        self.views.append({'buffer': 0, 'byteOffset': off, 'byteLength': len(data), 'target': target})
        return len(self.views) - 1

    def _accessor(self, arr, ctype, typ, target, minmax=False):
        v = self._view(arr.tobytes(), target)
        a = {'bufferView': v, 'componentType': ctype, 'count': int(arr.shape[0] if typ == 'SCALAR' else arr.shape[0]), 'type': typ}
        if minmax:
            a['min'] = [float(x) for x in arr.min(0)]
            a['max'] = [float(x) for x in arr.max(0)]
        self.acc.append(a)
        return len(self.acc) - 1

    def mesh(self, part, key):
        prims = []
        for mat in sorted(part.mats(), key=mat_rank):
            P, N, T = part.arrays(mat)
            if not len(T):
                continue
            pa = self._accessor(P.astype(np.float32), 5126, 'VEC3', 34962, True)
            na = self._accessor(N.astype(np.float32), 5126, 'VEC3', 34962)
            idx = T.reshape(-1)
            ia = self._accessor(idx.astype(np.uint16 if len(P) < 65536 else np.uint32), 5123 if len(P) < 65536 else 5125, 'SCALAR', 34963)
            prims.append({'attributes': {'POSITION': pa, 'NORMAL': na}, 'indices': ia, 'material': self.mat_index(mat, key)})
        self.meshes.append({'primitives': prims})
        return len(self.meshes) - 1

    def node(self, name=None, parent=None, t=None, mesh=None):
        n = {}
        if name:
            n['name'] = name
        if t is not None and any(abs(x) > 1e-9 for x in t):
            n['translation'] = [float(x) for x in t]
        if mesh is not None:
            n['mesh'] = mesh
        self.nodes.append(n)
        i = len(self.nodes) - 1
        if parent is not None:
            self.nodes[parent].setdefault('children', []).append(i)
        return i

    def write(self, path):
        # el material por defecto de glTF no se usa: todas las primitivas llevan uno
        js = {'asset': {'version': '2.0', 'generator': 'arenavector tools/weapongen'}, 'scene': 0, 'scenes': [{'nodes': [0]}],
              'nodes': self.nodes, 'meshes': self.meshes, 'materials': self.mats, 'accessors': self.acc, 'bufferViews': self.views,
              'buffers': [{'byteLength': len(self.bin)}]}
        jb = json.dumps(js, separators=(',', ':')).encode()
        while len(jb) % 4:
            jb += b' '
        while len(self.bin) % 4:
            self.bin.append(0)
        total = 12 + 8 + len(jb) + 8 + len(self.bin)
        with open(path, 'wb') as f:
            f.write(struct.pack('<III', 0x46546C67, 2, total))
            f.write(struct.pack('<II', len(jb), 0x4E4F534A))
            f.write(jb)
            f.write(struct.pack('<II', len(self.bin), 0x004E4942))
            f.write(self.bin)


def write_weapon(b, path, names=True):
    """Arma de fabrica. Devuelve {grupo: (primer triangulo, cuenta)} en el orden en que el cargador recorre los nodos."""
    g = Glb()
    root = g.node(b.key)
    bones = {}
    ranges = {}
    tri = 0
    for name in GROUP_ORDER:
        part = b.groups.get(name)
        if part is None or part.tris() == 0:
            continue
        bone = b.bone.get(name)
        parent = root
        off = (0, 0, 0)
        if bone:
            if bone not in bones:
                bones[bone] = g.node(bone, root, b.pivot.get(bone, (0, 0, 0)))
            parent = bones[bone]
            off = tuple(-x for x in b.pivot.get(bone, (0, 0, 0)))
        m = g.mesh(part, b.key)
        g.node('mesh_' + name, parent, off, m)
        n = part.tris()
        ranges[name] = (tri, n)
        tri += n
    if names:
        for k in ('muzzle', 'grip', 'fore', 'charge', 'optic_eye'):
            g.node(k, root, b.nodes[k])
    g.write(path)
    return ranges, tri


def write_part(b, o, path):
    g = Glb()
    root = g.node('att')
    bone = o['bone']
    parent, off = root, (0, 0, 0)
    if bone:
        piv = b.pivot.get(bone, (0, 0, 0))
        parent = g.node(bone, root, piv)
        off = tuple(-x for x in piv)
    else:
        parent = g.node('part', root)
    m = g.mesh(o['part'], b.key)
    g.node('mesh_part', parent, off, m)
    g.write(path)


def r6(v):
    return [round(float(x), 6) for x in v]


def gen(key):
    W.LOD = False
    b = fit_fore(W.BUILDERS[key]())
    os.makedirs(os.path.join(OUT, key), exist_ok=True)
    for f in os.listdir(os.path.join(OUT, key)):
        if f.startswith('att_') and f.endswith('.glb'):
            os.remove(os.path.join(OUT, key, f))
    ranges, factory = write_weapon(b, os.path.join(OUT, key + '.glb'))
    allowed = ATT['allowed'].get(key, {})
    defaults = dict(FACTORY)
    defaults['optic'] = ATT['defaults'].get(key, 'iron')
    slots = {}
    for slot in SLOTS:
        if slot not in allowed:
            continue
        slots[slot] = {}
        for oid in allowed[slot]:
            o = b.opts.get((slot, oid))
            if o is None:
                raise SystemExit(f'{key}: falta la opcion {slot}:{oid}')
            e = {'hide': [list(ranges[gname]) for gname in o['hide'] if gname in ranges], 'd': {k: r6(v) for k, v in o['d'].items()}}
            hidden = sum(ranges[gname][1] for gname in o['hide'] if gname in ranges)
            add = 0
            if o['part'] is not None and o['part'].tris():
                rel = f'{key}/att_{slot}_{oid}.glb'
                write_part(b, o, os.path.join(OUT, rel))
                e['file'] = rel
                add = o['part'].tris()
            if o['follow']:
                e['followBarrel'] = True
            e['tris'] = factory - hidden + add
            slots[slot][oid] = e
    # version ligera
    W.LOD = True
    bl = fit_fore(W.BUILDERS[key]())
    W.LOD = False
    os.makedirs(os.path.join(OUT, 'lod'), exist_ok=True)
    _, lodTris = write_weapon(bl, os.path.join(OUT, 'lod', key + '.glb'))
    return {'factoryTris': factory, 'lodTris': lodTris, 'defaults': defaults, 'slots': slots, 'pairs': []}


# altura de la cara inferior del guardamanos bajo el nodo fore (la palma de la mano izquierda se apoya ahi)
FORE_Y = {'rifle': -0.042, 'carbine': -0.042, 'smg': -0.039, 'shotgun': -0.0325, 'rail': -0.0226, 'arc': -0.044, 'launcher': -0.116}


def fit_fore(b):
    """Sube el nodo fore a la superficie del guardamanos; las empunaduras verticales conservan su punto absoluto."""
    y = FORE_Y.get(b.key)
    if y is None:
        return b
    f = b.nodes['fore']
    lift = y - f[1]
    b.nodes['fore'] = (f[0], y, f[2])
    for o in b.opts.values():
        if 'fore' in o['d']:
            d = o['d']['fore']
            o['d']['fore'] = (d[0], d[1] - lift, d[2])
    return b


def write_hands():
    """data/weapons/hands/hand_r.glb y hand_l.glb: manos de la vista en primera persona (origen = nodo grip / fore)."""
    import hands as H
    os.makedirs(os.path.join(OUT, 'hands'), exist_ok=True)
    for name, fn in (('hand_r', H.hand_right), ('hand_l', H.hand_left), ('hand_lv', H.hand_left_vert)):
        b = W.Build(name)
        b.groups['body'] = fn()
        b.bone['body'] = None
        _, n = write_weapon(b, os.path.join(OUT, 'hands', name + '.glb'), names=False)
        print(f"{name:9s} {n:5d} tri")


def main():
    keys = sys.argv[1:] or list(W.BUILDERS.keys())
    path = os.path.join(OUT, 'attachments.json')
    data = {'version': 1, 'generator': 'tools/weapongen', 'weapons': {}}
    if os.path.exists(path):
        with open(path) as f:
            old = json.load(f)
        if old.get('generator') == 'tools/weapongen':
            data['weapons'] = old.get('weapons', {})
    for k in keys:
        data['weapons'][k] = gen(k)
        w = data['weapons'][k]
        print(f"{k:9s} fabrica {w['factoryTris']:5d} tri   lod {w['lodTris']:5d} tri")
    data['weapons'] = {k: data['weapons'][k] for k in W.BUILDERS if k in data['weapons']}
    write_hands()
    with open(path, 'w') as f:
        json.dump(data, f, indent=1)
        f.write('\n')


if __name__ == '__main__':
    main()
