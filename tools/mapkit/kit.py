"""Ayudas para escribir mapas del kit nativo (data/native/maps/<id>.json). Coordenadas de Babylon (como los .json de mapas).

Cada función añade piezas a una lista. `sym(fn)` llama a fn(s) con s = +1 y -1 para mapas simétricos en x.
"""
import json, os

class Map:
    def __init__(self):
        self.props, self.nav, self.spawns, self.picks = [], [], [], []
        self.mats = {}

    # ---- piezas ----
    def box(self, x, y, z, w, h, d, m, ry=0, col=True):
        p = {"box": [r(x), r(y), r(z), r(w), r(h), r(d)], "m": m}
        if ry: p["ry"] = r(ry)
        if not col: p["col"] = False
        self.props.append(p)

    def cyl(self, x, y, z, dia, h, m, top=None, seg=12, col=True):
        p = {"cyl": [r(x), r(y), r(z), r(dia), r(h)], "m": m, "seg": seg}
        if top is not None: p["top"] = r(top)
        if not col: p["col"] = False
        self.props.append(p)

    def wall(self, x0, z0, x1, z1, y, h, t, m, col=True):
        p = {"wall": [r(x0), r(z0), r(x1), r(z1), r(y), r(h), r(t)], "m": m}
        if not col: p["col"] = False
        self.props.append(p)

    def ramp(self, x0, z0, x1, z1, y0, y1, wd, m, nav=True):
        assert abs(y1 - y0) / max(1e-3, ((x1 - x0) ** 2 + (z1 - z0) ** 2) ** 0.5) <= 0.5, "rampa demasiado empinada"
        self.props.append({"ramp": [r(x0), r(z0), r(x1), r(z1), r(y0), r(y1), r(wd)], "m": m})
        if nav: self.line_nav(x0, z0, y0, x1, z1, y1, 3.0)

    def stairs(self, x0, z0, x1, z1, y0, y1, wd, m, nav=True):
        assert abs(y1 - y0) / max(1e-3, ((x1 - x0) ** 2 + (z1 - z0) ** 2) ** 0.5) <= 0.52, "escalera demasiado empinada"
        self.props.append({"stairs": [r(x0), r(z0), r(x1), r(z1), r(y0), r(y1), r(wd)], "m": m})
        if nav: self.line_nav(x0, z0, y0, x1, z1, y1, 2.5)

    def light(self, x, y, z, rad, c, i=1.0, lamp=True):
        self.props.append({"light": [r(x), r(y), r(z), r(rad)], "c": c, "i": r(i), "lamp": lamp})

    def mat(self, name, **kw):
        self.mats[name] = kw

    # ---- navegación y juego ----
    def node(self, x, y, z): self.nav.append([r(x), r(y), r(z)])

    def line_nav(self, x0, z0, y0, x1, z1, y1, step):
        L = ((x1 - x0) ** 2 + (z1 - z0) ** 2) ** 0.5
        n = max(1, int(round(L / step)))
        for k in range(n + 1):
            t = k / n
            self.node(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, z0 + (z1 - z0) * t)

    def grid_nav(self, x0, x1, z0, z1, y, step):
        nx = max(1, int(round((x1 - x0) / step))); nz = max(1, int(round((z1 - z0) / step)))
        for i in range(nx + 1):
            for k in range(nz + 1):
                self.node(x0 + (x1 - x0) * i / nx, y, z0 + (z1 - z0) * k / nz)

    def spawn(self, x, y, z): self.spawns.append([r(x), r(y), r(z)])
    def pick(self, w, x, y, z): self.picks.append({"w": w, "p": [r(x), r(y), r(z)]})

    def dump(self, path, extra=None):
        out = dict(extra or {})
        if self.mats: out["mats"] = self.mats
        out["props"] = self.props
        if self.nav: out["nav"] = dedup(self.nav)
        if self.spawns: out["spawns"] = self.spawns
        if self.picks and "PICKS" not in out: out["picks"] = self.picks
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            json.dump(out, f, ensure_ascii=False, separators=(",", ":"))
        print(path, len(self.props), "piezas,", len(out.get("nav", [])), "nodos,", len(self.spawns), "apariciones")

def r(v): return round(float(v), 3)

def dedup(nodes):
    seen, out = set(), []
    for n in nodes:
        k = tuple(round(c, 1) for c in n)
        if k not in seen: seen.add(k); out.append(n)
    return out

SIDES = (1, -1)
