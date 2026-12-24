"""Diseno de las 8 armas de Arena Vector (motor nativo). Estilo comun: receptor de metal anodizado, rail superior con
dientes en todas las armas, miras y accesorios montados sobre el rail con abrazaderas, polimero en empunaduras y culatas,
acentos emisivos pequenos (contador de municion, LED de la mira) y una franja del color del equipo.

Cada arma devuelve un `Build` con grupos de geometria por pieza (cuerpo, canon, culata, mira, cargador, cerrojo, corredera)
y las opciones de accesorio como piezas sueltas, ya colocadas en el espacio del arma.
"""
import math

import numpy as np

from geom import Part, box, cyl, disc, profile, rail, rot, torus, vents

LOD = False  # True = version ligera (bots/tercera persona): menos lados y sin detalles pequenos


def seg(n):
    return max(6, n // 2) if LOD else n


def bev(b):
    return 0.0 if LOD else b


def detail():
    return not LOD


class Build:
    def __init__(self, key):
        self.key = key
        self.groups = {}  # nombre -> Part (body, barrel, stock, optic, grip, mag, bolt, slide)
        self.bone = {}  # grupo -> nodo animable ('mag', 'bolt', 'slide') o None
        self.nodes = {}  # muzzle, grip, fore, charge, optic_eye -> (x, y, z)
        self.pivot = {}  # mag/bolt/slide -> posicion del nodo
        self.opts = {}  # (ranura, id) -> dict(part=Part|None, bone=str|None, hide=[grupos], d={nodo: delta}, follow=bool)

    def g(self, name, bone=None):
        if name not in self.groups:
            self.groups[name] = Part()
            self.bone[name] = bone
        return self.groups[name]

    def opt(self, slot, oid, part=None, bone=None, hide=(), d=None, follow=False):
        self.opts[(slot, oid)] = dict(part=part, bone=bone, hide=list(hide), d=d or {}, follow=follow)


# ---------------------------------------------------------------- piezas comunes


def pistol_grip(p, z, y, mat='wPoly', h=0.12, ang=0.28, w=0.034):
    """Empunadura de pistola: (z, y) = arriba delante. Inclinada hacia atras, con estrias."""
    t = math.tan(ang)
    prof = [(z + 0.012, y), (z - 0.05, y), (z - 0.05 - h * t - 0.006, y - h), (z - 0.004 - h * t + 0.008, y - h - 0.004),
            (z + 0.008 - h * t * 0.5, y - h * 0.5), (z + 0.016, y - 0.02)]
    profile(p, mat, prof, w, bevel=bev(0.007))
    if detail():  # paneles laterales de agarre (texturizados), inclinados como la empunadura
        box(p, 'wAnod', (0, 0, 0), (w * 1.04, h * 0.6, 0.034), bevel=0.002, M=rot(rx=ang, t=(0, y - h * 0.52, z - 0.019 - h * 0.52 * t)))
    box(p, 'tcPrev', (0, y - h + 0.008, z - 0.03 - h * t), (w * 1.04, 0.008, 0.03), bevel=bev(0.002))


def trigger(p, z, y):
    """Guardamonte y gatillo bajo el receptor."""
    profile(p, 'wAnod', [(z + 0.045, y), (z + 0.05, y - 0.045), (z - 0.035, y - 0.05), (z - 0.035, y - 0.043), (z + 0.04, y - 0.039), (z + 0.036, y)], 0.012)
    profile(p, 'wLite', [(z + 0.008, y), (z + 0.014, y - 0.025), (z + 0.004, y - 0.03), (z - 0.002, y - 0.006)], 0.006)


def screws(p, pts, r=0.0045, x=1):
    if not detail():
        return
    for (y, z) in pts:
        for sx in (-1, 1) if x == 2 else (x,):
            cyl(p, 'wLite', (sx * 0.0, y, z), r, 0.004, seg=seg(8), axis='x', M=rot(t=(0, 0, 0)))


def side_screws(p, xs, pts, r=0.004):
    if not detail():
        return
    for x in xs:
        for (y, z) in pts:
            cyl(p, 'wLite', (x, y, z), r, 0.003, seg=8, axis='x')


def barrel(p, z0, z1, y, r=0.011, mat='wSteel', fluted=True):
    cyl(p, mat, (0, y, (z0 + z1) / 2), r, z1 - z0, seg=seg(14), caps=False)
    cyl(p, 'wAnod', (0, y, z1 - 0.006), r * 1.15, 0.012, seg=seg(14), inner=r * 0.5)  # corona con el anima
    if fluted and detail():
        for i in range(6):  # estrias del canon
            a = 2 * math.pi * i / 6
            box(p, 'wAnod', (math.cos(a) * r * 0.97, y + math.sin(a) * r * 0.97, (z0 + z1) / 2), (0.003, 0.003, (z1 - z0) * 0.7),
                M=None)


def gas_block(p, z, y_bore, y_top):
    box(p, 'wAnod', (0, (y_bore + y_top) / 2, z), (0.03, y_top - y_bore + 0.02, 0.028), bevel=bev(0.004))


def handguard(p, z0, z1, y0, y1, w=0.05, mat='wAnod', slots=True, bottom_rail=True):
    """Guardamanos tipo M-LOK: tubo octogonal con ventanas y rail inferior."""
    L = z1 - z0
    box(p, mat, (0, (y0 + y1) / 2, (z0 + z1) / 2), (w, y1 - y0, L), bevel=bev(0.012))
    if slots and detail():
        n = max(2, int((L - 0.04) / 0.036))
        for i in range(n):
            z = z0 + 0.02 + (i + 0.5) * (L - 0.04) / n
            for sx in (-1, 1):
                for yy in (0.62, 0.3):
                    box(p, 'wVoid', (sx * (w / 2 + 0.0008), y0 + (y1 - y0) * yy, z), (0.002, (y1 - y0) * 0.14, (L - 0.04) / n * 0.62), bevel=0.0008)
    if bottom_rail:
        rail(p, 'wAnod', z0 + 0.02, z1 - 0.02, y0 - 0.012, width=0.022, teeth=detail())
        # el rail inferior cuelga: se gira dando la vuelta en y (los dientes quedan abajo)


def top_rail(p, z0, z1, y, w=0.024):
    rail(p, 'wAnod', z0, z1, y, width=w, teeth=detail())


def mount(p, z, y_rail, h, w=0.03, L=0.03):
    """Abrazadera de mira sobre el rail (base que abraza los dientes + poste)."""
    box(p, 'wAnod', (0, y_rail + 0.016, z), (w, 0.014, L), bevel=bev(0.003))
    box(p, 'wSteel', (0, y_rail + 0.016 + h / 2, z), (w * 0.55, h, L * 0.7), bevel=bev(0.002))
    if detail():
        cyl(p, 'wLite', (w / 2 + 0.002, y_rail + 0.016, z), 0.005, 0.006, seg=8, axis='x')  # palanca/tornillo


def ammo_counter(p, x, y, z, key):
    box(p, 'wVoid', (x, y, z), (0.002, 0.016, 0.026))
    box(p, 'gEm' + key, (x + 0.0012 * (1 if x > 0 else -1), y, z), (0.0012, 0.009, 0.018))


def quad_z(p, mat, c, w, h, face=1):
    """Rectangulo plano perpendicular a z que solo se ve desde delante (face=1) o desde atras (-1)."""
    x, y, z = c
    pts = [[x - w / 2, y - h / 2, z], [x + w / 2, y - h / 2, z], [x + w / 2, y + h / 2, z], [x - w / 2, y + h / 2, z]]
    tri = [[0, 1, 2], [0, 2, 3]] if face > 0 else [[0, 2, 1], [0, 3, 2]]
    p.add(mat, pts, [[0, 0, face]] * 4, tri)


# ---------------------------------------------------------------- miras (todas sobre el rail; yr = cara superior del rail)

RAIL_H = 0.013  # altura del rail con dientes


def optic_iron(b, yr, zr, zf, front_h=None):
    """Alza plegable atras (zr) y punto de mira delante (zf). Devuelve el ojo."""
    p = Part()
    y0 = yr + RAIL_H
    box(p, 'wAnod', (0, y0 + 0.006, zr), (0.03, 0.012, 0.03), bevel=bev(0.003))
    for sx in (-1, 1):  # orejas del alza
        box(p, 'wSteel', (sx * 0.011, y0 + 0.022, zr), (0.005, 0.024, 0.012), bevel=bev(0.0012))
    box(p, 'wSteel', (0, y0 + 0.015, zr), (0.012, 0.01, 0.008))
    torus(p, 'wSteel', (0, y0 + 0.026, zr), 0.0055, 0.0022, seg=seg(12), rseg=4)  # apertura (anillo: se ve a traves)
    fh = 0.034 if front_h is None else front_h
    box(p, 'wAnod', (0, y0 + 0.006, zf), (0.03, 0.012, 0.03), bevel=bev(0.003))
    for sx in (-1, 1):  # orejas de proteccion
        box(p, 'wSteel', (sx * 0.011, y0 + 0.012 + fh / 2, zf), (0.004, fh, 0.016), bevel=bev(0.001))
    box(p, 'wLite', (0, y0 + 0.012 + fh * 0.45, zf), (0.0028, fh * 0.9, 0.004))
    if detail():
        box(p, 'gEm' + b.key, (0, y0 + 0.012 + fh * 0.9, zf), (0.0034, 0.004, 0.0042))  # punto luminoso (tritio)
    eye = (0, y0 + 0.026, zr - 0.2)
    return p, eye


def optic_red(b, yr, z, compact=False):
    """Reflex de punto rojo: ventana abierta inclinada sobre una base baja."""
    p = Part()
    y0 = yr + RAIL_H
    L = 0.05 if compact else 0.058
    box(p, 'wAnod', (0, y0 + 0.008, z), (0.032, 0.016, L), bevel=bev(0.004))
    wy = y0 + 0.032
    # aro de la ventana (marco trapezoidal)
    for sx in (-1, 1):
        box(p, 'wAnod', (sx * 0.017, wy, z + L / 2 - 0.012), (0.005, 0.034, 0.012), bevel=bev(0.0015))
    box(p, 'wAnod', (0, wy + 0.018, z + L / 2 - 0.012), (0.039, 0.006, 0.012), bevel=bev(0.0015))
    disc(p, 'wGlass', (0, wy, z + L / 2 - 0.012), 0.0145, seg=seg(14), face=1)  # cristal: solo la cara delantera (desde el ojo no tapa)
    if detail():
        box(p, 'gEm' + b.key, (0, y0 + 0.0165, z - L / 2 + 0.008), (0.008, 0.002, 0.006))  # LED
        cyl(p, 'wLite', (0.018, y0 + 0.008, z - 0.008), 0.0055, 0.004, seg=10, axis='x')  # rueda de brillo
    eye = (0, wy, z - 0.2)
    return p, eye


def optic_holo(b, yr, z):
    """Holografica: caja con capucha, ventana rectangular y boton lateral."""
    p = Part()
    y0 = yr + RAIL_H
    L = 0.085
    box(p, 'wAnod', (0, y0 + 0.008, z), (0.036, 0.016, L), bevel=bev(0.004))  # base
    wy = y0 + 0.036
    hood = [(z + L / 2, y0 + 0.014), (z + L / 2, wy + 0.022), (z - L / 2 + 0.01, wy + 0.022), (z - L / 2 + 0.01, y0 + 0.014)]
    for sx in (-1, 1):
        profile(p, 'wAnod', hood, 0.005, x0=sx * 0.0215, bevel=bev(0.0012))
    box(p, 'wAnod', (0, wy + 0.0235, z + 0.005), (0.048, 0.006, L - 0.01), bevel=bev(0.002))  # techo
    quad_z(p, 'wGlass', (0, wy, z + L / 2 - 0.006), 0.038, 0.036)  # cristal delantero (una sola cara, hacia fuera)
    if detail():
        for i in range(3):
            box(p, 'wLite', (0.0245, y0 + 0.022, z - 0.02 + i * 0.012), (0.003, 0.006, 0.008), bevel=0.001)
        box(p, 'gEm' + b.key, (0.0245, y0 + 0.034, z + 0.02), (0.0026, 0.004, 0.006))
    eye = (0, wy, z - 0.2)
    return p, eye


ACOG_R = 0.0285  # radio del ocular; el HUD dibuja su aro con r/d = 0.0285/0.15


def optic_acog(b, yr, z):
    """Prismatica 2x: cuerpo de aluminio con objetivo grande, ocular trasero y fibra optica arriba."""
    p = Part()
    y0 = yr + RAIL_H
    ay = y0 + 0.042
    L = 0.12
    mount(p, z - 0.025, yr, 0.016, w=0.032, L=0.03)
    mount(p, z + 0.03, yr, 0.016, w=0.032, L=0.03)
    # el eje optico queda libre (tubos abiertos y cristal de una cara): desde el ojo se ve a traves, el HUD pone la reticula
    box(p, 'wAnod', (0, ay - 0.026, z), (0.04, 0.016, 0.075), bevel=bev(0.005))  # carcasa del prisma (bajo el eje)
    for sx in (-1, 1):
        box(p, 'wAnod', (sx * 0.021, ay - 0.008, z), (0.008, 0.03, 0.07), bevel=bev(0.003))
    cyl(p, 'wAnod', (0, ay, z), 0.024, 0.07, seg=seg(16), inner=0.022)  # interior negro: tapa lo que hay fuera del tubo
    cyl(p, 'wAnod', (0, ay, z + L / 2 - 0.018), 0.026, 0.036, seg=seg(16), r2=0.03, inner=0.024)
    cyl(p, 'wAnod', (0, ay, z - L / 2 + 0.016), ACOG_R + 0.004, 0.032, seg=seg(16), inner=ACOG_R)
    disc(p, 'wGlass', (0, ay, z + L / 2 - 0.004), 0.028, seg=seg(16), face=1)
    torus(p, 'wAnod', (0, ay, z - L / 2 + 0.002), ACOG_R + 0.002, 0.0025, seg=seg(16), rseg=4)
    if detail():
        box(p, 'gEm' + b.key, (0, ay + 0.024, z + 0.005), (0.006, 0.004, 0.06), bevel=0.0015)  # fibra optica
        for sx in (-1, 1):
            cyl(p, 'wLite', (sx * 0.021, ay - 0.004, z), 0.006, 0.004, seg=10, axis='x')  # torretas
    eye = (0, ay, z - L / 2 + 0.002 - 0.15)
    return p, eye


def optic_scope4(b, yr, z, L=0.26):
    """Telescopio 4x: tubo de 30 mm con anillas, torretas y parasol."""
    p = Part()
    y0 = yr + RAIL_H
    sy = y0 + 0.05
    for dz in (-0.06, 0.06):  # anillas
        box(p, 'wAnod', (0, y0 + 0.008, z + dz), (0.034, 0.016, 0.026), bevel=bev(0.003))
        box(p, 'wAnod', (0, (y0 + sy) / 2 + 0.006, z + dz), (0.014, sy - y0 - 0.02, 0.02), bevel=bev(0.002))
        torus(p, 'wAnod', (0, sy, z + dz), 0.0175, 0.004, seg=seg(14), rseg=4)
    cyl(p, 'wSteel', (0, sy, z), 0.015, L * 0.55, seg=seg(16), caps=False)
    cyl(p, 'wSteel', (0, sy, z + L * 0.36), 0.024, L * 0.22, seg=seg(16), r2=0.026, caps=False)  # objetivo
    cyl(p, 'wSteel', (0, sy, z + L * 0.23), 0.015, 0.05, seg=seg(16), r2=0.024, caps=False)
    cyl(p, 'wAnod', (0, sy, z - L * 0.37), 0.02, L * 0.2, seg=seg(16), caps=False)  # ocular
    cyl(p, 'wSteel', (0, sy, z - L * 0.25), 0.02, 0.04, seg=seg(16), r2=0.015, caps=False)
    disc(p, 'wGlass', (0, sy, z + L * 0.47), 0.025, seg=seg(16), face=1)
    disc(p, 'wGlass', (0, sy, z - L * 0.47), 0.019, seg=seg(16), face=-1)
    cyl(p, 'wAnod', (0, sy + 0.022, z), 0.009, 0.016, seg=seg(12), axis='y')  # torreta de elevacion
    cyl(p, 'wAnod', (0.022, sy, z), 0.009, 0.016, seg=seg(12), axis='x')  # deriva
    if detail():
        cyl(p, 'wLite', (0, sy + 0.031, z), 0.0095, 0.003, seg=12, axis='y')
        torus(p, 'gEm' + b.key, (0, sy, z + L * 0.47), 0.0255, 0.0016, seg=16, rseg=3)
    eye = (0, sy, z - L * 0.47 - 0.09)
    return p, eye


# ---------------------------------------------------------------- bocas, canones, cargadores, empunaduras, culatas


def muzzle_dev(b, kind, mz, r):
    """Dispositivos de boca colocados en la boca de fabrica mz; devuelven (pieza, avance de la boca)."""
    p = Part()
    x, y, z = mz
    if kind == 'supp':
        L = 0.2
        cyl(p, 'wAnod', (0, y, z + 0.012), r * 1.6, 0.024, seg=seg(12))
        cyl(p, 'wSteel', (0, y, z + L / 2 + 0.01), r * 2.3, L - 0.02, seg=seg(16), caps=False)
        cyl(p, 'wAnod', (0, y, z + L - 0.004), r * 2.3, 0.012, seg=seg(16), inner=r * 0.7)
        if detail():
            for i in range(5):
                torus(p, 'wAnod', (0, y, z + 0.04 + i * 0.03), r * 2.3, 0.0018, seg=16, rseg=3)
        return p, L
    if kind == 'brake':
        L = 0.05
        cyl(p, 'wSteel', (0, y, z + L / 2), r * 1.6, L, seg=seg(10), smooth=False, inner=r * 0.6)
        if detail():
            for i in range(3):
                for sx in (-1, 1):
                    box(p, 'wVoid', (sx * r * 1.55, y, z + 0.012 + i * 0.013), (0.003, r * 1.6, 0.006))
        return p, L
    # compensador
    L = 0.04
    cyl(p, 'wSteel', (0, y, z + L / 2), r * 1.45, L, seg=seg(12), inner=r * 0.6)
    if detail():
        for i in range(3):
            box(p, 'wVoid', (0, y + r * 1.42, z + 0.01 + i * 0.011), (r * 1.2, 0.003, 0.005))
    return p, L


def curved_mag(p, top, z, w=0.026, L=0.15, depth=0.035, curve=0.05, window=True, key='rifle', ribs=4):
    """Cargador curvo de fusil (perfil lateral). top = y superior; z = centro delantero-trasero."""
    n = 6
    front, back = [], []
    for i in range(n + 1):
        t = i / n
        y = top - L * t
        dz = curve * t * t
        front.append((z + depth / 2 + dz, y))
        back.append((z - depth / 2 + dz * 0.9, y))
    prof = front + back[::-1]
    profile(p, 'wPoly', prof, w, bevel=bev(0.004))
    box(p, 'wAnod', (0, top - L - 0.005, z + curve * 1.0), (w + 0.004, 0.012, depth + 0.012), bevel=bev(0.003), M=rot(rx=-0.35, t=(0, 0, 0)) if False else None)
    if detail():
        for i in range(ribs):
            t = 0.3 + 0.15 * i
            box(p, 'wAnod', (0, top - L * t, z + curve * t * t + 0.0005), (w + 0.0015, 0.004, depth * 0.8))
        if window:
            box(p, 'gEm' + key, (w / 2 + 0.0005, top - L * 0.42, z + curve * 0.2), (0.0012, L * 0.4, 0.006))


def straight_mag(p, top, z, w=0.024, L=0.12, depth=0.032, ang=0.0, key='smg', mat='wPoly', window=True):
    s = math.tan(ang)
    prof = [(z + depth / 2, top), (z - depth / 2, top), (z - depth / 2 - L * s, top - L), (z + depth / 2 - L * s, top - L)]
    profile(p, mat, prof, w, bevel=bev(0.004))
    box(p, 'wAnod', (0, top - L - 0.005, z - L * s), (w + 0.004, 0.012, depth + 0.01), bevel=bev(0.003))
    if detail() and window:
        box(p, 'gEm' + key, (w / 2 + 0.0005, top - L * 0.45, z - L * 0.45 * s), (0.0012, L * 0.5, 0.005))


def vgrip(p, z, y, kind='vert'):
    """Empunadura delantera bajo el rail inferior (y = cara inferior del rail)."""
    box(p, 'wAnod', (0, y - 0.006, z), (0.03, 0.012, 0.034), bevel=bev(0.003))
    if kind == 'vert':
        cyl(p, 'wPoly', (0, y - 0.05, z), 0.015, 0.08, seg=seg(12), axis='y', r2=0.016)
        cyl(p, 'wAnod', (0, y - 0.092, z), 0.017, 0.008, seg=seg(12), axis='y')
        if detail():
            for i in range(3):
                torus(p, 'wAnod', (0, y - 0.03 - i * 0.02, z), 0.0158, 0.0016, seg=12, rseg=3, axis='y')
    else:  # angulada
        profile(p, 'wPoly', [(z + 0.035, y - 0.01), (z - 0.04, y - 0.01), (z - 0.05, y - 0.03), (z + 0.035, y - 0.052)], 0.028, bevel=bev(0.005))


def stock_adj(p, z0, y, kind='std', team=True):
    """Culata telescopica (z0 = final del receptor, y = eje del tubo)."""
    cyl(p, 'wAnod', (0, y, z0 - 0.07), 0.014, 0.14, seg=seg(12))  # tubo
    if kind == 'light':
        profile(p, 'wPoly', [(z0 - 0.04, y + 0.02), (z0 - 0.2, y + 0.02), (z0 - 0.21, y - 0.08), (z0 - 0.185, y - 0.08), (z0 - 0.17, y - 0.01), (z0 - 0.04, y - 0.012)], 0.026, bevel=bev(0.004))
        profile(p, 'wAnod', [(z0 - 0.2, y + 0.024), (z0 - 0.216, y + 0.024), (z0 - 0.226, y - 0.084), (z0 - 0.21, y - 0.084)], 0.032)
        return
    if kind == 'heavy':
        prof = [(z0 - 0.02, y + 0.035), (z0 - 0.22, y + 0.045), (z0 - 0.235, y - 0.1), (z0 - 0.15, y - 0.1), (z0 - 0.06, y - 0.03), (z0 - 0.02, y - 0.025)]
        profile(p, 'wPoly', prof, 0.04, bevel=bev(0.008))
        box(p, 'wAnod', (0, y + 0.05, z0 - 0.15), (0.026, 0.014, 0.09), bevel=bev(0.004))  # carrillera
        profile(p, 'wVoid', [(z0 - 0.232, y + 0.045), (z0 - 0.244, y + 0.045), (z0 - 0.258, y - 0.1), (z0 - 0.247, y - 0.1)], 0.044)
        if team:
            box(p, 'tcPrev', (0, y - 0.03, z0 - 0.1), (0.041, 0.012, 0.07))
        return
    prof = [(z0 - 0.06, y + 0.03), (z0 - 0.21, y + 0.035), (z0 - 0.225, y - 0.09), (z0 - 0.185, y - 0.09), (z0 - 0.15, y - 0.03), (z0 - 0.06, y - 0.02)]
    profile(p, 'wPoly', prof, 0.034, bevel=bev(0.006))
    profile(p, 'wVoid', [(z0 - 0.165, y + 0.012), (z0 - 0.196, y + 0.014), (z0 - 0.2, y - 0.05), (z0 - 0.18, y - 0.05)], 0.036)  # hueco (lectura)
    profile(p, 'wAnod', [(z0 - 0.212, y + 0.038), (z0 - 0.226, y + 0.038), (z0 - 0.24, y - 0.094), (z0 - 0.226, y - 0.094)], 0.036)  # cantonera
    if team:  # franja de equipo en el costado (encima taparia la vista al apuntar)
        box(p, 'tcPrev', (0, y - 0.005, z0 - 0.11), (0.0352, 0.01, 0.06))


# ---------------------------------------------------------------- armas


def weapon_rifle(key='rifle', carbine=False):
    """Fusil de pulsos (AR moderno, receptor alto) y carabina de tirador (mismo esqueleto, canon largo y mira 2x)."""
    b = Build(key)
    body = b.g('body')
    yb = 0.02  # eje del anima
    top = 0.085  # cara superior del receptor
    zr0, zr1 = -0.13, 0.12  # receptor
    # receptor superior e inferior
    profile(body, 'wAnod', [(zr1, top), (zr0 + 0.02, top), (zr0, top - 0.02), (zr0, 0.0), (zr1, 0.0)], 0.05, bevel=bev(0.007))
    profile(body, 'wSteel', [(zr1 - 0.02, 0.0), (zr0 + 0.01, 0.0), (zr0 + 0.005, -0.045), (zr0 + 0.06, -0.045), (zr1 - 0.05, -0.02), (zr1 - 0.02, -0.02)], 0.046, bevel=bev(0.006))
    # pozo del cargador
    box(body, 'wSteel', (0, -0.035, 0.08), (0.044, 0.05, 0.06), bevel=bev(0.005))
    box(body, 'wVoid', (0.0235, 0.04, 0.01), (0.002, 0.026, 0.07), bevel=0.001)  # ventana de expulsion
    if detail():
        vents(body, 'wVoid', 0.0255, 0.06, -0.1, -0.03, 4, h=0.012, w=0.006)
        side_screws(body, (0.0255, -0.0255), [(0.01, -0.1), (0.01, 0.09), (-0.03, -0.05)])
        box(body, 'wLite', (-0.026, 0.02, -0.06), (0.004, 0.008, 0.02), bevel=0.001)  # selector
        ammo_counter(body, -0.0262, 0.055, 0.0, key)
    box(body, 'tcPrev', (0.0256, 0.072, 0.03), (0.002, 0.008, 0.12))
    top_rail(body, zr0 + 0.01, zr1 + (0.18 if carbine else 0.14), top)
    hg0, hg1 = zr1, zr1 + (0.36 if carbine else 0.3)
    handguard(body, hg0, hg1, -0.03, top - 0.004, w=0.052)
    trigger(body, -0.045, -0.045)
    pistol_grip(body, -0.1, -0.045)
    # canon (grupo propio para cambiarlo)
    mz_z = 0.8 if carbine else 0.58
    bar = b.g('barrel')
    barrel(bar, hg1 - 0.06, mz_z, yb, r=0.0115 if carbine else 0.011)
    if not carbine:
        gas_block(bar, hg1 + 0.01, yb, yb + 0.03)
    else:
        cyl(bar, 'wAnod', (0, yb, hg1 + 0.03), 0.019, 0.05, seg=seg(12))
    # cerrojo (palanca de carga a la izquierda, se mueve atras al disparar)
    b.pivot['bolt'] = (-0.038 if carbine else -0.041, 0.06, 0.12 if carbine else 0.0)
    bolt = b.g('bolt', 'bolt')
    bx = b.pivot['bolt']
    box(bolt, 'wLite', (-0.031, 0.06, bx[2] - 0.02), (0.016, 0.012, 0.026), bevel=bev(0.003))
    box(bolt, 'wSteel', (0.021, 0.04, 0.01), (0.004, 0.02, 0.05))  # tapa del cerrojo (visible en la ventana)
    # culata
    stock_adj(b.g('stock'), zr0 + 0.01, 0.045)
    # cargador
    b.pivot['mag'] = (0, -0.14, 0.06 if carbine else 0.08)
    m = b.g('mag', 'mag')
    mzc = 0.075 if carbine else 0.08
    curved_mag(m, -0.04, mzc, curve=0.04 if carbine else 0.05, L=0.15 if carbine else 0.16, key=key)
    # mira por defecto
    yr = top
    zo = -0.02
    if carbine:
        op, eye = optic_acog(b, yr, zo)
        b.groups['optic'] = op
    else:
        op, eye = optic_holo(b, yr, zo + 0.005)
        b.groups['optic'] = op
    b.bone['optic'] = None
    mz = (0, yb, mz_z)
    b.nodes.update(muzzle=mz, grip=(0, -0.12, -0.12), fore=(0, -0.07, 0.3 if carbine else 0.22), charge=(0, 0.1, -0.05), optic_eye=eye)
    # ---- opciones
    for oid, fn in (('iron', None), ('holo', optic_holo), ('red', optic_red), ('acog', optic_acog), ('scope4', optic_scope4)):
        if oid == ('acog' if carbine else 'holo'):
            b.opt('optic', oid)
            continue
        if oid == 'iron':
            p, e = optic_iron(b, yr, zr0 + 0.03, zr1 + (0.15 if carbine else 0.12))
        elif oid == 'holo':
            p, e = fn(b, yr, zo + 0.005)
        elif oid == 'scope4':
            p, e = fn(b, yr, zo + 0.02)
        else:
            p, e = fn(b, yr, zo)
        b.opt('optic', oid, p, hide=['optic'], d={'optic_eye': tuple(np.subtract(e, eye))})
    r = 0.0115 if carbine else 0.011
    for kind in ('supp', 'brake', 'comp'):
        p, L = muzzle_dev(b, kind, mz, r)
        b.opt('muzzle', kind, p, d={'muzzle': (0, 0, L)}, follow=True)
    b.opt('muzzle', 'none')
    for oid, dz in (('long', 0.12), ('short', -0.066)):
        p = Part()
        barrel(p, hg1 - 0.06, mz_z + dz, yb, r=r)
        if not carbine:
            gas_block(p, hg1 + 0.01, yb, yb + 0.03)
        else:
            cyl(p, 'wAnod', (0, yb, hg1 + 0.03), 0.019, 0.05, seg=seg(12))
        b.opt('barrel', oid, p, hide=['barrel'], d={'muzzle': (0, 0, dz)})
    b.opt('barrel', 'std')
    p = Part()
    curved_mag(p, -0.04, mzc, curve=0.06, L=0.205, key=key, ribs=5)
    b.opt('mag', 'ext', p, bone='mag', hide=['mag'], d={'mag': (0, -0.043, -0.013)})
    p = Part()  # cargador doble (acoplado lado a lado)
    curved_mag(p, -0.04, mzc, curve=0.04, L=0.15, key=key, w=0.024)
    pp = Part()
    curved_mag(pp, -0.05, mzc + 0.005, curve=0.04, L=0.15, key=key, w=0.024, window=False)
    p.merge(pp.transformed(rot(t=(0.027, 0, 0))))
    box(p, 'wAnod', (0.0135, -0.12, mzc + 0.02), (0.006, 0.03, 0.03))
    b.opt('mag', 'fast', p, bone='mag', hide=['mag'])
    b.opt('mag', 'std')
    yrb = -0.03 - 0.012
    for oid, zf, dfore in (('vert', 0.22 if not carbine else 0.3, (0, -0.05, 0.04)), ('angled', 0.27 if not carbine else 0.34, (0, -0.04, 0.085))):
        p = Part()
        f = b.nodes['fore']
        gz = f[2] + dfore[2]
        vgrip(p, gz, yrb, oid)
        b.opt('grip', oid, p, d={'fore': dfore})
    b.opt('grip', 'none')
    for oid in ('light', 'heavy'):
        p = Part()
        stock_adj(p, zr0 + 0.01, 0.045, oid)
        b.opt('stock', oid, p, hide=['stock'])
    b.opt('stock', 'std')
    return b


def weapon_smg():
    """Subfusil compacto: receptor corto con cargador vertical recto, canon carenado y culata plegable."""
    key = 'smg'
    b = Build(key)
    body = b.g('body')
    yb, top = 0.02, 0.082
    zr0, zr1 = -0.12, 0.2
    profile(body, 'wAnod', [(zr1, top), (zr0 + 0.02, top), (zr0, top - 0.025), (zr0, -0.02), (0.13, -0.02), (zr1, 0.0)], 0.048, bevel=bev(0.008))
    profile(body, 'wPoly', [(0.03, -0.02), (-0.12, -0.02), (-0.12, -0.04), (0.02, -0.045)], 0.044, bevel=bev(0.005))
    box(body, 'wSteel', (0, -0.04, 0.06), (0.04, 0.05, 0.05), bevel=bev(0.005))  # pozo
    profile(body, 'wSteel', [(zr1 + 0.12, 0.055), (zr1, 0.07), (zr1, -0.025), (zr1 + 0.12, -0.012)], 0.046, bevel=bev(0.008))  # carenado del canon
    if detail():
        vents(body, 'wVoid', 0.0232, 0.03, zr1 + 0.01, zr1 + 0.11, 5, h=0.03, w=0.008)
        vents(body, 'wVoid', -0.0232, 0.03, zr1 + 0.01, zr1 + 0.11, 5, h=0.03, w=0.008, side=-1)
        side_screws(body, (0.0245, -0.0245), [(0.0, -0.09), (0.0, 0.15), (0.05, 0.05)])
        ammo_counter(body, -0.0245, 0.05, -0.04, key)
    box(body, 'tcPrev', (0.0245, 0.066, 0.06), (0.002, 0.008, 0.18))
    top_rail(body, zr0 + 0.01, zr1 + 0.1, top)
    rail(body, 'wAnod', 0.12, 0.3, -0.025 - 0.014, width=0.022, teeth=detail())
    trigger(body, -0.025, -0.04)
    pistol_grip(body, -0.08, -0.04, h=0.11)
    bar = b.g('barrel')
    mz_z = 0.47
    barrel(bar, zr1 + 0.1, mz_z, yb, r=0.0095, fluted=False)
    cyl(bar, 'wAnod', (0, yb, zr1 + 0.13), 0.016, 0.02, seg=seg(12))
    b.pivot['bolt'] = (-0.034, 0.06, 0.06)
    bolt = b.g('bolt', 'bolt')
    box(bolt, 'wLite', (-0.03, 0.055, 0.14), (0.014, 0.012, 0.02), bevel=bev(0.003))
    box(bolt, 'wSteel', (-0.0245, 0.055, 0.08), (0.003, 0.008, 0.12))  # ranura de la palanca
    # culata plegable (esqueletica) como "std"; light = muñon; heavy = culata solida
    st = b.g('stock')
    _smg_stock(st, zr0, 'std')
    b.pivot['mag'] = (0, -0.2, 0.06)
    straight_mag(b.g('mag', 'mag'), -0.04, 0.06, L=0.16, key=key, ang=0.08)
    yr = top
    op, eye = optic_holo(b, yr, -0.01)
    b.groups['optic'] = op
    b.bone['optic'] = None
    mz = (0, yb, mz_z)
    b.nodes.update(muzzle=mz, grip=(0, -0.12, -0.12), fore=(0, -0.06, 0.2), charge=(0, 0.1, -0.05), optic_eye=eye)
    for oid in ('iron', 'red', 'acog'):
        if oid == 'iron':
            p, e = optic_iron(b, yr, zr0 + 0.03, zr1 + 0.08)
        elif oid == 'red':
            p, e = optic_red(b, yr, -0.01)
        else:
            p, e = optic_acog(b, yr, 0.0)
        b.opt('optic', oid, p, hide=['optic'], d={'optic_eye': tuple(np.subtract(e, eye))})
    b.opt('optic', 'holo')
    for kind in ('supp', 'brake', 'comp'):
        p, L = muzzle_dev(b, kind, mz, 0.0095)
        b.opt('muzzle', kind, p, d={'muzzle': (0, 0, L)}, follow=True)
    b.opt('muzzle', 'none')
    for oid, dz in (('long', 0.1), ('short', -0.055)):
        p = Part()
        barrel(p, zr1 + 0.1, mz_z + dz, yb, r=0.0095, fluted=False)
        cyl(p, 'wAnod', (0, yb, zr1 + 0.13), 0.016, 0.02, seg=seg(12))
        b.opt('barrel', oid, p, hide=['barrel'], d={'muzzle': (0, 0, dz)})
    b.opt('barrel', 'std')
    p = Part()
    straight_mag(p, -0.04, 0.06, L=0.225, key=key, ang=0.08)
    b.opt('mag', 'ext', p, bone='mag', hide=['mag'], d={'mag': (0, -0.067, -0.003)})
    p = Part()
    straight_mag(p, -0.04, 0.06, L=0.16, key=key, ang=0.08, w=0.022)
    pp = Part()
    straight_mag(pp, -0.05, 0.06, L=0.16, key=key, ang=0.08, w=0.022, window=False)
    p.merge(pp.transformed(rot(t=(0.025, 0, 0))))
    b.opt('mag', 'fast', p, bone='mag', hide=['mag'])
    b.opt('mag', 'std')
    for oid, dfore in (('vert', (0, -0.06, -0.08)), ('angled', (0, -0.05, -0.035))):
        p = Part()
        vgrip(p, 0.2 + dfore[2] + 0.12, -0.039, oid)
        b.opt('grip', oid, p, d={'fore': dfore})
    b.opt('grip', 'none')
    for oid in ('light', 'heavy'):
        p = Part()
        _smg_stock(p, zr0, oid)
        b.opt('stock', oid, p, hide=['stock'])
    b.opt('stock', 'std')
    return b


def _smg_stock(p, zr0, kind):
    if kind == 'light':  # muñon corto con cantonera
        box(p, 'wAnod', (0, 0.03, zr0 - 0.03), (0.03, 0.03, 0.06), bevel=bev(0.004))
        profile(p, 'wPoly', [(zr0 - 0.055, 0.06), (zr0 - 0.07, 0.06), (zr0 - 0.075, -0.03), (zr0 - 0.06, -0.03)], 0.034, bevel=bev(0.003))
        return
    if kind == 'heavy':
        profile(p, 'wPoly', [(zr0, 0.07), (zr0 - 0.21, 0.07), (zr0 - 0.22, -0.07), (zr0 - 0.14, -0.07), (zr0 - 0.05, -0.02), (zr0, -0.02)], 0.038, bevel=bev(0.008))
        box(p, 'tcPrev', (0, 0.0, zr0 - 0.1), (0.039, 0.01, 0.06))
        return
    for sx in (-1, 1):  # dos varillas
        cyl(p, 'wAnod', (sx * 0.014, 0.045, zr0 - 0.09), 0.006, 0.18, seg=seg(8))
        cyl(p, 'wAnod', (sx * 0.014, -0.005, zr0 - 0.08), 0.006, 0.16, seg=seg(8))
    profile(p, 'wPoly', [(zr0 - 0.17, 0.065), (zr0 - 0.19, 0.065), (zr0 - 0.195, -0.04), (zr0 - 0.175, -0.04)], 0.044, bevel=bev(0.004))
    box(p, 'tcPrev', (0, 0.012, zr0 - 0.182), (0.045, 0.012, 0.015))


def weapon_pistol():
    """Pistola: armazon de polimero, corredera con cortes de agarre y rail superior corto para el reflex."""
    key = 'pistol'
    b = Build(key)
    body = b.g('body')
    # armazon
    profile(body, 'wPoly', [(0.22, 0.03), (-0.04, 0.03), (-0.045, 0.0), (0.22, 0.0)], 0.03, bevel=bev(0.005))
    rail(body, 'wPoly', 0.12, 0.21, -0.012, width=0.022, teeth=detail())
    trigger(body, 0.045, 0.0)
    pistol_grip(body, -0.0, 0.0, h=0.13, ang=0.22, w=0.032)
    box(body, 'tcPrev', (0, -0.04, -0.035), (0.0335, 0.03, 0.006))
    # corredera
    b.pivot['slide'] = (0, 0, 0)
    sl = b.g('slide', 'slide')
    profile(sl, 'wSteel', [(0.27, 0.08), (-0.05, 0.08), (-0.058, 0.064), (-0.058, 0.03), (0.27, 0.03)], 0.032, bevel=bev(0.006))
    box(sl, 'wVoid', (0.0165, 0.058, 0.07), (0.002, 0.016, 0.05), bevel=0.001)  # ventana de expulsion
    if detail():
        vents(sl, 'wAnod', 0.0162, 0.055, -0.05, 0.0, 6, h=0.032, w=0.004)
        vents(sl, 'wAnod', -0.0162, 0.055, -0.05, 0.0, 6, h=0.032, w=0.004, side=-1)
        vents(sl, 'wAnod', 0.0162, 0.055, 0.19, 0.24, 5, h=0.026, w=0.004)
        box(sl, 'gEm' + key, (0.0168, 0.046, 0.13), (0.0012, 0.006, 0.05))  # franja luminosa
    yr = 0.08
    b.pivot['mag'] = (0, -0.1, -0.06)
    m = b.g('mag', 'mag')
    straight_mag(m, -0.01, -0.03, w=0.026, L=0.13, depth=0.03, ang=0.22, key=key, mat='wSteel', window=False)
    bar = b.g('barrel')
    cyl(bar, 'wSteel', (0, 0.05, 0.276), 0.009, 0.012, seg=seg(12), inner=0.005)
    mz = (0, 0.05, 0.3)
    # miras de hierro de serie, sobre la corredera (grupo con hueso de corredera)
    op = Part()
    box(op, 'wAnod', (0, yr + 0.008, -0.04), (0.03, 0.016, 0.014), bevel=bev(0.002))
    box(op, 'wVoid', (0, yr + 0.012, -0.04), (0.007, 0.01, 0.016))
    box(op, 'wAnod', (0, yr + 0.008, 0.25), (0.006, 0.016, 0.012), bevel=bev(0.0015))
    if detail():
        box(op, 'gEm' + key, (0, yr + 0.014, 0.244), (0.003, 0.003, 0.002))
        for sx in (-1, 1):
            box(op, 'gEm' + key, (sx * 0.008, yr + 0.012, -0.048), (0.0025, 0.003, 0.002))
    b.groups['optic'] = op
    b.bone['optic'] = 'slide'
    eye = (0, yr + 0.012, -0.26 + 0.0)
    b.nodes.update(muzzle=mz, grip=(0, -0.1, -0.06), fore=(0, -0.13, -0.02), charge=(0, 0.08, 0), optic_eye=eye)
    p, e = optic_red(b, yr - RAIL_H + 0.003, 0.0, compact=True)
    b.opt('optic', 'red', p, bone='slide', hide=['optic'], d={'optic_eye': (0, e[1] - eye[1], 0.0)})
    b.opt('optic', 'iron')
    for kind in ('supp', 'comp'):
        p, L = muzzle_dev(b, kind, mz, 0.0085)
        b.opt('muzzle', kind, p, d={'muzzle': (0, 0, L)}, follow=True)
    b.opt('muzzle', 'none')
    p = Part()
    cyl(p, 'wSteel', (0, 0.05, 0.3), 0.009, 0.06, seg=seg(12), inner=0.005)
    profile(p, 'wAnod', [(0.33, 0.07), (0.27, 0.07), (0.27, 0.035), (0.33, 0.035)], 0.026, bevel=bev(0.004))
    b.opt('barrel', 'long', p, hide=['barrel'], d={'muzzle': (0, 0, 0.06)})
    b.opt('barrel', 'std')
    p = Part()
    straight_mag(p, -0.01, -0.03, w=0.026, L=0.175, depth=0.03, ang=0.22, key=key, mat='wSteel', window=False)
    box(p, 'wPoly', (0, -0.183, -0.07), (0.03, 0.02, 0.04), bevel=bev(0.004))
    b.opt('mag', 'ext', p, bone='mag', hide=['mag'], d={'mag': (0, -0.029, -0.004)})
    p = Part()
    straight_mag(p, -0.01, -0.03, w=0.026, L=0.13, depth=0.03, ang=0.22, key=key, mat='wSteel', window=False)
    box(p, 'wPoly', (0, -0.142, -0.06), (0.04, 0.018, 0.05), bevel=bev(0.005))  # brocal ancho de carga rapida
    b.opt('mag', 'fast', p, bone='mag', hide=['mag'])
    b.opt('mag', 'std')
    return b


def weapon_shotgun():
    """Escopeta de corredera: receptor robusto, canon con tubo cargador debajo y guardamanos de bombeo."""
    key = 'shotgun'
    b = Build(key)
    body = b.g('body')
    yb, top = 0.03, 0.085
    profile(body, 'wAnod', [(0.14, top), (-0.12, top), (-0.13, 0.06), (-0.13, -0.02), (0.14, -0.02)], 0.052, bevel=bev(0.008))
    box(body, 'wVoid', (0.0265, 0.035, 0.05), (0.002, 0.03, 0.08), bevel=0.001)  # ventana de carga
    if detail():
        side_screws(body, (0.0265, -0.0265), [(0.0, -0.1), (0.0, 0.11), (0.06, 0.11)])
        for i in range(6):  # cartuchos de reserva en el lateral (portacartuchos)
            cyl(body, 'gShell', (-0.031, 0.02, -0.06 + i * 0.022), 0.0085, 0.04, seg=8, axis='y')
        box(body, 'wPoly', (-0.028, 0.02, -0.005), (0.006, 0.03, 0.14), bevel=0.002)
    box(body, 'tcPrev', (0.0266, 0.07, 0.0), (0.002, 0.008, 0.2))
    top_rail(body, -0.12, 0.13, top)
    trigger(body, -0.035, -0.02)
    pistol_grip(body, -0.09, -0.02, h=0.12)
    cyl(body, 'wSteel', (0, -0.005, 0.38), 0.014, 0.5, seg=seg(12))  # tubo cargador
    cyl(body, 'wAnod', (0, -0.005, 0.635), 0.0155, 0.012, seg=seg(12))
    box(body, 'wAnod', (0, 0.012, 0.6), (0.022, 0.03, 0.02), bevel=bev(0.003))  # abrazadera
    bar = b.g('barrel')
    mz_z = 0.64
    barrel(bar, 0.13, mz_z, yb, r=0.0145, fluted=False)
    rail(bar, 'wAnod', 0.2, mz_z - 0.02, yb + 0.012, width=0.01, teeth=False)  # banda ventilada
    b.pivot['bolt'] = (0, -0.05, 0.3)
    pump = b.g('bolt', 'bolt')  # guardamanos de bombeo
    profile(pump, 'wPoly', [(0.42, 0.012), (0.2, 0.012), (0.2, -0.03), (0.42, -0.03)], 0.046, bevel=bev(0.01))
    if detail():
        for i in range(7):
            box(pump, 'wAnod', (0, -0.031, 0.22 + i * 0.028), (0.04, 0.003, 0.012))
    stock_adj(b.g('stock'), -0.12, 0.05)
    b.pivot['mag'] = (0, -0.105, 0.03)
    m = b.g('mag', 'mag')  # cartucho (se anima al meterlo por la ventana)
    cyl(m, 'gShell', (0, -0.006, 0.06), 0.0095, 0.05, seg=seg(10))
    cyl(m, 'wLite', (0, -0.006, 0.033), 0.0102, 0.008, seg=seg(10))
    yr = top
    op, eye = optic_iron(b, yr, -0.1, 0.1, front_h=0.028)
    b.groups['optic'] = op
    b.bone['optic'] = None
    mz = (0, yb, mz_z)
    b.nodes.update(muzzle=mz, grip=(0, -0.12, -0.12), fore=(0, -0.1, 0.3), charge=(0, -0.05, 0.3), optic_eye=eye)
    p, e = optic_red(b, yr, -0.02)
    b.opt('optic', 'red', p, hide=['optic'], d={'optic_eye': tuple(np.subtract(e, eye))})
    b.opt('optic', 'iron')
    for kind in ('supp', 'comp'):
        p, L = muzzle_dev(b, kind, mz, 0.0145)
        b.opt('muzzle', kind, p, d={'muzzle': (0, 0, L)}, follow=True)
    b.opt('muzzle', 'none')
    for oid, dz in (('long', 0.1), ('short', -0.055)):
        p = Part()
        barrel(p, 0.13, mz_z + dz, yb, r=0.0145, fluted=False)
        rail(p, 'wAnod', 0.2, mz_z + dz - 0.02, yb + 0.012, width=0.01, teeth=False)
        b.opt('barrel', oid, p, hide=['barrel'], d={'muzzle': (0, 0, dz)})
    b.opt('barrel', 'std')
    p = Part()
    vgrip(p, 0.3, -0.03, 'vert')
    b.opt('grip', 'vert', p, bone='bolt', d={'fore': (0, -0.055, 0)})
    b.opt('grip', 'none')
    for oid in ('light', 'heavy'):
        p = Part()
        stock_adj(p, -0.12, 0.05, oid)
        b.opt('stock', oid, p, hide=['stock'])
    b.opt('stock', 'std')
    return b


def weapon_rail():
    """Rifle de riel: chasis largo de francotirador con bobinas emisivas a lo largo del canon y celda de energia."""
    key = 'rail'
    b = Build(key)
    body = b.g('body')
    yb, top = 0.03, 0.09
    profile(body, 'wAnod', [(0.2, top), (-0.2, top), (-0.22, 0.06), (-0.22, -0.02), (0.2, -0.02)], 0.054, bevel=bev(0.008))
    profile(body, 'wSteel', [(0.62, 0.075), (0.2, 0.085), (0.2, -0.025), (0.62, -0.005)], 0.05, bevel=bev(0.01))  # carcasa del acelerador
    if detail():
        vents(body, 'wVoid', 0.0255, 0.03, 0.24, 0.58, 8, h=0.05, w=0.014)
        vents(body, 'wVoid', -0.0255, 0.03, 0.24, 0.58, 8, h=0.05, w=0.014, side=-1)
        side_screws(body, (0.0275, -0.0275), [(0.0, -0.18), (0.0, 0.15), (0.06, -0.05)])
        ammo_counter(body, -0.0275, 0.06, -0.08, key)
    for i in range(6):  # bobinas
        z = 0.27 + i * 0.06
        torus(body, 'gEm' + key, (0, 0.03, z), 0.032, 0.006, seg=seg(16), rseg=4 if LOD else 6)
    box(body, 'tcPrev', (0.0276, 0.075, 0.0), (0.002, 0.01, 0.3))
    top_rail(body, -0.2, 0.3, top)
    trigger(body, -0.065, -0.02)
    pistol_grip(body, -0.12, -0.02)
    profile(body, 'wPoly', [(-0.2, 0.08), (-0.42, 0.08), (-0.44, -0.11), (-0.35, -0.11), (-0.28, -0.02), (-0.2, -0.02)], 0.04, bevel=bev(0.008))  # culata fija
    profile(body, 'wVoid', [(-0.3, 0.05), (-0.37, 0.05), (-0.38, -0.04), (-0.33, -0.04)], 0.042)
    box(body, 'wAnod', (0, 0.095, -0.36), (0.028, 0.02, 0.1), bevel=bev(0.004))  # carrillera
    bar = b.g('barrel')
    mz_z = 0.72
    cyl(bar, 'wSteel', (0, yb, 0.67), 0.016, 0.1, seg=seg(14), caps=False)
    for sx in (-1, 1):  # railes del acelerador (dos guias)
        box(bar, 'wLite', (sx * 0.012, yb, 0.68), (0.006, 0.026, 0.08), bevel=bev(0.002))
    cyl(bar, 'wAnod', (0, yb, mz_z - 0.006), 0.02, 0.012, seg=seg(14), inner=0.009)
    b.pivot['bolt'] = (-0.038, 0.085, 0.1)
    bolt = b.g('bolt', 'bolt')
    cyl(bolt, 'wLite', (-0.04, 0.06, -0.1), 0.007, 0.03, seg=seg(10), axis='x')
    box(bolt, 'wLite', (-0.057, 0.06, -0.1), (0.012, 0.016, 0.016), bevel=bev(0.004))
    b.pivot['mag'] = (0, -0.07, 0.14)
    m = b.g('mag', 'mag')  # celda de energia
    box(m, 'wSteel', (0, -0.05, 0.1), (0.04, 0.07, 0.07), bevel=bev(0.008))
    box(m, 'gEm' + key, (0.0205, -0.05, 0.1), (0.002, 0.05, 0.012))
    box(m, 'gEm' + key, (-0.0205, -0.05, 0.1), (0.002, 0.05, 0.012))
    yr = top
    op, eye = optic_scope4(b, yr, -0.05, L=0.34)
    b.groups['optic'] = op
    b.bone['optic'] = None
    b.nodes.update(muzzle=(0, yb, mz_z), grip=(0, -0.12, -0.12), fore=(0, -0.08, 0.25), charge=(0, 0.1, -0.05), optic_eye=eye)
    b.opt('optic', 'scope4')
    return b


def weapon_launcher():
    """Lanzacohetes: tubo grueso al hombro con tambor de 3 cohetes visible y empunaduras."""
    key = 'launcher'
    b = Build(key)
    body = b.g('body')
    yb = 0.03
    cyl(body, 'wSteel', (0, yb, 0.31), 0.05, 0.62, seg=seg(18), caps=False)  # tubo delantero
    cyl(body, 'wAnod', (0, yb, 0.62), 0.058, 0.03, seg=seg(18), inner=0.044)
    cyl(body, 'wSteel', (0, yb, -0.3), 0.05, 0.2, seg=seg(18), caps=False)  # tubo trasero
    cyl(body, 'wAnod', (0, yb, -0.4), 0.058, 0.03, seg=seg(18), inner=0.042)
    for z in (0.12, 0.45):
        torus(body, 'wAnod', (0, yb, z), 0.051, 0.005, seg=seg(18), rseg=4)
    box(body, 'tcPrev', (0, yb + 0.05, 0.3), (0.02, 0.006, 0.3))
    box(body, 'wAnod', (0, yb, -0.1), (0.13, 0.12, 0.2), bevel=bev(0.02))  # jaula del tambor
    box(body, 'wVoid', (0.066, yb, -0.1), (0.002, 0.05, 0.11), bevel=0.001)
    top_rail(body, -0.2, 0.05, yb + 0.058)
    if detail():
        side_screws(body, (0.066, -0.066), [(yb + 0.045, -0.18), (yb + 0.045, -0.02), (yb - 0.045, -0.18), (yb - 0.045, -0.02)])
        ammo_counter(body, -0.066, yb + 0.03, -0.1, key)
    trigger(body, -0.045, -0.03)
    pistol_grip(body, -0.1, -0.03)
    box(body, 'wAnod', (0, -0.04, -0.07), (0.03, 0.04, 0.08), bevel=bev(0.005))
    vgrip(body, 0.22, -0.02, 'vert')
    for sx in (-1, 1):
        box(body, 'gEm' + key, (sx * 0.051, yb, 0.3), (0.002, 0.008, 0.2))
    b.pivot['mag'] = (0, 0.03, -0.1)  # eje del tambor (gira en la recarga)
    m = b.g('mag', 'mag')  # tambor con 3 cohetes (gira en la recarga)
    cyl(m, 'wSteel', (0, yb, -0.1), 0.054, 0.17, seg=seg(16), caps=True, smooth=False)
    for i in range(3):
        a = 2 * math.pi * i / 3 + math.pi / 2
        cx, cy = math.cos(a) * 0.026, yb + math.sin(a) * 0.026
        disc(m, 'wVoid', (cx, cy, -0.0148), 0.017, seg=seg(10), face=1)
        cyl(m, 'gEm' + key, (cx, cy, -0.012), 0.012, 0.006, seg=seg(10), r2=0.002)  # punta del cohete
    yr = yb + 0.058
    op, eye = optic_iron(b, yr, -0.18, 0.03, front_h=0.04)
    b.groups['optic'] = op
    b.bone['optic'] = None
    eye = (0, eye[1], -0.19)
    b.nodes.update(muzzle=(0, yb, 0.62), grip=(0, -0.12, -0.12), fore=(0, -0.12, 0.22), charge=(0, 0.03, 0.46), optic_eye=eye)
    p, e = optic_red(b, yr, -0.08)
    b.opt('optic', 'red', p, hide=['optic'], d={'optic_eye': (0, e[1] - eye[1], 0.0)})
    b.opt('optic', 'iron')
    p = Part()
    vgrip(p, 0.34, -0.02, 'vert')
    b.opt('grip', 'vert', p, d={'fore': (0, -0.075, 0)})
    b.opt('grip', 'none')
    return b


def weapon_arc():
    """Emisor de arco: cuerpo con disipador y dos aletas (se abren al ventilar) y depósito de calor encima."""
    key = 'arc'
    b = Build(key)
    body = b.g('body')
    yb, top = 0.02, 0.08
    profile(body, 'wSteel', [(0.4, 0.06), (0.15, top), (-0.13, top), (-0.15, 0.05), (-0.15, -0.02), (0.15, -0.03), (0.4, -0.01)], 0.056, bevel=bev(0.01))
    cyl(body, 'wAnod', (0, yb, 0.5), 0.026, 0.2, seg=seg(14), caps=False)
    for i in range(4):  # aros emisores
        torus(body, 'gEm' + key, (0, yb, 0.43 + i * 0.05), 0.028, 0.0045, seg=seg(14), rseg=seg(5))
    cyl(body, 'wLite', (0, yb, 0.62), 0.02, 0.04, seg=seg(14), r2=0.012, inner=0.007)
    if detail():
        for i in range(8):  # disipador
            box(body, 'wAnod', (0, top + 0.004, -0.08 + i * 0.03), (0.05, 0.008, 0.008))
        side_screws(body, (0.0285, -0.0285), [(0.0, -0.1), (0.0, 0.3), (0.05, 0.1)])
        ammo_counter(body, -0.0285, 0.05, -0.05, key)
    box(body, 'tcPrev', (0.0286, 0.05, 0.12), (0.002, 0.012, 0.2))
    top_rail(body, -0.12, 0.12, top + 0.008)
    trigger(body, -0.045, -0.025)
    pistol_grip(body, -0.1, -0.025)
    rail(body, 'wAnod', 0.12, 0.34, -0.03 - 0.014, width=0.022, teeth=detail())
    b.pivot['bolt'] = (0, 0.02, 0.25)
    fins = b.g('bolt', 'bolt')  # aletas: el motor las separa en x al ventilar
    for sx in (-1, 1):
        profile(fins, 'wLite', [(0.36, 0.06), (0.16, 0.07), (0.14, -0.02), (0.36, -0.01)], 0.008, x0=sx * 0.034, bevel=bev(0.002))
        if detail():
            box(fins, 'gEm' + key, (sx * 0.0385, 0.03, 0.25), (0.0012, 0.006, 0.16))
    b.pivot['mag'] = (0, 0.105, -0.03)
    m = b.g('mag', 'mag')  # deposito de calor
    cyl(m, 'wSteel', (0, 0.122, -0.03), 0.02, 0.1, seg=seg(14))
    cyl(m, 'gEm' + key, (0, 0.122, -0.03), 0.0205, 0.05, seg=seg(14), caps=False)
    st = b.g('stock')
    stock_adj(st, -0.14, 0.04)
    yr = top + 0.008
    op, eye = optic_iron(b, yr, -0.115, 0.11)
    b.groups['optic'] = op
    b.bone['optic'] = None
    b.nodes.update(muzzle=(0, yb, 0.64), grip=(0, -0.12, -0.12), fore=(0, -0.075, 0.2), charge=(0, 0.1, -0.05), optic_eye=eye)
    p = Part()
    vgrip(p, 0.2, -0.044, 'vert')
    b.opt('grip', 'vert', p, d={'fore': (0, -0.12, 0)})
    b.opt('grip', 'none')
    p = Part()
    stock_adj(p, -0.14, 0.04, 'light')
    b.opt('stock', 'light', p, hide=['stock'])
    b.opt('stock', 'std')
    return b


BUILDERS = {
    'rifle': lambda: weapon_rifle('rifle'),
    'pistol': weapon_pistol,
    'smg': weapon_smg,
    'carbine': lambda: weapon_rifle('carbine', carbine=True),
    'shotgun': weapon_shotgun,
    'rail': weapon_rail,
    'launcher': weapon_launcher,
    'arc': weapon_arc,
}
