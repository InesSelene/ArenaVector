"""Ciudadela Cénit: mapa 100 % nativo para 6 vs 6. Dos bases simétricas de tres niveles (suelo, cubierta a 4,5 m y torre a 8 m),
plataforma central elevada con el arma de riel, dos puentes altos que cruzan el campo y pasarelas laterales a 2,5 m."""
from kit import Map, SIDES

M = Map()
# materiales (texturas compartidas de data/textures; u/v = 1 porque el kit ya pone la UV en metros/4)
M.mat("zFloor", base="#b9c3cc", spec=0.15, tex="floor", u=1, v=1)
M.mat("zWall", base="#8d98a6", spec=0.25, tex="wall", u=1, v=1)
M.mat("zMetal", base="#a7b0ba", spec=0.55, tex="metal", u=1, v=1)
M.mat("zTrim", base="#ffffff", spec=0.2, tex="trim", u=1, v=1)
M.mat("zRail", base="#5d6672", spec=0.6, tex="metal", u=1, v=1)
M.mat("zCrate", base="#b48c62", spec=0.12, tex="crate", u=1, v=1)
M.mat("zDark", base="#23282f", spec=0.35)
M.mat("zCore", base="#0a3340", emit="#36d6ff", spec=0.3)
M.mat("zGlow", base="#000000", emit="#47e6ff", unlit=True)
M.mat("zWarm", base="#000000", emit="#ffb052", unlit=True)
M.mat("zRed", base="#000000", emit="#ff5a4a", unlit=True)

HX, HZ = 48, 32
# ---- suelo, muros exteriores y contrafuertes ----
M.box(0, -1, 0, HX * 2 + 2, 1, HZ * 2 + 2, "zFloor")
for (x, z, w, d) in [(0, -HZ - 0.5, HX * 2 + 2, 1), (0, HZ + 0.5, HX * 2 + 2, 1), (-HX - 0.5, 0, 1, HZ * 2), (HX + 0.5, 0, 1, HZ * 2)]:
    M.box(x, 0, z, w, 14, d, "zWall")
for x in range(-42, 43, 12):
    for s in SIDES:
        M.box(x, 0, s * (HZ - 0.6), 1.6, 12, 1.2, "zMetal")
        M.box(x, 0.5, s * (HZ - 1.25), 0.25, 7, 0.1, "zGlow", col=False)
for z in (-20, -8, 8, 20):
    for s in SIDES:
        M.box(s * (HX - 0.6), 0, z, 1.2, 12, 1.6, "zMetal")
        M.box(s * (HX - 1.25), 0.5, z, 0.1, 7, 0.25, "zGlow", col=False)
M.box(0, 12, -HZ + 0.2, HX * 2, 0.6, 1.4, "zRail"); M.box(0, 12, HZ - 0.2, HX * 2, 0.6, 1.4, "zRail")
# juntas del suelo (decorativas) y franjas de luz en el suelo del centro
for x in range(-44, 45, 8): M.box(x, 0.004, 0, 0.06, 0.004, HZ * 2 - 2, "zDark", col=False)
for z in range(-28, 29, 8): M.box(0, 0.004, z, HX * 2 - 2, 0.004, 0.06, "zDark", col=False)

for s in SIDES:
    bx = s * 39
    # ---- base: cubierta (nivel 1, y = 4,5) ----
    M.box(bx, 4.0, 0, 10, 0.5, 22, "zMetal")                    # x 34..44, z -11..11
    M.box(bx, 3.75, 0, 10.2, 0.25, 22.2, "zDark", col=False)   # canto inferior
    for (px, pz) in [(35, -10), (35, 10), (43, -10), (43, 10), (35, 0)]:
        M.cyl(s * px, 0, pz, 0.9, 4.0, "zMetal", seg=10)
    for (z0, z1) in [(-11, -3), (3, 11)]:                       # barandilla delantera con hueco central para saltar
        M.wall(s * 34.1, z0, s * 34.1, z1, 4.5, 1.0, 0.15, "zRail")
    # paredes bajo la cubierta (sala de la base) con puerta a cada lado
    M.wall(s * 44, -11, s * 41.5, -11, 0, 4.0, 0.5, "zWall"); M.wall(s * 36.6, -11, s * 34.2, -11, 0, 4.0, 0.5, "zWall")
    M.wall(s * 44, 11, s * 41.5, 11, 0, 4.0, 0.5, "zWall"); M.wall(s * 36.6, 11, s * 34.2, 11, 0, 4.0, 0.5, "zWall")
    # rampas suelo -> cubierta por los dos lados (a lo largo de z)
    for sz in SIDES:
        M.ramp(s * 39, sz * 21, s * 39, sz * 11.2, 0, 4.5, 3.4, "zMetal")
    # ---- torre (nivel 2, y = 8) con escaleras desde la cubierta ----
    M.box(s * 41.75, 7.5, 0, 4.5, 0.5, 7, "zMetal")             # x 39.5..44, z -3.5..3.5
    for sz in SIDES:
        M.stairs(s * 42.5, sz * 10.5, s * 42.5, sz * 3.6, 4.5, 8, 2.2, "zRail")
    M.wall(s * 39.6, -3.5, s * 39.6, 3.5, 8, 1.0, 0.15, "zRail")
    M.box(s * 43.7, 8, 0, 0.6, 2.4, 6, "zWall")                  # parapeto trasero de la torre
    M.cyl(s * 39.9, 4.5, 3.1, 0.6, 3.0, "zMetal", seg=8); M.cyl(s * 39.9, 4.5, -3.1, 0.6, 3.0, "zMetal", seg=8)
    # coberturas en la cubierta
    M.box(s * 36.5, 4.5, -6.5, 1.4, 1.2, 1.4, "zCrate"); M.box(s * 36.5, 4.5, 6.5, 1.4, 1.2, 1.4, "zCrate", ry=20)
    # cajas y bidones en la sala de la base
    M.box(s * 42.5, 0, -7, 1.6, 1.6, 1.6, "zCrate"); M.box(s * 42.5, 1.6, -7, 1.2, 1.2, 1.2, "zCrate", ry=25)
    M.box(s * 42.5, 0, 7.5, 1.6, 1.6, 1.6, "zCrate", ry=-15)
    M.cyl(s * 36.5, 0, -4, 0.7, 1.0, "zDark", seg=10); M.cyl(s * 36.5, 0, 4, 0.7, 1.0, "zDark", seg=10)
    # señal luminosa de la base
    M.box(s * 43.9, 5.5, -7, 0.1, 1.2, 3.0, "zRed" if s > 0 else "zGlow", col=False)
    M.box(s * 43.9, 5.5, 7, 0.1, 1.2, 3.0, "zRed" if s > 0 else "zGlow", col=False)

    # ---- puentes altos (y = 4,5) desde la base a la plataforma central, a z = ±7 ----
    for sz in SIDES:
        cx = s * 19.5
        M.box(cx, 4.0, sz * 7, 29, 0.5, 3.0, "zMetal")
        M.box(cx, 3.82, sz * 7, 29, 0.18, 0.5, "zGlow", col=False)
        for e in (-1, 1):
            M.wall(s * 5, sz * 7 + e * 1.45, s * 34, sz * 7 + e * 1.45, 4.5, 0.9, 0.1, "zRail")
        M.cyl(cx, 0, sz * 7, 1.4, 4.0, "zMetal", seg=12)       # pilar de apoyo (cobertura abajo)
        M.box(cx, 0, sz * 7, 2.6, 0.5, 2.6, "zDark")
        M.line_nav(s * 6.5, sz * 7, 4.5, s * 33, sz * 7, 4.5, 4.5)

    # ---- pasarelas laterales (y = 2,5) a z = ±26,5 con rampas en los extremos ----
for sz in SIDES:
    M.box(0, 2.1, sz * 26.5, 44, 0.4, 5, "zMetal")              # x -22..22, z 24..29
    for x in range(-20, 21, 8): M.cyl(x, 0, sz * 24.4, 0.6, 2.1, "zMetal", seg=8)
    for s in SIDES:
        M.ramp(s * 28, sz * 26.5, s * 22.1, sz * 26.5, 0, 2.5, 3.0, "zMetal")
    for (x0, x1) in [(-21, -13), (-7, 7), (13, 21)]:            # parapetos con huecos
        M.wall(x0, sz * 24.15, x1, sz * 24.15, 2.5, 1.0, 0.25, "zWall")
    M.line_nav(-21, sz * 26.8, 2.5, 21, sz * 26.8, 2.5, 4.2)
    M.box(0, 2.5, sz * 28.2, 2.4, 1.3, 1.2, "zCrate")

# ---- plataforma central (y = 4,5) con núcleo luminoso y rampas por x ----
M.box(0, 4.0, 0, 10, 0.5, 18, "zMetal")                          # x -5..5, z -9..9
M.cyl(0, 0, 0, 4.0, 4.0, "zCore", seg=20)
M.cyl(0, 0, 0, 5.0, 0.4, "zDark", seg=20)
for s in SIDES:
    M.ramp(s * 15, 0, s * 5.1, 0, 0, 4.5, 3.0, "zMetal")
    M.wall(s * 4.9, -9, s * 4.9, -1.6, 4.5, 1.0, 0.15, "zRail"); M.wall(s * 4.9, 1.6, s * 4.9, 9, 4.5, 1.0, 0.15, "zRail")
for sz in SIDES:
    M.wall(-5, sz * 8.9, -1.5, sz * 8.9, 4.5, 1.0, 0.15, "zRail"); M.wall(1.5, sz * 8.9, 5, sz * 8.9, 4.5, 1.0, 0.15, "zRail")
    M.box(0, 4.5, sz * 5.5, 2.6, 1.1, 0.8, "zWall")               # cobertura arriba
    for s in SIDES: M.cyl(s * 4.2, 0, sz * 8.2, 0.8, 4.0, "zMetal", seg=10)
M.grid_nav(-3.5, 3.5, -7.5, 7.5, 4.5, 3.5)

# ---- coberturas del campo (suelo) ----
for s in SIDES:
    for sz in SIDES:
        M.box(s * 11, 0, sz * 17, 1.6, 1.6, 1.6, "zCrate", ry=10 * s * sz); M.box(s * 12.6, 0, sz * 17.4, 1.6, 1.6, 1.6, "zCrate")
        M.box(s * 11.8, 1.6, sz * 17.2, 1.3, 1.3, 1.3, "zCrate", ry=30)
        M.wall(s * 26, sz * 13, s * 26, sz * 18, 0, 1.25, 0.6, "zWall")      # muro bajo
        M.box(s * 27.5, 0, sz * 3, 3.2, 1.2, 0.9, "zWall", ry=15 * s * sz)
        M.cyl(s * 29, 0, sz * 18, 2.2, 9, "zMetal", top=1.6, seg=14)          # torre decorativa (cobertura alta)
        M.box(s * 29, 9, sz * 18, 2.6, 0.3, 2.6, "zTrim", col=False)
        M.box(s * 9, 0, sz * 10.5, 3.0, 1.1, 0.8, "zWall", ry=-20 * s * sz)
        M.box(s * 17, 0, sz * 22, 1.4, 1.4, 1.4, "zCrate")
        M.cyl(s * 17, 0, sz * 1.5, 1.0, 1.0, "zDark", seg=10)

# ---- luces de punto ----
for s in SIDES:
    for sz in SIDES:
        M.light(s * 39, 3.7, sz * 6, 9, "#ffc078", 1.1)              # bajo la cubierta
        M.light(s * 19.5, 5.9, sz * 7, 8, "#64e8ff", 0.9)            # puentes
        M.light(s * 14, 4.4, sz * 26.5, 9, "#ffd9a0", 0.8)           # pasarelas
        M.light(s * 39, 1.0, sz * 16, 7, "#64e8ff", 0.7, lamp=False)  # pie de las rampas
    M.light(s * 41.75, 10.2, 0, 8, "#ff8a6a" if s > 0 else "#6ab8ff", 1.0)
M.light(0, 3.4, 0, 12, "#36d6ff", 1.4, lamp=False)                   # núcleo
M.light(0, 6.6, 0, 9, "#ffe6c8", 0.8, lamp=False)  # sobre el soldado del menú (showcase)

# ---- navegación del suelo ----
M.grid_nav(-44, 44, -29, 29, 0, 5.5)
for s in SIDES:
    M.grid_nav(s * 35, s * 43, -10, 10, 4.5, 2.6)                   # cubierta
    M.grid_nav(s * 40.5, s * 43.5, -3, 3, 8, 2.5)                   # torre

# ---- apariciones: 8 por base (16) ----
for s in SIDES:
    for sz in SIDES:
        M.spawn(s * 41, 0, sz * 5)
        M.spawn(s * 35, 0, sz * 17)
        M.spawn(s * 37.5, 4.5, sz * 4)
        M.spawn(s * 30, 0, sz * 23)

# ---- armas ----
PICKS = [
    {"w": "rail", "p": [0, 4.5, 0]},
    {"w": "launcher", "p": [0, 0, 6.5]}, {"w": "launcher", "p": [0, 0, -6.5]},
]
for s in SIDES:
    PICKS += [{"w": "shotgun", "p": [s * 40, 0, 0]}, {"w": "pistol", "p": [s * 42, 8, 0]},
              {"w": "smg", "p": [s * 24, 0, s * 9]}, {"w": "carbine", "p": [s * 9, 2.5, s * 26.5]},
              {"w": "arc", "p": [s * 19.5, 4.5, -s * 7]}, {"w": "rifle", "p": [s * 30, 0, -s * 9]}]

ENV = {"fog": [0.46, 0.5, 0.62], "density": 0.0052, "clear": [0.06, 0.07, 0.12],
       "hemi": {"i": 0.66, "d": "#d8e2ff", "g": [0.25, 0.24, 0.3]},
       "sun": {"dir": [-0.45, -1, 0.35], "i": 1.15, "d": "#ffe2c0"},
       "showcase": [0, 4.5, 0], "shot": [-30, 0, -12, 1.1, 0.08]}
AMB = {"daySeconds": 300, "weatherSeconds": 70, "weights": {"clear": 0.5, "fog": 0.2, "rain": 0.18, "ash": 0.12},
       "weathers": {"clear": {"label": "Despejado"}, "fog": {"label": "Niebla", "fog": 3, "gray": 0.5, "k": 0.9},
                    "rain": {"label": "Lluvia", "fog": 1.8, "gray": 0.6, "k": 0.75, "fx": "rain"},
                    "ash": {"label": "Ceniza", "fog": 2, "gray": 0.2, "k": 0.8, "fx": "ash", "tint": [1, 0.7, 0.55]}}}

M.dump("data/native/maps/zenith.json", {
    "id": "zenith", "name": "Ciudadela Cénit", "size": [96, 64],
    "desc": "Dos bases de tres niveles frente a frente, puentes altos sobre el campo y el arma de riel en la plataforma central. Pensado para 6 contra 6.",
    "ENV": ENV, "SPAWNS": [], "PICKS": PICKS, "PADS": [], "navNodes": [], "WAYPOINTS": [],
    "sky": {"file": "native/maps/zenith_sky.png", "rotY": 0.6}, "AMB": AMB, "spawnsReplace": True,
})
