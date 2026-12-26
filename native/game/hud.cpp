#include "hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "assets.h"
#include "rules.h"
#include "touch_layout.h"
#include "ui.h"

namespace av {

bool hudLoadIcons(Renderer& r) { return ui::init(r); }

bool hudIcon(Renderer& r, const char* name, float cx, float cy, float size, float cr, float cg, float cb, float ca) {
  ui::begin(r);
  return ui::iconCentered(name, cx, cy, size, {cr, cg, cb, ca});
}

// Compatibilidad con el texto de mapa de bits anterior: `scale` * 10 = tamaño de fuente en píxeles; `y` = borde superior de las mayúsculas.
float hudTextWidth(const char* s, float scale) { return ui::textWidth(ui::Semi, scale * 10.0f, s, scale * 0.6f); }

float hudText(Renderer& r, float x, float y, float scale, const char* s, float cr, float cg, float cb, float ca, bool shadow) {
  ui::begin(r);
  const float px = scale * 10.0f;
  return ui::text(ui::Semi, px, x, y + ui::capHeight(ui::Semi, px), s, {cr, cg, cb, ca}, scale * 0.6f, shadow ? 1.0f : 0.0f);
}

void hudTextCentered(Renderer& r, float cx, float y, float scale, const char* s, float cr, float cg, float cb, float ca) {
  hudText(r, cx - hudTextWidth(s, scale) * 0.5f, y, scale, s, cr, cg, cb, ca);
}

namespace {

// Un trazo de la mira con contorno oscuro.
void tickLine(Renderer& r, float k, float cx, float cy, float x0, float y0, float x1, float y1, float cr, float cg, float cb, float a) {
  r.hudLine(cx + x0, cy + y0, cx + x1, cy + y1, 5.4f * k, 0, 0, 0, 0.7f * a);
  r.hudLine(cx + x0, cy + y0, cx + x1, cy + y1, 2.6f * k, cr, cg, cb, a);
}

void reticle(Renderer& r, const std::string& style, float gap, float k, float cx, float cy, float cr, float cg, float cb, float a) {
  const float gp = clampf(gap, 7 * k, 62 * k), T = 13 * k;
  auto dot = [&](float rad) { r.hudRing(cx, cy, 0, (rad + 1.4f) * k, 10, 0, 6.2832f, 0, 0, 0, 0.7f * a); r.hudRing(cx, cy, 0, rad * k, 10, 0, 6.2832f, cr, cg, cb, a); };
  auto ring = [&](float rad, float a0, float a1) {
    r.hudRing(cx, cy, rad - 2.7f * k, rad + 2.7f * k, 28, a0, a1, 0, 0, 0, 0.7f * a);
    r.hudRing(cx, cy, rad - 1.3f * k, rad + 1.3f * k, 28, a0, a1, cr, cg, cb, a);
  };
  if (style == "circle") {
    ring(gp + 4 * k, 0, 6.2832f); dot(2.2f);
    for (int i = 0; i < 4; ++i) { const float x = std::cos(i * 1.5708f), y = std::sin(i * 1.5708f); tickLine(r, k, cx, cy, x * (gp + 4 * k), y * (gp + 4 * k), x * (gp + 12 * k), y * (gp + 12 * k), cr, cg, cb, a); }
  } else if (style == "cross") {
    tickLine(r, k, cx, cy, -gp - T, 0, -gp, 0, cr, cg, cb, a); tickLine(r, k, cx, cy, gp, 0, gp + T, 0, cr, cg, cb, a);
    tickLine(r, k, cx, cy, 0, -gp - T, 0, -gp, cr, cg, cb, a); tickLine(r, k, cx, cy, 0, gp, 0, gp + T, cr, cg, cb, a);
  } else if (style == "fork") {
    ring(gp + 6 * k, -0.8f, 0.8f); ring(gp + 6 * k, 3.1416f - 0.8f, 3.1416f + 0.8f); dot(2);
  } else if (style == "ring") {
    ring(19 * k, 0, 6.2832f);
    tickLine(r, k, cx, cy, -33 * k, 0, -23 * k, 0, cr, cg, cb, a); tickLine(r, k, cx, cy, 23 * k, 0, 33 * k, 0, cr, cg, cb, a);
    tickLine(r, k, cx, cy, 0, 23 * k, 0, 33 * k, cr, cg, cb, a); tickLine(r, k, cx, cy, 0, -33 * k, 0, -23 * k, cr, cg, cb, a);
    dot(2);
  } else {  // dot
    dot(2.6f);
    const float q = std::min(54 * k, gp + 6 * k);
    tickLine(r, k, cx, cy, -q - T, 0, -q, 0, cr, cg, cb, a); tickLine(r, k, cx, cy, q, 0, q + T, 0, cr, cg, cb, a); tickLine(r, k, cx, cy, 0, q, 0, q + T, cr, cg, cb, a);
  }
}

using namespace ui;

constexpr float kTan20 = 0.36397f;

struct Metrics { float W, H, s, em, sl, sr, st, sb; };

Metrics metricsOf(Renderer& r, const Insets& ins) {
  Metrics m;
  m.W = (float)r.width(); m.H = (float)r.height();
  m.s = uiDesignH(m.W, m.H) / 400.0f;                    // 1 px CSS de un móvil apaisado (la web tiene ~400 px de alto)
  m.em = 12.5f * m.s;
  m.sl = std::max(12.0f * m.s, ins.l); m.sr = std::max(12.0f * m.s, ins.r);
  m.st = std::max(8.0f * m.s, ins.t); m.sb = std::max(8.0f * m.s, ins.b);
  return m;
}

/// Barra de carga/recarga bajo la mira (#rbar): fondo negro, borde blanco tenue, relleno cian (calor: degradado azul-naranja).
void rbar(const Metrics& m, float f, bool hot) {
  const float w = 8 * m.em, h = 0.45f * m.em, x = m.W * 0.5f - w * 0.5f, y = m.H * 0.5f + 30 * m.s;
  const Shape sh = box(x, y, w, h, h * 0.55f);
  fill(sh, hex(0x000000, 0.5f));
  const float iw = (w - 2 * m.s) * clampf(f, 0, 1);
  if (iw > 0.5f) {
    if (hot) { fillH(box(x + m.s, y + m.s, iw, h - 2 * m.s, 0), hex(0x7aa8ff), mix(hex(0x7aa8ff), hex(0xff7a4a), clampf(f, 0, 1))); }
    else fill(box(x + m.s, y + m.s, iw, h - 2 * m.s, 0), col::acc);
  }
  stroke(sh, std::max(1.0f, m.s * 0.8f), hex(0xffffff, 0.35f));
}

void centerText(const Metrics& m, Font f, float cssPx, float cy, const char* s, Color c, float spacingEm = 0) {
  const float px = cssPx * m.s;
  textIn(f, px, m.W * 0.5f - 400 * m.s, 800 * m.s, cy, s, c, Center, spacingEm * px, true, 1.0f);
}

// ---------- panel de arma (#wpn) ----------
void weaponPanel(const Metrics& m, const HudState& h, const WeaponState& w) {
  const float s = m.s;
  const WeaponSlot& sl = w.cur();
  const WeaponDef& d = *sl.def;
  const float x = m.sl, y = m.st, pw = 156.25f * s, ph = 109.1f * s;
  Shape sh = box(x, y, pw, ph, 4.4f * s);
  sh.cut[1] = 0.08f * pw; sh.cutV[1] = 0.18f * ph;
  glassPanel(sh, s, 3 * s, 0);
  const float ix = x + 7.9f * s, iw = 140.5f * s;
  // fila superior: icono del arma + nombre
  char key[32];
  std::snprintf(key, sizeof key, "w_%s", d.key.c_str());
  icon(key, ix, y + 6 * s, 40 * s, 20 * s, col::white);
  const char* name = upper(d.name.c_str());
  text(RegI, 9 * s, x + 55.4f * s, baseline(RegI, 9 * s, y + 9.5f * s, 13 * s), name, hex(0x8fe9ff), 0.9f * s);
  // munición
  const float aTop = y + 29.5f * s, amPx = 28.75f * s;
  const float bl = baseline(BoldI, amPx, aTop, amPx);
  char b[40];
  if (d.hasHeat) {
    const float hp = clampf(sl.heat, 0, 1);
    text(BoldI, amPx * 0.62f, ix, baseline(BoldI, amPx * 0.62f, aTop, amPx), "CALOR", col::white, 0, 1.0f);
    std::snprintf(b, sizeof b, "%d%%", (int)std::lround(hp * 100));
    const float cw = textWidth(BoldI, amPx * 0.62f, "CALOR");
    text(RegI, 13.75f * s, ix + cw + 5 * s, baseline(RegI, 13.75f * s, aTop + 11 * s, 19.9f * s), b, hex(0xcfdbe3), 0, 1.0f);
    const float by = y + 62.7f * s + 8.75f * s;
    fill(box(ix, by, iw, 6.25f * s), hex(0xffffff, 0.18f));
    fill(box(ix, by, iw * hp, 6.25f * s), hp > 0.7f ? col::bad : col::white);
  } else {
    std::snprintf(b, sizeof b, "%d", w.reloading() ? 0 : sl.ammo);
    const Color ac = (sl.ammo <= 0 && !w.reloading()) ? col::bad : col::white;
    if (w.reloading()) text(BoldI, amPx, ix, bl, "···", ac, 0, 1.0f);
    else text(BoldI, amPx, ix, bl, b, ac, 0, 1.0f);
    const float aw = textWidth(BoldI, amPx, w.reloading() ? "···" : b);
    std::snprintf(b, sizeof b, "/ %d", sl.reserve);
    text(RegI, 13.75f * s, ix + aw + 5 * s, bl, b, hex(0xcfdbe3), 0, 1.0f);
    // marcas de bala (canvas de 180x28 estirado al ancho del panel)
    const int mag = std::max(1, d.mag), grp = std::max(1, (mag + 59) / 60), n = (mag + grp - 1) / grp, on = (sl.ammo + grp - 1) / grp;
    const int rows = (n + 29) / 30, per = std::min(n, 30);
    const float cw = 180.0f / (float)per, rh = 28.0f / (float)std::max(2, rows);
    const float tx = iw / 180.0f, ty = 21.3f * s / 28.0f, y0 = y + 62.7f * s;
    const Color lit = (float)sl.ammo / (float)mag < 0.25f ? hex(0xff6a5a) : hex(0xf2fbff), off = hex(0xffffff, 0.16f);
    for (int i = 0; i < n; ++i) {
      const int r_ = i / 30, c_ = i % 30;
      const float cx = (float)c_ * cw + cw * 0.5f, hw = std::min(4.0f, std::max(1.0f, cw * 0.25f)), ww = std::min(8.0f, std::max(2.0f, cw * 0.5f));
      rect(ix + (cx - hw) * tx, y0 + ((float)r_ * rh + 1) * ty, ww * tx, (rh - 3) * ty, i < on ? lit : off);
    }
  }
  // fila inferior: arma secundaria y granadas
  const float ry = y + 86.2f * s;
  const WeaponSlot& o = w.other();
  if (o.def) {
    std::snprintf(key, sizeof key, "w_%s", o.def->key.c_str());
    icon(key, ix, ry + 2.5f * s, 25 * s, 12.5f * s, hex(0xffffff, 0.8f));
    if (o.def->hasHeat) std::snprintf(b, sizeof b, "calor");
    else std::snprintf(b, sizeof b, "%d / %d", o.ammo, o.reserve);
    text(RegI, 10 * s, ix + 28.5f * s, baseline(RegI, 10 * s, ry + 1.5f * s, 14.5f * s), b, hex(0x9fb0bb), 0, 1.0f);
  }
  // granadas: dos hexágonos (apagados los que faltan) y ×n
  const float gx = ix + iw - 46.2f * s;
  for (int i = 0; i < 2; ++i) {
    const float hx = gx + (float)i * 15.6f * s, hy = ry + 2.8f * s, hs = 11.9f * s;
    const bool onG = i < h.grenades;
    const Color c = onG ? col::warm : hex(0xffffff, 0.2f);
    const float pts[12] = {hx + hs * 0.5f, hy, hx + hs, hy + hs * 0.25f, hx + hs, hy + hs * 0.75f, hx + hs * 0.5f, hy + hs, hx, hy + hs * 0.75f, hx, hy + hs * 0.25f};
    if (onG) ring(hx + hs * 0.5f, hy + hs * 0.5f, hs * 0.45f, hs * 0.95f, alpha(col::warm, 0.35f), alpha(col::warm, 0));
    poly(pts, 6, c);
  }
  std::snprintf(b, sizeof b, "\xC3\x97%d", h.grenades);
  text(BoldI, 10.6f * s, gx + 31.2f * s, baseline(BoldI, 10.6f * s, ry + 1 * s, 15.4f * s), b, col::warm, 0, 1.0f);
}

/// Versión táctil del panel de arma: una tarjeta baja junto al radar, para dejar libre la columna izquierda. La otra arma y las granadas se leen en sus botones.
void weaponCard(const Metrics& m, const WeaponState& w) {
  const float s = m.s;
  const WeaponSlot& sl = w.cur();
  const WeaponDef& d = *sl.def;
  const float x = m.sl + 84 * s, y = m.st, pw = std::min(142.0f * s, m.W * 0.5f - 102 * s - x), ph = 52 * s;
  if (pw < 60 * s) return;
  Shape sh = box(x, y, pw, ph, 4.4f * s);
  sh.cut[1] = 9 * s;
  fill(sh, hex(0x0a1a2c, 0.62f), hex(0x06101e, 0.5f));
  rect(x, y + 3 * s, 2.2f * s, ph - 6 * s, col::neon);
  const float ix = x + 9 * s, iw = pw - 17 * s;
  char b[40];
  std::snprintf(b, sizeof b, "w_%s", d.key.c_str());
  const float icw = std::min(44 * s, iw * 0.36f);
  icon(b, ix + iw - icw, y + 5 * s, icw, 19 * s, hex(0xffffff, 0.92f));
  textIn(Semi, 8 * s, ix + iw * 0.5f, iw * 0.5f, y + 32 * s, upper(d.shortName.c_str()), hex(0x8fe9ff), Right, 0.4f * s, true, 1.0f);
  const float big = 27 * s, cy = y + 18 * s;
  if (d.hasHeat) {
    const float hp = clampf(sl.heat, 0, 1);
    std::snprintf(b, sizeof b, "%d%%", (int)std::lround(hp * 100));
    textIn(BoldI, big * 0.8f, ix, iw * 0.6f, cy, b, hp > 0.7f ? col::bad : col::white, Left, 0, true, 1.0f);
    rect(ix, y + 42 * s, iw, 4 * s, hex(0xffffff, 0.18f));
    rect(ix, y + 42 * s, iw * hp, 4 * s, hp > 0.7f ? col::bad : col::white);
    return;
  }
  const bool low = sl.ammo * 4 < std::max(1, d.mag);
  const Color c = low && !w.reloading() ? hex(0xff6a5a) : col::white;
  if (w.reloading()) std::snprintf(b, sizeof b, "···"); else std::snprintf(b, sizeof b, "%d", sl.ammo);
  const float base = cy + capHeight(BoldI, big) * 0.5f, aw = text(BoldI, big, ix, base, b, c, 0, 1.0f);
  std::snprintf(b, sizeof b, "/%d", sl.reserve);
  text(RegI, 13 * s, ix + aw + 4 * s, base, b, hex(0xcfdbe3), 0, 1.0f);
  // una marca por bala mientras quepan; con cargadores grandes, una por cada dos o tres
  const int mag = std::max(1, d.mag), grp = (mag + 39) / 40, n = (mag + grp - 1) / grp, on = (sl.ammo + grp - 1) / grp;
  const float cw = iw / (float)n, tw = std::min(cw * 0.62f, 7 * s);
  for (int i = 0; i < n; ++i) rect(ix + (float)i * cw, y + 41 * s, tw, 6 * s, i < on ? c : hex(0xffffff, 0.16f));
}

// ---------- escudo y vida (#vitals) ----------
void vitals(const Metrics& m, const HudState& h) {
  const float s = m.s, em = m.em, W = 187.5f * s, x0 = m.W * 0.5f - W * 0.5f, y0 = m.st;
  // latido
  {
    const float hx = x0, hy = y0 + (14.5f * s - 13.75f * s) * 0.5f, k = 23.75f * s / 40.0f;
    const float P[7][2] = {{0, 10}, {10, 10}, {13, 3}, {18, 17}, {22, 6}, {25, 10}, {40, 10}};
    for (int i = 0; i < 6; ++i) {
      line(hx + P[i][0] * k, hy + (P[i][1] - 3) * k * 1.0f + 0.0f, hx + P[i + 1][0] * k, hy + (P[i + 1][1] - 3) * k, 2.0f * k, alpha(col::neon, 0.35f));
      line(hx + P[i][0] * k, hy + (P[i][1] - 3) * k, hx + P[i + 1][0] * k, hy + (P[i + 1][1] - 3) * k, 1.1f * k, col::neon);
    }
  }
  const float sx = x0 + 31.25f * s, sw = 127.8f * s, sh_ = 14.4f * s;
  Shape hexS = box(sx, y0 + 0.1f * s, sw, sh_);
  for (int i = 0; i < 4; ++i) { hexS.cut[i] = 0.025f * sw; hexS.cutV[i] = sh_ * 0.5f; }
  glow(hexS, 0.35f * em, alpha(col::acc, 0.28f));
  fill(hexS, hex(0x061424, 0.85f));
  stroke(hexS, 1.5f * s, col::neon2);
  const float f = clampf(h.sh / kShieldMax, 0, 1);
  const bool low = h.sh < 30;
  const float blink = low ? (std::fmod(h.time, 0.5f) < 0.25f ? 1.0f : 0.35f) : 1.0f;
  const float bx = sx + 0.55f * em, by = y0 + 0.1f * s + 0.16f * em, bw = sw - 1.1f * em, bh = sh_ - 0.32f * em;
  if (f > 0) {
    const Color c0 = low ? hex(0xffc0b8) : hex(0xbff6ff), c1 = low ? hex(0xff4a3d) : hex(0x29c8ff), c2 = low ? hex(0xb91c1c) : hex(0x0b7fd0);
    rectV(bx, by, bw * f, bh * 0.5f, alpha(c0, blink), alpha(c1, blink));
    rectV(bx, by + bh * 0.5f, bw * f, bh * 0.5f, alpha(c1, blink), alpha(c2, blink));
  }
  for (int i = 1; i <= 10; ++i) rect(sx + sw * (float)i / 10.0f - s, y0 + 0.1f * s, s, sh_, hex(0x020a0e, 0.65f));
  char b[16];
  std::snprintf(b, sizeof b, "%d", (int)std::ceil(clampf(h.sh, 0, 100)));
  const float nx = sx + sw + 7.5f * s;
  text(BoldI, 10 * s, nx + 21 * s - textWidth(BoldI, 10 * s, b), baseline(BoldI, 10 * s, y0, 14.5f * s), b, hex(0xcfeff7), 0, 1.0f);
  // vida: 8 marcas inclinadas
  const int pn = std::max(0, (int)std::ceil(h.hp / (100.0f / 8.0f)));
  const bool lowHp = h.hp < 35;
  const float pw = 20.15f * s, pitch = 23.9f * s, py = y0 + 18.3f * s, ph = 5.3f * s;
  for (int i = 0; i < 8; ++i) {
    Shape p = box(x0 + (float)i * pitch, py, pw, ph);
    p.skew = kTan20;
    if (i < pn) {
      const Color c = lowHp ? hex(0xff4646) : col::white;
      glow(p, 0.4f * em, alpha(c, lowHp ? 0.6f : 0.4f));
      fill(p, c);
    } else fill(p, hex(0xffffff, 0.17f));
  }
}

Color teamText(int t, float a = 1) { return t == 0 ? hex(0x7db8ff, a) : hex(0xff8078, a); }   // para textos: se leen sobre fondo oscuro o rojo
Color teamCol(int t, float a = 1) { return t == 0 ? hex(0x2f7bff, a) : hex(0xf0403a, a); }

/// Marcador 6 contra 6: tiempo y bajas de cada equipo (el propio primero y con borde blanco).
void topPanelTeams(const Metrics& m, const HudState& h) {
  const float s = m.s, y = m.st, hgt = 28 * s, tw = 42 * s, cw = 40 * s, pad = 5 * s, total = tw + 2 * cw + 3 * pad;
  const float x = m.W - m.sr - 108 * s - total, cy = y + hgt * 0.5f;
  glassPanel(box(x, y, total, hgt, 4.4f * s), s, 0, 3 * s);
  char b[16];
  std::snprintf(b, sizeof b, "%d:%02d", std::max(0, h.timeSec) / 60, std::max(0, h.timeSec) % 60);
  textIn(BoldI, 14 * s, x + pad, tw - pad, cy, b, col::warm, Center);
  for (int i = 0; i < 2; ++i) {
    const int t = i == 0 ? h.myTeam : 1 - h.myTeam;
    const float bx = x + pad + tw + (float)i * (cw + pad * 0.6f), by = y + 4.5f * s, bh = hgt - 9 * s;
    const Shape q = box(bx, by, cw - pad * 0.4f, bh, 2.5f * s);
    fill(q, teamCol(t, 0.8f));
    rect(bx, by + bh - 2 * s, (cw - pad * 0.4f) * clampf((float)h.teamScore[t] / (float)std::max(1, h.teamLimit), 0, 1), 2 * s, hex(0xffffff, 0.85f));  // avance hacia el límite
    if (i == 0) stroke(q, 1.2f * s, col::white);
    std::snprintf(b, sizeof b, "%d", h.teamScore[t]);
    textIn(Bold, 14 * s, bx, cw - pad * 0.4f, cy - 0.5f * s, b, col::white, Center);
  }
}

// ---------- marcador (#topc) ----------
void topPanel(const Metrics& m, const HudState& h) {
  if (h.teams) { topPanelTeams(m, h); return; }
  const float s = m.s, pad = 0.6f * m.em, y = m.st, hgt = 28 * s;
  char tm[16], a[16], l[16];
  std::snprintf(tm, sizeof tm, "%d:%02d", std::max(0, h.timeSec) / 60, std::max(0, h.timeSec) % 60);
  std::snprintf(a, sizeof a, "%d", h.myKills);
  std::snprintf(l, sizeof l, "%d", h.leadKills);
  const float fpx = 11.875f * s, npx = 1.15f * fpx, tpx = 15 * s, gap = 10 * s, g2 = 0.3f * fpx;
  const char* lead = "L\xC3\x8D" "DER";
  const float w1 = textWidth(BoldI, tpx, tm), wl1 = textWidth(RegI, fpx, "T\xC3\x9A", 0.08f * fpx) + 0.08f * fpx, wn1 = textWidth(BoldI, npx, a);
  const float wl2 = textWidth(RegI, fpx, lead, 0.08f * fpx) + 0.08f * fpx, wn2 = textWidth(BoldI, npx, l);
  const float total = pad + w1 + gap + wl1 + g2 + wn1 + gap + wl2 + g2 + wn2 + pad + 3 * s;
  const float x = m.W - m.sr - 108 * s - total;
  Shape sh = box(x, y, total, hgt, 4.4f * s);
  sh.cut[0] = 0.04f * total; sh.cutV[0] = 0.3f * hgt;
  glassPanel(sh, s, 0, 3 * s);
  float cx = x + pad;
  const float cy = y + hgt * 0.5f;
  text(BoldI, tpx, cx, cy + capHeight(BoldI, tpx) * 0.5f, tm, col::warm, 0, 1.0f); cx += w1 + gap;
  text(RegI, fpx, cx, cy + capHeight(RegI, fpx) * 0.5f, "T\xC3\x9A", hex(0xcfdbe3), 0.08f * fpx, 1.0f); cx += wl1 + g2;
  text(BoldI, npx, cx, cy + capHeight(BoldI, npx) * 0.5f, a, col::white, 0, 1.0f); cx += wn1 + gap;
  text(RegI, fpx, cx, cy + capHeight(RegI, fpx) * 0.5f, lead, hex(0xcfdbe3), 0.08f * fpx, 1.0f); cx += wl2 + g2;
  text(BoldI, npx, cx, cy + capHeight(BoldI, npx) * 0.5f, l, col::white, 0, 1.0f);
}

// ---------- rastreador de movimiento (#radar) ----------
void radar(const Metrics& m, const HudState& h) {
  const float s = m.s, S = 75.0f * s / 160.0f, cx = m.sl + 37.5f * s, cy = m.st + (h.touch ? 0.0f : 118.75f * s) + 37.5f * s;  // en táctil, en la esquina
  const float R = 25.0f, rr = 70.0f;
  glow(box(cx - 77 * S, cy - 77 * S, 154 * S, 154 * S, 77 * S), 7 * S, alpha(col::neon, 0.3f));
  disc(cx, cy, 77 * S, hex(0x060e14, 0.66f), hex(0x060e14, 0.66f));
  // cuña de visión (±0,62 rad respecto a delante)
  {
    const float a0 = -1.5708f - 0.62f, a1 = -1.5708f + 0.62f;
    for (int i = 0; i < 8; ++i) {
      const float p = a0 + (a1 - a0) * (float)i / 8.0f, q = a0 + (a1 - a0) * (float)(i + 1) / 8.0f;
      tri(cx, cy, cx + std::cos(p) * 77 * S, cy + std::sin(p) * 77 * S, cx + std::cos(q) * 77 * S, cy + std::sin(q) * 77 * S, hex(0x47e6ff, 0.13f));
    }
  }
  const float lw = std::max(1.0f, s * 0.7f);
  ring(cx, cy, 77 * S - 1.5f * S, 77 * S, hex(0x47e6ff, 0.55f), hex(0x47e6ff, 0.55f));
  for (float r_ : {26.0f, 51.0f}) ring(cx, cy, r_ * S - 0.5f * S, r_ * S + 0.5f * S, hex(0x47e6ff, 0.2f), hex(0x47e6ff, 0.2f));
  line(cx, cy - 76 * S, cx, cy + 76 * S, lw, hex(0x47e6ff, 0.2f));
  line(cx - 76 * S, cy, cx + 76 * S, cy, lw, hex(0x47e6ff, 0.2f));
  const float t = std::fmod(h.time, 1.5f) / 1.5f;
  ring(cx, cy, (6 + t * 70) * S - S, (6 + t * 70) * S + S, hex(0x47e6ff, 0.55f * (1 - t)), hex(0x47e6ff, 0.55f * (1 - t)));
  for (int i = 0; i < h.nBlips; ++i) {
    const float bx = h.blips[i].x, by = h.blips[i].y;
    if (std::sqrt(bx * bx + by * by) > R) continue;
    const Color bc = h.blips[i].mate ? hex(0x5fb4ff) : hex(0xff4a4a);
    const float f = rr / R, X = cx + bx * f * S, Y = cy - by * f * S, rad = (h.blips[i].fire ? 6.0f : 4.0f) * S;
    ring(X, Y, rad, rad + (h.blips[i].fire ? 8 : 3) * S, alpha(bc, 0.5f), alpha(bc, 0));
    disc(X, Y, rad, bc, bc);
    if (h.blips[i].fire) ring(X, Y, 9 * S - S * 0.6f, 9 * S + S * 0.6f, alpha(bc, 0.8f), alpha(bc, 0.8f));
  }
  tri(cx, cy - 8 * S, cx + 6 * S, cy + 6 * S, cx, cy + 3 * S, col::acc);
  tri(cx, cy - 8 * S, cx, cy + 3 * S, cx - 6 * S, cy + 6 * S, col::acc);
  textIn(Semi, 11 * S, cx - 30 * S, 60 * S, cy + 70 * S, "25 m", hex(0xbeebf5, 0.75f), Center);
}

// ---------- capa táctil ----------
/// Joystick: en reposo solo un aro tenue que marca dónde apoyar el pulgar; al tocar aparece completo bajo el dedo.
void joystick(const Metrics& m, const TouchHud& t) {
  const float s = m.s;
  const bool act = t.joyActive;
  const float bx = act ? t.joyBaseX : t.hintX, by = act ? t.joyBaseY : t.hintY, R = t.joyRadius, on = act ? 1.0f : 0.6f;
  disc(bx, by, R, hex(0x1e466e, 0.3f * on), hex(0x06101e, 0.36f * on), 1.0f);
  ring(bx, by, R - 9 * s, R, hex(0x3fe0ff, 0), hex(0x3fe0ff, 0.18f * on));
  ring(bx, by, R - 1.6f * s, R, hex(0x3fe0ff, 0.75f * on), hex(0x3fe0ff, 0.75f * on));
  const float k = R * 2.0f / 100.0f * 0.87f;
  for (int d = 0; d < 4; ++d) {
    const float P[4][3][2] = {{{44, 11}, {50, 5}, {56, 11}}, {{44, 89}, {50, 95}, {56, 89}}, {{11, 44}, {5, 50}, {11, 56}}, {{89, 44}, {95, 50}, {89, 56}}};
    for (int i = 0; i < 2; ++i) line(bx + (P[d][i][0] - 50) * k, by + (P[d][i][1] - 50) * k, bx + (P[d][i + 1][0] - 50) * k, by + (P[d][i + 1][1] - 50) * k, 3.0f * k, hex(0xe8fbff, 0.85f * on));
  }
  const float kx = act ? t.joyKnobX : bx, ky = act ? t.joyKnobY : by, kr = R * 0.42f;
  if (act) ring(kx, ky, kr, kr + 8 * s, hex(0x3fe0ff, 0.45f), hex(0x3fe0ff, 0));
  disc(kx, ky, kr, hex(0x96e1ff, act ? 0.85f : 0.28f), hex(0x2878b4, act ? 0.8f : 0.22f), 1.0f, -0.1f);
}

/// Botón redondo: fondo translúcido para que se vea el escenario; brilla solo al pulsarlo o con el interruptor activo. `dim` = no disponible.
void touchButton(const Metrics& m, const TouchButton& b, const char* icn, bool fire, bool warmTint, float iconFrac, bool dim = false) {
  if (!b.visible || b.r <= 0) return;
  const float s = m.s, R = b.r, lit = b.down || b.on, av = dim ? 0.45f : 1.0f;
  const Color rim = warmTint ? col::warm : col::neon;
  if (lit) {
    ring(b.x, b.y, R, R + 9 * s, alpha(rim, 0.5f), alpha(rim, 0));
    disc(b.x, b.y, R, alpha(rim, 0.6f), hex(0x0a2846, 0.75f), 1.0f);
  } else {
    disc(b.x, b.y, R, fire ? hex(0x1e5082, 0.6f) : hex(0x1a3c5e, 0.5f * av), fire ? hex(0x06101e, 0.62f) : hex(0x06101e, 0.55f * av), 0.8f, -0.2f);
    ring(b.x, b.y, R - 7 * s, R, alpha(rim, 0), alpha(rim, 0.2f * av));
  }
  ring(b.x, b.y, R - (fire ? 2.4f : 1.6f) * s, R, alpha(rim, lit ? 1.0f : 0.72f * av), alpha(rim, lit ? 1.0f : 0.72f * av));
  if (!icn) return;
  const float is = 2 * R * iconFrac;
  iconCentered(icn, b.x + 0.6f * s, b.y + 1.0f * s, is, hex(0x000000, 0.55f * av));
  iconCentered(icn, b.x, b.y, is, hex(0xffffff, dim ? 0.5f : 1.0f));
}

/// Cuadrados de la esquina (PAUSA y MARCADOR).
void squareButton(const Metrics& m, const TouchButton& b, const char* icn) {
  const float s = m.s, lit = b.down || b.on, q = b.r - 4 * s;  // se dibuja algo menor que la zona de toque
  const Shape sh = box(b.x - q, b.y - q, 2 * q, 2 * q, 6 * s);
  fill(sh, lit ? hex(0x3fe0ff, 0.55f) : hex(0x1a3c5e, 0.5f), hex(0x06101e, 0.55f));
  stroke(sh, 1.6f * s, hex(0x3fe0ff, lit ? 1.0f : 0.6f));
  iconCentered(icn, b.x, b.y, 2 * q * 0.58f, col::white);
}

/// Número pequeño en el borde del botón (granadas).
void badge(const Metrics& m, const TouchButton& b, int n) {
  const float s = m.s, r = 9 * s, x = b.x + b.r * 0.72f, y = b.y - b.r * 0.72f;
  char t[8];
  std::snprintf(t, sizeof t, "%d", n);
  disc(x, y, r, hex(0x07121e, 0.92f), hex(0x07121e, 0.92f));
  ring(x, y, r - 1.3f * s, r, n > 0 ? col::warm : hex(0x8a97a2), n > 0 ? col::warm : hex(0x8a97a2));
  textIn(Bold, 11.5f * s, x - r, 2 * r, y, t, n > 0 ? col::warm : hex(0xb8c2ca), Center, 0, false);
}

/// Controles táctiles. `h` = estado de la partida (munición, granadas, otra arma); nulo en el editor de controles.
void touchLayer(const Metrics& m, const TouchHud& t, const HudState* h) {
  if (!t.enabled) return;
  const float s = m.s;
  const WeaponState* w = h ? h->wpn : nullptr;
  setAlpha(t.opacity);
  joystick(m, t);
  for (int i : {(int)BtnFire, (int)BtnFireL}) touchButton(m, t.btn[i], "fire", true, false, 0.6f);
  touchButton(m, t.btn[BtnJump], "jump", false, false, 0.68f);
  touchButton(m, t.btn[BtnAds], "aim", false, false, 0.7f);
  touchButton(m, t.btn[BtnMelee], "melee", false, false, 0.66f);
  touchButton(m, t.btn[BtnCrouch], "crouch", false, false, 0.68f);
  touchButton(m, t.btn[BtnPickup], "use", false, true, 0.68f);
  touchButton(m, t.btn[BtnGrenade], "grenade", false, false, 0.66f, h && h->grenades <= 0);
  if (h) badge(m, t.btn[BtnGrenade], h->grenades);
  // RECARGA: el aro es el cargador (se vacía con los disparos) y se pone naranja cuando queda poco: se lee sin apartar la vista de la mira
  const TouchButton& rl = t.btn[BtnReload];
  const WeaponSlot* cur = w ? &w->cur() : nullptr;
  const bool mag = cur && cur->def && !cur->def->hasHeat;
  const float f = mag ? (w->reloading() ? w->reloadProgress() : clampf((float)cur->ammo / (float)std::max(1, cur->def->mag), 0, 1)) : 1.0f;
  const bool low = mag && !w->reloading() && f < 0.25f && cur->reserve > 0;
  touchButton(m, rl, "reload", false, low, 0.62f, mag && !w->reloading() && (f >= 1 || cur->reserve <= 0));
  if (mag && f > 0 && f < 1) {
    const Color rc = low ? col::warm : hex(0xffffff, 0.85f);
    ring(rl.x, rl.y, rl.r - 3.4f * s, rl.r - 0.2f * s, rc, rc, -1.5708f, -1.5708f + 6.2832f * f);
  }
  // ARMA: silueta y balas del arma a la que se cambia
  const TouchButton& sw = t.btn[BtnSwitch];
  const WeaponSlot* o = w ? &w->other() : nullptr;
  char key[32];
  if (o && o->def) std::snprintf(key, sizeof key, "w_%s", o->def->key.c_str());
  if (o && o->def) {
    touchButton(m, sw, nullptr, false, false, 0);
    const float iw = sw.r * 1.45f;
    icon(key, sw.x - iw * 0.5f, sw.y - sw.r * 0.62f, iw, iw * 0.5f, col::white);
    if (o->def->hasHeat) std::snprintf(key, sizeof key, "%d%%", (int)std::lround(clampf(o->heat, 0, 1) * 100)); else std::snprintf(key, sizeof key, "%d", o->ammo);
    textIn(Bold, 12 * s * (sw.r / (27 * s)), sw.x - sw.r, 2 * sw.r, sw.y + sw.r * 0.42f, key, hex(0xcfeff7), Center, 0, false, 1.0f);
  } else touchButton(m, sw, "swap", false, false, 0.68f);
  squareButton(m, t.btn[BtnBoard], "board");
  squareButton(m, t.btn[BtnPause], "pause");
  setAlpha(1);
}

// marco de visor (esquinas), #visor: 2,6 em a 5 px con borde de 2 px al 30 % efectivo
void visorCorners(const Metrics& m) {
  const float s = m.s, L = 2.6f * m.em, e = 2 * s, o = 5 * s;
  const Color c = hex(0x47e6ff, 0.3f);
  rect(o, o, L, e, c); rect(o, o, e, L, c);
  rect(m.W - o - L, o, L, e, c); rect(m.W - o - e, o, e, L, c);
  rect(o, m.H - o - e, L, e, c); rect(o, m.H - o - L, e, L, c);
  rect(m.W - o - L, m.H - o - e, L, e, c); rect(m.W - o - e, m.H - o - L, e, L, c);
}

Color pingCol(int ms) { return ms < 90 ? hex(0x7dff9a) : ms < 180 ? hex(0xffd27a) : hex(0xff6a5a); }

// marcador completo (#board): panel de acero con tabla
void boardTeams(const Metrics& m, const HudState& h) {
  const float s = m.s, cw = 236 * s, gap = 8 * s, rowH = 21 * s, hd = 30 * s, hh = hd + 14 * s + 6 * rowH + 8 * s;
  const float y = m.H * 0.5f - hh * 0.5f;
  char b[40];
  for (int c = 0; c < 2; ++c) {
    const int t = c == 0 ? h.myTeam : 1 - h.myTeam;
    const float x = c == 0 ? m.W * 0.5f - gap * 0.5f - cw : m.W * 0.5f + gap * 0.5f;
    steelPanel(x, y, cw, hh, s);
    fill(box(x, y, cw, hd), teamCol(t, 0.7f));
    textIn(Semi, 13 * s, x + 10 * s, cw * 0.6f, y + hd * 0.5f, t == 0 ? "AZUL" : "ROJO", col::white, Left, 1.2f * s);
    std::snprintf(b, sizeof b, "%d", h.teamScore[t]);
    textIn(Bold, 18 * s, x + cw - 70 * s, 60 * s, y + hd * 0.5f, b, col::white, Right);
    // columnas: bajas, asistencias, muertes y ping
    const float colW = 30 * s, cR = x + cw - 10 * s, xs[4] = {cR - 34 * s - 3 * colW, cR - 34 * s - 2 * colW, cR - 34 * s - colW, cR - 34 * s};
    const char* const heads[4] = {"B", "A", "M", "MS"};
    bool pings = false;
    for (int i = 0; i < h.nScores; ++i) pings |= h.scorePing[i] > 0;
    for (int q = 0; q < (pings ? 4 : 3); ++q) textIn(Reg, 8.5f * s, xs[q], q == 3 ? 34 * s : colW, y + hd + 8 * s, heads[q], col::dim, Right);
    int idx[12], n = 0;
    for (int i = 0; i < h.nScores; ++i) if (h.scoreTeam[i] == t) idx[n++] = i;
    std::stable_sort(idx, idx + n, [&](int p, int q) { return h.scoreKills[p] > h.scoreKills[q]; });
    for (int r = 0; r < n && r < 6; ++r) {
      const int i = idx[r];
      const float ry = y + hd + 16 * s + (float)r * rowH;
      if (h.scoreMe[i]) fill(box(x + 4 * s, ry, cw - 8 * s, rowH), hex(0x47e6ff, 0.14f));
      textIn(Reg, 11.5f * s, x + 10 * s, cw * 0.42f, ry + rowH * 0.5f, h.scoreMe[i] ? "T\xC3\x9A" : h.scoreName[i], h.scoreMe[i] ? col::acc : col::ink, Left);
      const int v[3] = {h.scoreKills[i], h.scoreAssists[i], h.scoreDeaths[i]};
      for (int q = 0; q < 3; ++q) { std::snprintf(b, sizeof b, "%d", v[q]); textIn(Semi, 11.5f * s, xs[q], colW, ry + rowH * 0.5f, b, q ? col::mut : col::ink, Right); }
      if (h.scorePing[i] > 0) { std::snprintf(b, sizeof b, "%d", h.scorePing[i]); textIn(Reg, 10 * s, xs[3], 34 * s, ry + rowH * 0.5f, b, pingCol(h.scorePing[i]), Right); }
    }
  }
}

void board(const Metrics& m, const HudState& h) {
  if (h.teams) { boardTeams(m, h); return; }
  const float s = m.s, w = 330 * s, rowH = 20 * s, hh = (46 + (float)h.nScores * 20) * s;
  const float x = m.W * 0.5f - w * 0.5f, y = m.H * 0.5f - hh * 0.5f;
  steelPanel(x, y, w, hh, s);
  const float px = 11 * s;
  textIn(Semi, 10 * s, x + px, w * 0.5f, y + 16 * s, "JUGADOR", col::dim, Left, 0.8f * s);
  textIn(Semi, 10 * s, x + w - 120 * s, 50 * s, y + 16 * s, "BAJAS", col::dim, Right, 0.8f * s);
  for (int i = 0; i < h.nScores; ++i) {
    const float ry = y + 30 * s + (float)i * rowH;
    if (h.scoreMe[i]) fill(box(x + 6 * s, ry, w - 12 * s, rowH), hex(0x47e6ff, 0.12f));
    char b[40];
    std::snprintf(b, sizeof b, "%s%s", h.scoreName[i], h.scoreMe[i] ? " (t\xC3\xBA)" : "");
    textIn(Reg, 12 * s, x + px, w * 0.6f, ry + rowH * 0.5f, b, col::ink, Left);
    std::snprintf(b, sizeof b, "%d", h.scoreKills[i]);
    textIn(Semi, 12 * s, x + w - 120 * s, 50 * s, ry + rowH * 0.5f, b, col::ink, Right);
  }
}

}  // namespace

void drawTouchControls(Renderer& r, const TouchHud& t, int selected) {
  ui::begin(r);
  const Metrics m = metricsOf(r, Insets{});
  TouchHud q = t;
  q.btn[BtnPickup].visible = true;
  touchLayer(m, q, nullptr);
  if (selected < 0 || selected > BtnCount) return;
  const bool joy = selected == kTouchJoy;
  const float x = joy ? t.hintX : t.btn[selected].x, y = joy ? t.hintY : t.btn[selected].y, rad = joy ? t.hintR : t.btn[selected].r;
  ring(x, y, rad + 3 * m.s, rad + 5.5f * m.s, col::warm, col::warm);
}

void drawHud(Renderer& r, const HudState& h, const InputState& in) {
  ui::begin(r);
  const Metrics m = metricsOf(r, h.ins);
  const float W = m.W, H = m.H, cx = W * 0.5f, cy = H * 0.5f, s = m.s, k = s;
  const WeaponState& w = *h.wpn;
  const WeaponSlot& sl = w.cur();
  if (!sl.def) return;
  const WeaponDef& d = *sl.def;
  const Vec3 wc = d.rgb();
  const float ads = w.ads();

  // visión nocturna: velo muy leve con viñeta (la luz amplificada ya viene del ambiente; no debe teñir la imagen)
  if (h.nv > 0.02f) {
    const float a = clampf(h.nv, 0, 1), far = std::sqrt(W * W + H * H) * 0.5f + 4;
    r.hudRect(0, 0, W, H, 0.35f, 1.0f, 0.7f, 0.015f * a);
    for (int i = 0; i < 6; ++i) {  // viñeta en anillos
      const float r0 = H * (0.42f + 0.09f * (float)i);
      r.hudRing(cx, cy, r0, far, 40, 0, 6.2832f, 0, 0.03f, 0.03f, 0.06f * a);
    }
    textIn(Bold, 9.4f * s, cx - 200 * s, 400 * s, m.st + 4.2f * m.em + 6 * s, "VISI\xC3\x93N NOCTURNA", hex(0x96ffaa, 0.75f * a), Center, 2.8f * s);
  }

  // ocular de la mira (ACOG/telescopio): el círculo coincide con el aro 3D de la óptica (como scopeOverlay.js)
  if (h.ringPx > 4 && ads > 0.8f) {
    const float a = clampf((ads - 0.8f) / 0.18f, 0, 1), R = h.ringPx, far = std::sqrt(W * W + H * H) * 0.5f + 4;
    r.hudRing(cx, cy, R, far, 72, 0, 6.2832f, 0.02f, 0.025f, 0.03f, 0.96f * a);
    if (h.ringKind == 2) {
      r.hudRect(cx - R, cy - 0.5f * k, R * 2, 1.0f * k, 0.03f, 0.03f, 0.04f, 0.85f * a);
      r.hudRect(cx - 0.5f * k, cy - R, 1.0f * k, R * 2, 0.03f, 0.03f, 0.04f, 0.85f * a);
      r.hudRing(cx, cy, 0, 2.0f * k, 8, 0, 6.2832f, 1, 0.29f, 0.23f, a);
      for (int i = 1; i <= 5; ++i) {  // puntos mil en los cuatro brazos
        const float o = R * 0.13f * (float)i, rr = 1.3f * k;
        r.hudRing(cx + o, cy, 0, rr, 8, 0, 6.2832f, 0.03f, 0.03f, 0.04f, 0.9f * a);
        r.hudRing(cx - o, cy, 0, rr, 8, 0, 6.2832f, 0.03f, 0.03f, 0.04f, 0.9f * a);
        r.hudRing(cx, cy + o, 0, rr, 8, 0, 6.2832f, 0.03f, 0.03f, 0.04f, 0.9f * a);
        r.hudRing(cx, cy - o, 0, rr, 8, 0, 6.2832f, 0.03f, 0.03f, 0.04f, 0.9f * a);
      }
      r.hudRect(cx - R, cy - 1.6f * k, R * 0.35f, 3.2f * k, 0.03f, 0.03f, 0.04f, 0.9f * a);  // postes gruesos en los bordes
      r.hudRect(cx + R * 0.65f, cy - 1.6f * k, R * 0.35f, 3.2f * k, 0.03f, 0.03f, 0.04f, 0.9f * a);
      r.hudRect(cx - 1.6f * k, cy + R * 0.65f, 3.2f * k, R * 0.35f, 0.03f, 0.03f, 0.04f, 0.9f * a);
    } else {
      r.hudRect(cx - R, cy - 0.3f * k, R - 10 * k, 0.6f * k, 0.04f, 0.06f, 0.08f, 0.8f * a);
      r.hudRect(cx + 10 * k, cy - 0.3f * k, R - 10 * k, 0.6f * k, 0.04f, 0.06f, 0.08f, 0.8f * a);
      r.hudRect(cx - 0.3f * k, cy + 10 * k, 0.6f * k, R - 10 * k, 0.04f, 0.06f, 0.08f, 0.8f * a);
      for (int i = 0; i < 6; ++i) {  // chevron luminoso
        const float t = (float)i / 5.0f;
        r.hudRect(cx - (9 - 9 * t) * k - 0.7f * k, cy + (12 - 13 * t) * k, 1.6f * k, 1.6f * k, 1.0f, 0.29f, 0.23f, a);
        r.hudRect(cx + (9 - 9 * t) * k - 0.9f * k, cy + (12 - 13 * t) * k, 1.6f * k, 1.6f * k, 1.0f, 0.29f, 0.23f, a);
      }
      r.hudRing(cx, cy, 0, 1.2f * k, 8, 0, 6.2832f, 1, 0.29f, 0.23f, a);
      for (int i = 1; i <= 4; ++i) {  // marcas de caída de bala (cada vez más estrechas)
        const float y = cy + (12.0f + 9.0f * (float)i) * k, wdt = (7.0f - 1.2f * (float)i) * k;
        r.hudRect(cx - wdt, y - 0.4f * k, wdt * 2, 0.8f * k, 0.04f, 0.06f, 0.08f, 0.85f * a);
      }
    }
  } else {
    // mira de cadera (se atenúa al apuntar)
    const float a = (1 - clampf(ads * 1.6f, 0, 1)) * 0.95f;
    const bool hot = h.enemyAimed;
    if (a > 0.02f && !h.dead) reticle(r, d.reticle, h.spreadPx, k, cx, cy, hot ? 1.0f : 1.0f, hot ? 0.25f : 1.0f, hot ? 0.25f : 1.0f, a);
    // retícula de la óptica (se proyecta en el cristal: aparece con la transición de apuntado y se balancea con el arma)
    const float oa = clampf((ads - 0.45f) / 0.4f, 0, 1);
    if (oa > 0.01f && !d.scope) {
      const float ox = cx + h.sway[0] * ads, oy = cy + h.sway[1] * ads;
      if (h.optic == 1) {  // réflex: punto rojo con halo
        r.hudRing(ox, oy, 0, 4.0f * k, 12, 0, 6.2832f, 1.0f, 0.15f, 0.1f, 0.25f * oa);
        r.hudRing(ox, oy, 0, 1.7f * k, 10, 0, 6.2832f, 1.0f, 0.3f, 0.22f, oa);
      } else if (h.optic == 2) {  // holográfica: aro de 65 MOA con punto central y marcas, en el color del arma
        const float R = 15.0f * k, t = 1.3f * k;
        r.hudRing(ox, oy, R - t * 0.5f, R + t * 0.5f, 40, 0, 6.2832f, wc.x, wc.y, wc.z, 0.9f * oa);
        r.hudRing(ox, oy, R - t * 2.0f, R + t * 2.0f, 40, 0, 6.2832f, wc.x, wc.y, wc.z, 0.12f * oa);
        for (int i = 0; i < 4; ++i) {  // marcas cardinales
          const float an = 1.5708f * (float)i, sx = std::cos(an), sy = std::sin(an);
          r.hudLine(ox + sx * (R + 1.5f * k), oy + sy * (R + 1.5f * k), ox + sx * (R + 5.5f * k), oy + sy * (R + 5.5f * k), t, wc.x, wc.y, wc.z, 0.9f * oa);
        }
        r.hudRing(ox, oy, 0, 1.6f * k, 10, 0, 6.2832f, wc.x, wc.y, wc.z, oa);
      } else if (h.optic == 0) {  // alza y punto: solo un punto discreto (en el móvil ayuda a apuntar)
        r.hudRing(ox, oy, 0, 1.2f * k, 8, 0, 6.2832f, hot ? 1.0f : wc.x, hot ? 0.25f : wc.y, hot ? 0.25f : wc.z, 0.55f * oa);
      }
    }
  }

  // marcador de impacto (X)
  if (h.hitT > 0 || h.killT > 0) {
    const bool kill = h.killT > 0;
    const float t = kill ? h.killT / 0.45f : h.hitT / 0.13f, in_ = (kill ? 9.0f : 6.0f) * k, out = (kill ? 22.0f : 14.0f) * k, a = clampf(t * 1.5f, 0, 1);
    const float cr = 1.0f, cg = kill || h.hitHead ? 0.25f : 1.0f, cb = kill || h.hitHead ? 0.25f : 1.0f;
    for (int sx = -1; sx <= 1; sx += 2)
      for (int sy = -1; sy <= 1; sy += 2) r.hudLine(cx + sx * in_, cy + sy * in_, cx + sx * out, cy + sy * out, 3.0f * k, cr, cg, cb, a);
  }

  // avisos y barra bajo la mira: carga del riel, recarga, calor
  const Color warm = col::warm;
  if (w.reloading()) {
    rbar(m, w.reloadProgress(), d.hasHeat);
    centerText(m, Semi, 15.6f, cy - 34 * s - 8 * s, d.hasHeat ? "VENTILANDO" : "RECARGANDO", warm, 0.12f);
  } else if (d.charge > 0 && w.chargeFrac() > 0) {
    rbar(m, w.chargeFrac(), false);
  } else if (d.hasHeat && sl.heat > 0.02f) {
    rbar(m, sl.heat, true);
  }
  if (!w.reloading()) {
    if (w.overheated()) centerText(m, Semi, 15.6f, cy - 34 * s - 8 * s, "SOBRECALENTADO", col::bad, 0.12f);
    else if (!d.hasHeat && sl.ammo <= 0) centerText(m, Semi, 15.6f, cy - 34 * s - 8 * s, sl.reserve > 0 ? (h.touch ? "PULSA RECARGA" : "PULSA R") : "SIN MUNICI\xC3\x93N", sl.reserve > 0 ? warm : col::bad, 0.12f);
  }

  // destello rojo al recibir daño y viñeta con la vida baja
  if (h.hurt > 0.01f || h.hp < 35) {
    const float a = std::max(h.hurt * 0.5f, h.hp < 35 && !h.dead ? (35 - h.hp) / 35.0f * 0.3f : 0.0f), far = std::sqrt(W * W + H * H) * 0.5f + 4;
    for (int i = 0; i < 4; ++i) r.hudRing(cx, cy, H * (0.38f + 0.12f * (float)i), far, 40, 0, 6.2832f, 0.8f, 0.05f, 0.05f, a * 0.5f);
  }
  // indicadores de dirección del daño: cuñas rojas alrededor de la mira
  for (const HudState::Ind& di : h.ind) {
    if (di.a <= 0.01f) continue;
    const float R0 = 110 * k, R1 = R0 + 34 * k, aa = di.ang;
    const float sx = std::sin(aa), sy = -std::cos(aa), px = -sy, py = sx;  // radial y tangente (pantalla)
    r.hudTri(cx + sx * R1, cy + sy * R1, cx + sx * R0 + px * 16 * k, cy + sy * R0 + py * 16 * k, cx + sx * R0 - px * 16 * k, cy + sy * R0 - py * 16 * k, 1.0f, 0.15f, 0.1f, clampf(di.a, 0, 1) * 0.9f);
  }

  visorCorners(m);
  if (h.touch) weaponCard(m, w); else weaponPanel(m, h, w);
  vitals(m, h);
  topPanel(m, h);
  radar(m, h);

  // últimas bajas (#feed): bajo los botones de la esquina, alineado a la derecha
  {
    float y = m.st + 50 * s;
    const float fpx = 10.625f * s;
    for (int i = 0; i < 4; ++i) {
      if (h.feedKill[i].victim && h.feedA[i] > 0.01f) {  // baja: atacante, arma y víctima
        const HudState::Kill& q = h.feedKill[i];
        const float a = clampf(h.feedA[i], 0, 1), ic = q.killer ? 2.1f * fpx : 0.0f, hd = q.head ? 0.9f * fpx : 0.0f, g = 0.45f * fpx, bh = 1.6f * fpx;
        const float kw = q.killer ? textWidth(Semi, fpx, q.killer) + g : 0.0f, vw = textWidth(Semi, fpx, q.victim), bw = kw + ic + hd + (ic > 0 ? g : 0) + vw + 1.2f * fpx;
        float x = W - m.sr - bw;
        const Shape sh = box(x, y, bw, bh, 0.3f * fpx);
        fill(sh, hex(0x05090d, 0.6f * a));
        if (q.me) stroke(sh, std::max(1.0f, s * 0.8f), hex(0xffd27a, 0.7f * a));
        const float by = baseline(Semi, fpx, y, bh);
        x += 0.6f * fpx;
        if (q.killer) {
          text(Semi, fpx, x, by, q.killer, q.kt < 0 ? hex(0xffcc88, a) : teamText(q.kt, a), 0, 1.0f);
          x += kw;
          hudIcon(r, q.icon && q.icon[0] ? q.icon : "aim", x + ic * 0.5f, y + bh * 0.5f, ic, 1, 1, 1, 0.92f * a);
          x += ic;
          if (q.head) { r.hudRing(x + hd * 0.5f, y + bh * 0.5f, 0, 0.26f * fpx, 12, 0, 6.2832f, 1.0f, 0.35f, 0.25f, a); x += hd; }
          x += g;
        }
        text(Semi, fpx, x, by, q.victim, q.vt < 0 ? hex(0xffcc88, a) : teamText(q.vt, a), 0, 1.0f);
        y += bh + 2 * s;
        continue;
      }
      if (!h.feed[i] || !h.feed[i][0] || h.feedA[i] <= 0.01f) continue;
      const float a = clampf(h.feedA[i], 0, 1), tw = textWidth(Reg, fpx, h.feed[i]), bw = tw + 1.2f * fpx, bh = 1.3f * fpx + 0.3f * fpx;
      const float x = W - m.sr - bw;
      fill(box(x, y, bw, bh, 0.3f * fpx), hex(0x000000, 0.52f * a));
      text(Reg, fpx, x + 0.6f * fpx, baseline(Reg, fpx, y, bh), h.feed[i], hex(0xffcc88, a), 0, 1.0f);
      y += bh + 2 * s;
    }
  }
  if (h.showFps) {
    char fb[24];
    std::snprintf(fb, sizeof fb, "%d FPS", (int)std::lround(h.fps));
    textIn(Reg, 9.4f * s, cx - 60 * s, 120 * s, H - m.sb - 5 * s, fb, hex(0x9fb0bb), Center);
  }

  if (h.dead) {
    r.hudRect(0, 0, W, H, 0.35f, 0.0f, 0.0f, 0.4f);
    char b[64];
    if (h.killer && h.killer[0]) {
      centerText(m, Semi, 12.5f, cy - 74 * s, "TE ELIMIN\xC3\x93", hex(0xffb0a6), 0.14f);
      centerText(m, Bold, 30.4f, cy - 44 * s, h.killer, h.killerTeam < 0 ? hex(0xff4d40) : teamText(h.killerTeam), 0.04f);
      if (h.killerWpn && h.killerWpn[0]) { std::snprintf(b, sizeof b, "con %s", h.killerWpn); centerText(m, Reg, 13, cy - 18 * s, b, hex(0xdfe8ee), 0.02f); }
    } else centerText(m, Bold, 30.4f, cy - 40 * s, "ELIMINADO", hex(0xff4d40), 0.04f);
    std::snprintf(b, sizeof b, "REAPARECES EN %d", (int)std::ceil(h.respawnIn));
    centerText(m, Semi, 14, cy + 4 * s, b, col::white, 0.06f);
  }
  if (h.countdown > 0) {  // cuenta atrás de la ronda
    const float f = h.countdown - std::floor(h.countdown);
    char b[8];
    std::snprintf(b, sizeof b, "%d", (int)std::ceil(h.countdown));
    centerText(m, Semi, 14, cy - 96 * s, h.teams ? (h.myTeam == 0 ? "ERES DEL EQUIPO AZUL" : "ERES DEL EQUIPO ROJO") : "PREP\xC3\x81RATE", h.teams ? teamText(h.myTeam) : col::white, 0.12f);
    centerText(m, Bold, 54 + 16 * f, cy - 50 * s, b, col::white, 0);
  } else if (h.annT > 0 && h.ann) {
    centerText(m, Bold, 16, cy - 112 * s, h.ann, hex(h.annTone > 0 ? 0x8fe9ff : h.annTone < 0 ? 0xff8a7a : 0xffe3a8, clampf(h.annT * 2, 0, 1)), 0.1f);
  }
  if (h.medalT > 0 && h.medal && !h.dead && !h.showBoard) {  // baja, racha o asistencia
    const float a = clampf(h.medalT * 2.5f, 0, 1);
    centerText(m, Bold, 17, cy + 84 * s, h.medal, hex(0xffd27a, a), 0.1f);
    if (h.medalSub) centerText(m, Reg, 12, cy + 103 * s, h.medalSub, hex(0xdfe8ee, a), 0.02f);
  }
  if (h.shielded && !h.dead && h.countdown <= 0) centerText(m, Bold, 12.5f, cy + 58 * s, "PROTEGIDO HASTA QUE DISPARES", hex(0xbff3ff, 0.88f + 0.12f * std::sin(h.time * 10)), 0.08f);
  if (h.netBad) centerText(m, Bold, 14, cy - 136 * s, "CONEXI\xC3\x93N INESTABLE", hex(0xff6a5a, 0.65f + 0.35f * std::sin(h.time * 8)), 0.1f);
  if (h.ping > 0) {
    char b[16];
    std::snprintf(b, sizeof b, "%d ms", h.ping);
    textIn(Reg, 9.4f * s, cx + (h.showFps ? 30 : -30) * s, 60 * s, H - m.sb - 5 * s, b, pingCol(h.ping), Center);
  }
  if (h.prompt) {   // #prompt
    const float fpx = 13.1f * s, tw = textWidth(Reg, fpx, h.prompt), bw = tw + 1.6f * fpx, bh = 1.45f * fpx + 0.5f * fpx, x = cx - bw * 0.5f, y = cy + 40 * s;
    const Shape sh = box(x, y, bw, bh, 0.5f * fpx);
    fill(sh, hex(0x080e14, 0.62f));
    stroke(sh, std::max(1.0f, s * 0.8f), hex(0xffd27a, 0.5f));
    textIn(Reg, fpx, x, bw, y + bh * 0.5f, h.prompt, hex(0xffe3a8), Center);
  }
  if (h.tip && h.tipT > 0) centerText(m, Reg, 13.75f, cy + 78 * s, h.tip, hex(0xbff3ff, clampf(h.tipT * 2, 0, 1)));

  touchLayer(m, in.touch, &h);
  if (h.showBoard) board(m, h);
}

}  // namespace av
