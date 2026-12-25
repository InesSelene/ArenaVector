"""Capas nativas sobre los cuatro mapas exportados de la web: segundo nivel, coberturas, luces y 16 apariciones (6 vs 6).
Coordenadas de Babylon. Los materiales con nombre del .glb del mapa (mMetal, fMetal...) se reutilizan tal cual."""
import math
from kit import Map, SIDES

# ======================= ESTACIÓN KEPLER =======================
K = Map()
K.mat("kRail", base="#5d6672", spec=0.6, tex="metal", u=1, v=1)
for sz in SIDES:
    zc = sz * 29.5
    K.box(0, 3.6, zc, 52, 0.4, 4, "mMetal")                         # pasarela alta (y = 4), x -26..26
    K.box(0, 3.45, zc, 52, 0.15, 0.4, "mLight", col=False)
    for x in (-20, -10, 0, 10, 20): K.cyl(x, 0, sz * 27.9, 0.6, 3.6, "mMetal", seg=8)
    K.wall(-26, sz * 31.4, 26, sz * 31.4, 4.0, 1.0, 0.15, "kRail")    # barandilla exterior
    for (x0, x1) in [(-24, -14), (-6, 6), (14, 24)]:                  # interior con huecos para saltar
        K.wall(x0, sz * 27.6, x1, sz * 27.6, 4.0, 1.0, 0.15, "kRail")
    for s in SIDES:
        K.ramp(s * 35, zc, s * 26.1, zc, 0, 4.0, 3.0, "mMetal")
    K.box(-8, 4.0, sz * 30.4, 1.6, 1.2, 1.6, "mCrate"); K.box(8, 4.0, sz * 30.4, 1.6, 1.2, 1.6, "mCrate", ry=20)
    K.line_nav(-25, zc, 4.0, 25, zc, 4.0, 4.2)
    for x in (-15, 15): K.light(x, 5.7, zc, 9, "#ffd9a0", 0.9)
for s in SIDES:
    K.box(s * -34, 0, s * -8, 3.0, 1.2, 0.8, "mWall", ry=17 * s)
    K.box(s * -4, 0, s * -16, 1.6, 1.6, 1.6, "mCrate"); K.box(s * -4, 1.6, s * -16, 1.3, 1.3, 1.3, "mCrate", ry=25)
    K.box(s * -26, 0, s * 4, 1.6, 1.6, 1.6, "mCrate", ry=12)
    K.cyl(s * 16, 0, s * 22, 1.0, 1.0, "dDrum", seg=10); K.cyl(s * 17.1, 0, s * 22.4, 1.0, 1.0, "dDrum", seg=10)
    for z in (-5, 5): K.light(s * 41, 2.5, z, 9, "#ffc078", 1.0)         # bajo la base
    K.light(s * 14, 4.9, 0, 8, "#64e8ff", 0.8)                          # puente
    K.light(s * 22, 6.9, -s * 24, 7, "#64e8ff", 0.9)                    # torre del riel
    K.spawn(s * 20, 4.0, s * 29.5); K.spawn(s * -20, 4.0, s * 29.5)
K.light(0, 2.3, 0, 10, "#36d6ff", 1.3, lamp=False)
K.light(0, 5.2, 0, 8, "#ffe6c8", 0.7, lamp=False)  # sin lámpara: ahí posa el soldado del menú (ENV.showcase)
K.dump("data/native/maps/kepler.json")

# ======================= FUNDICIÓN ÍGNEA =======================
F = Map()
F.mat("fRail", base="#4e4642", spec=0.55, tex="metal", u=1, v=1)
for s in SIDES:
    for sz in SIDES:
        z = sz * 21
        F.box(s * 26.5, 3.0, z, 13, 0.4, 3.5, "fMetal")                  # pasarela de grúa (y = 3,4), x 20..33
        F.box(s * 26.5, 2.85, z, 13, 0.15, 0.4, "fGlow", col=False)
        for x in (21, 26.5, 32): F.cyl(s * x, 0, z - sz * 1.4, 0.6, 3.0, "fMetal", seg=8)
        F.wall(s * 20, z + sz * 1.7, s * 29.3, z + sz * 1.7, 3.4, 1.0, 0.12, "fRail")   # lado del muro (hueco de la escalera)
        F.wall(s * 31.7, z + sz * 1.7, s * 33, z + sz * 1.7, 3.4, 1.0, 0.12, "fRail")
        F.wall(s * 33, z - sz * 1.7, s * 33, z + sz * 1.7, 3.4, 1.0, 0.12, "fRail")
        F.wall(s * 23, z - sz * 1.7, s * 30, z - sz * 1.7, 3.4, 1.0, 0.12, "fRail")   # lado del crisol (con huecos)
        F.ramp(s * 20.05, z, s * 13, z, 3.4, 0, 3.2, "fMetal")
        F.stairs(s * 30.5, z + sz * 1.75, s * 30.5, z + sz * 8.0, 3.4, 0.15, 2.2, "fRail")  # baja hacia el muro norte/sur
        F.box(s * 32.2, 3.4, z + sz * 1.05, 1.0, 1.0, 0.9, "fCrate")
        F.line_nav(s * 20.5, z, 3.4, s * 32.5, z, 3.4, 3.0)
        F.light(s * 26.5, 2.4, z, 8, "#ff9a52", 1.0)                       # bajo la pasarela
        F.spawn(s * 29, 3.4, z)
    F.light(s * 12.5, 1.2, 0, 9, "#ff6a1a", 0.9, lamp=False)              # resplandor de la lava
    F.light(s * 4, 5.6, 0, 7, "#b4c2ff", 0.7)
for sz in SIDES: F.light(0, 5.0, sz * 27, 8, "#b4c2ff", 0.9)
F.light(0, 4.2, 0, 9, "#ffb052", 1.0, lamp=False)
F.dump("data/native/maps/foundry.json")

# ======================= DOMO GLACIAR =======================
G = Map()
G.mat("gRailK", base="#6f8796", spec=0.7, tex="metal", u=1, v=1)
R0, YT = 30.0, 3.55
def polar(r, deg): a = math.radians(deg); return r * math.cos(a), r * math.sin(a)
RAMPS = (15, 105, 195, 285)
for k in range(12):
    a = k * 30 + 15                                 # encima de cada tramo del anillo
    x, z = polar(R0, a); ry = math.degrees(-math.radians(a) + math.pi / 2)
    G.box(x, YT - 0.45, z, 9.6, 0.45, 3.0, "gMetal", ry=ry)
    g = k * 30                                       # puente sobre el hueco entre tramos
    gx, gz = polar(R0, g); gry = math.degrees(-math.radians(g) + math.pi / 2)
    G.box(gx, YT - 0.45, gz, 7.4, 0.45, 3.0, "gMetal", ry=gry)
    G.box(gx, YT - 0.6, gz, 7.4, 0.15, 0.4, "gGlow", col=False, ry=gry)
    for (aa, L, isGap) in ((a, 9.6, False), (g, 7.4, True)):
        ox, oz = polar(R0 + 1.45, aa); ix, iz = polar(R0 - 1.45, aa); rr = math.degrees(-math.radians(aa) + math.pi / 2)
        if not (aa in RAMPS):
            G.box(ox, YT, oz, L, 1.0, 0.14, "gRailK", ry=rr)
        if isGap and k % 2 == 0:
            G.box(ix, YT, iz, L, 1.0, 0.14, "gRailK", ry=rr)
    for aa in (a, g):
        nx, nz = polar(R0, aa); G.node(nx, YT, nz)
        n2x, n2z = polar(R0, aa + (4 if aa == a else 0)); G.node(n2x, YT, n2z)
for a in RAMPS:
    x0, z0 = polar(38.9, a); x1, z1 = polar(R0 + 1.5, a)
    G.ramp(x0, z0, x1, z1, 0, YT, 3.0, "gMetal")
for k in range(4):
    a = 60 + 90 * k
    x, z = polar(R0, a); G.light(x, YT + 2.2, z, 9, "#7ee8ff", 0.9)
    x, z = polar(15, 45 + 90 * k); G.light(x, 2.4, z, 8, "#ffe6c8", 0.8)     # bajo las plataformas de las esquinas
G.light(0, 2.5, 0, 12, "#7ee8ff", 0.9, lamp=False)
# coberturas en el anillo exterior (suelo, entre r 32 y 38)
for k in range(4):
    a = 60 + 90 * k
    x, z = polar(35, a); G.box(x, 0, z, 2.8, 1.2, 0.9, "gWall", ry=math.degrees(-math.radians(a)))
# apariciones: 16 (8 en el suelo exterior, 4 en el anillo alto, 4 dentro)
for k in range(12):
    a = k * 30 + 15
    if a in RAMPS: continue
    x, z = polar(39, a); G.spawn(x, 0, z)
for k in range(4):
    x, z = polar(R0, 60 + 90 * k + 15); G.spawn(x, YT, z)
    x, z = polar(22, 90 * k); G.spawn(x, 0, z)
G.dump("data/native/maps/glacier.json", {"spawnsReplace": True})

# ======================= JARDÍN ORBITAL =======================
J = Map()
J.mat("jRailK", base="#cfd9d1", spec=0.4, tex="metal", u=1, v=1)
GH = 4.4
for sz in SIDES:
    z = sz * 5
    J.box(0, GH - 0.45, z, 50.4, 0.45, 3.0, "jMetal")                   # puentes altos de galería a galería, x -25.2..25.2
    J.box(0, GH - 0.6, z, 50.4, 0.15, 0.4, "jGlow", col=False)
    J.wall(-25, z + sz * 1.45, 25, z + sz * 1.45, GH, 1.0, 0.12, "jRailK")       # lado exterior
    for (x0, x1) in [(-25, -10), (10, 25)]:
        J.wall(x0, z - sz * 1.45, x1, z - sz * 1.45, GH, 1.0, 0.12, "jRailK")
    for x in (-17, 17): J.cyl(x, 0, z, 0.7, GH - 0.45, "jMetal", seg=10)
    J.line_nav(-24, z, GH, 24, z, GH, 4.0)
    for x in (-17, 17): J.light(x, GH + 1.8, z, 8, "#fff2d0", 0.8)
J.box(0, GH - 0.45, 0, 6, 0.45, 7, "jMetal")                            # cruce central sobre el estanque (el árbol lo atraviesa)
for sx in SIDES: J.node(sx * 2.2, GH, 0)
J.light(0, 2.2, 0, 10, "#9dffb0", 0.9, lamp=False)
for (x, z) in [(-14, -14), (14, 14), (-14, 14), (14, -14)]:
    J.light(x, 8.6, z, 10, "#fff6e0", 0.6, lamp=False)                    # bajo las lámparas colgantes
J.spawn(12, GH, 5); J.spawn(-12, GH, -5)
J.dump("data/native/maps/garden.json")
