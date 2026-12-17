#include "hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "rules.h"
#include "stb_easy_font.h"

namespace av {

static char g_textBuf[16384];  // búfer de stb_easy_font (4 vértices de 16 bytes por cuadro): sin asignaciones por fotograma

float hudTextWidth(const char* s, float scale) { return (float)stb_easy_font_width(const_cast<char*>(s)) * scale; }

float hudText(Renderer& r, float x, float y, float scale, const char* s, float cr, float cg, float cb, float ca, bool shadow) {
  struct V { float x, y, z; unsigned char c[4]; };
  const int quads = stb_easy_font_print(0, 0, const_cast<char*>(s), nullptr, g_textBuf, (int)sizeof g_textBuf);
  const V* v = reinterpret_cast<const V*>(g_textBuf);
  if (shadow) {
    const float o = std::max(1.0f, scale * 0.6f);
    for (int q = 0; q < quads; ++q) {
      const V& a = v[q * 4];
      const V& c = v[q * 4 + 2];
      r.hudRect(x + a.x * scale + o, y + a.y * scale + o, (c.x - a.x) * scale, (c.y - a.y) * scale, 0, 0, 0, ca * 0.75f);
    }
  }
  for (int q = 0; q < quads; ++q) {
    const V& a = v[q * 4];
    const V& c = v[q * 4 + 2];
    r.hudRect(x + a.x * scale, y + a.y * scale, (c.x - a.x) * scale, (c.y - a.y) * scale, cr, cg, cb, ca);
  }
  return hudTextWidth(s, scale);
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

void bar(Renderer& r, float x, float y, float w, float h, float f, float cr, float cg, float cb) {
  r.hudRect(x - 2, y - 2, w + 4, h + 4, 0, 0, 0, 0.55f);
  r.hudRect(x, y, w * clampf(f, 0, 1), h, cr, cg, cb, 0.95f);
}

void button(Renderer& r, const TouchButton& b, const char* label, float cr, float cg, float cb) {
  if (!b.visible || b.r <= 0) return;
  r.hudRing(b.x, b.y, 0, b.r, 28, 0, 6.2832f, cr, cg, cb, b.down ? 0.42f : 0.17f);
  r.hudRing(b.x, b.y, b.r - 3, b.r, 28, 0, 6.2832f, 1, 1, 1, b.down ? 0.8f : 0.45f);
  float sc = std::floor(b.r * 1.45f / std::max(1.0f, hudTextWidth(label, 1.0f)));
  sc = clampf(sc, 1.0f, 4.0f);
  hudTextCentered(r, b.x, b.y - 4.0f * sc, sc, label, 1, 1, 1, 0.9f);
}

}  // namespace

void drawHud(Renderer& r, const HudState& h, const InputState& in) {
  const float W = (float)r.width(), H = (float)r.height(), cx = W * 0.5f, cy = H * 0.5f;
  const float k = std::max(1.0f, H / 720.0f);
  const WeaponState& w = *h.wpn;
  const WeaponSlot& s = w.cur();
  if (!s.def) return;
  const WeaponDef& d = *s.def;
  const Vec3 wc = d.rgb();
  const float ads = w.ads();

  // visión nocturna: velo verde con viñeta oscura (la luz amplificada ya viene del ambiente)
  if (h.nv > 0.02f) {
    const float a = clampf(h.nv, 0, 1), far = std::sqrt(W * W + H * H) * 0.5f + 4;
    r.hudRect(0, 0, W, H, 0.24f, 1.0f, 0.43f, 0.07f * a);
    for (int i = 0; i < 6; ++i) {  // viñeta en anillos
      const float r0 = H * (0.42f + 0.09f * (float)i);
      r.hudRing(cx, cy, r0, far, 40, 0, 6.2832f, 0, 0.12f, 0.03f, 0.1f * a);
    }
    hudTextCentered(r, cx, 62 * k, 2.2f * k, "VISION NOCTURNA", 0.6f, 1.0f, 0.67f, 0.75f * a);
  }

  // ocular de la mira (ACOG/telescopio): el círculo coincide con el aro 3D de la óptica (como scopeOverlay.js)
  if (h.ringPx > 4 && ads > 0.8f) {
    const float a = clampf((ads - 0.8f) / 0.18f, 0, 1), R = h.ringPx, far = std::sqrt(W * W + H * H) * 0.5f + 4;
    r.hudRing(cx, cy, R, far, 72, 0, 6.2832f, 0.02f, 0.025f, 0.03f, 0.96f * a);
    if (h.ringKind == 2) {
      r.hudRect(cx - R, cy - 0.5f * k, R * 2, 1.0f * k, 0.03f, 0.03f, 0.04f, 0.85f * a);
      r.hudRect(cx - 0.5f * k, cy - R, 1.0f * k, R * 2, 0.03f, 0.03f, 0.04f, 0.85f * a);
      r.hudRing(cx, cy, 0, 2.0f * k, 8, 0, 6.2832f, 1, 0.29f, 0.23f, a);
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
    }
  } else {
    // mira de cadera (se atenúa al apuntar)
    const float a = (1 - clampf(ads * 1.6f, 0, 1)) * 0.95f;
    const bool hot = h.enemyAimed;
    if (a > 0.02f) reticle(r, d.reticle, h.spreadPx, k, cx, cy, hot ? 1.0f : 1.0f, hot ? 0.25f : 1.0f, hot ? 0.25f : 1.0f, a);
    if (ads > 0.3f && !d.scope) r.hudRing(cx, cy, 0, 1.8f * k, 8, 0, 6.2832f, hot ? 1.0f : wc.x, hot ? 0.25f : wc.y, hot ? 0.25f : wc.z, clampf(ads, 0, 1) * 0.8f);
  }

  // marcador de impacto (X)
  if (h.hitT > 0 || h.killT > 0) {
    const bool kill = h.killT > 0;
    const float t = kill ? h.killT / 0.45f : h.hitT / 0.13f, in_ = (kill ? 9.0f : 6.0f) * k, out = (kill ? 22.0f : 14.0f) * k, a = clampf(t * 1.5f, 0, 1);
    const float cr = kill || h.hitHead ? 1.0f : 1.0f, cg = kill || h.hitHead ? 0.25f : 1.0f, cb = kill || h.hitHead ? 0.25f : 1.0f;
    for (int sx = -1; sx <= 1; sx += 2)
      for (int sy = -1; sy <= 1; sy += 2) r.hudLine(cx + sx * in_, cy + sy * in_, cx + sx * out, cy + sy * out, 3.0f * k, cr, cg, cb, a);
  }

  // barras bajo la mira: carga del riel, recarga, calor
  const float by = cy + 70 * k;
  if (w.reloading()) {
    bar(r, cx - 60 * k, by, 120 * k, 7 * k, w.reloadProgress(), 1, 1, 1);
    hudTextCentered(r, cx, by + 12 * k, 2 * k, d.hasHeat ? "VENTILANDO" : "RECARGANDO", 1, 1, 1, 0.9f);
  } else if (d.charge > 0 && w.chargeFrac() > 0) {
    bar(r, cx - 60 * k, by, 120 * k, 7 * k, w.chargeFrac(), wc.x, wc.y, wc.z);
  } else if (w.overheated()) {
    hudTextCentered(r, cx, by, 2.4f * k, "SOBRECALENTADO", 1, 0.3f, 0.2f, 1);
  } else if (!d.hasHeat && s.ammo <= 0) {
    hudTextCentered(r, cx, by, 2.4f * k, s.reserve > 0 ? "PULSA R" : "SIN MUNICION", 1, 0.8f, 0.2f, 1);
  }

  // panel de arma y munición
  {
    const float px = h.touch ? cx - 150 * k : W - 300 * k, py = H - 130 * k;
    char buf[48];
    hudText(r, px, py, 3 * k, d.shortName.c_str(), wc.x, wc.y, wc.z, 1);
    if (d.hasHeat) {
      hudText(r, px, py + 32 * k, 2.2f * k, "CALOR", 0.8f, 0.85f, 0.9f, 1);
      bar(r, px, py + 58 * k, 200 * k, 12 * k, s.heat, s.heat > 0.7f ? 1.0f : wc.x, s.heat > 0.7f ? 0.3f : wc.y, s.heat > 0.7f ? 0.2f : wc.z);
    } else {
      std::snprintf(buf, sizeof buf, "%d", s.ammo);
      const float aw = hudText(r, px, py + 28 * k, 5 * k, buf, s.ammo <= 0 ? 1.0f : 1.0f, s.ammo <= 0 ? 0.3f : 1.0f, s.ammo <= 0 ? 0.3f : 1.0f, 1);
      std::snprintf(buf, sizeof buf, "/ %d", s.reserve);
      hudText(r, px + aw + 8 * k, py + 48 * k, 2.6f * k, buf, 0.75f, 0.8f, 0.85f, 1);
    }
    if (h.grenades > 0) {  // granadas: tantos puntos como quedan, en el color de la mecha
      for (int i = 0; i < h.grenades && i < 4; ++i) r.hudRect(px + (float)i * 18 * k, py + 118 * k, 12 * k, 12 * k, 1.0f, 0.5f, 0.17f, 0.95f);
      hudText(r, px + (float)std::min(h.grenades, 4) * 18 * k + 6 * k, py + 116 * k, 2.0f * k, h.touch ? "GRANADA" : "G GRANADA", 0.75f, 0.8f, 0.85f, 1);
    }
    const WeaponSlot& o = w.other();
    if (o.def) {
      if (o.def->hasHeat) std::snprintf(buf, sizeof buf, "%s  CALOR %d%%", o.def->shortName.c_str(), (int)std::lround(o.heat * 100));
      else std::snprintf(buf, sizeof buf, "%s  %d / %d", o.def->shortName.c_str(), o.ammo, o.reserve);
      hudText(r, px, py + 92 * k, 2.0f * k, buf, 0.6f, 0.65f, 0.7f, 1);
    }
  }
  // vida y escudo (abajo a la izquierda; con táctil, sobre el joystick queda libre)
  {
    const float bx = 18 * k, bw = 220 * k, bh = 11 * k;
    const float y1 = H - 62 * k - (h.touch ? 150 * k : 0), y2 = y1 + 24 * k;
    const bool lowHp = h.hp < 35;
    bar(r, bx, y1, bw, bh, h.sh / kShieldMax, 0.3f, 0.75f, 1.0f);
    bar(r, bx, y2, bw, bh, h.hp / kHealthMax, lowHp ? 1.0f : 0.35f, lowHp ? 0.25f : 0.95f, lowHp ? 0.2f : 0.4f);
    char b[16];
    std::snprintf(b, sizeof b, "%d", (int)std::lround(h.sh));
    hudText(r, bx + bw + 10 * k, y1 - 3 * k, 2.2f * k, b, 0.55f, 0.85f, 1.0f, 0.95f);
    std::snprintf(b, sizeof b, "%d", (int)std::lround(h.hp));
    hudText(r, bx + bw + 10 * k, y2 - 3 * k, 2.2f * k, b, lowHp ? 1.0f : 0.6f, lowHp ? 0.35f : 1.0f, lowHp ? 0.3f : 0.6f, 0.95f);
  }
  // destello rojo al recibir daño y viñeta con la vida baja
  if (h.hurt > 0.01f || h.hp < 35) {
    const float a = std::max(h.hurt * 0.5f, h.hp < 35 && !h.dead ? (35 - h.hp) / 35.0f * 0.3f : 0.0f), far = std::sqrt(W * W + H * H) * 0.5f + 4;
    for (int i = 0; i < 4; ++i) r.hudRing(cx, cy, H * (0.38f + 0.12f * (float)i), far, 40, 0, 6.2832f, 0.8f, 0.05f, 0.05f, a * 0.5f);
  }
  // indicadores de dirección del daño: cuñas rojas alrededor de la mira
  for (const HudState::Ind& d : h.ind) {
    if (d.a <= 0.01f) continue;
    const float R0 = 110 * k, R1 = R0 + 34 * k, aa = d.ang;
    const float sx = std::sin(aa), sy = -std::cos(aa), px = -sy, py = sx;  // radial y tangente (pantalla)
    r.hudTri(cx + sx * R1, cy + sy * R1, cx + sx * R0 + px * 16 * k, cy + sy * R0 + py * 16 * k, cx + sx * R0 - px * 16 * k, cy + sy * R0 - py * 16 * k, 1.0f, 0.15f, 0.1f, clampf(d.a, 0, 1) * 0.9f);
  }
  // arriba a la derecha: marcador y últimas bajas
  {
    float y = 14 * k;
    for (int i = 0; i < h.nScores; ++i) {
      char b[40];
      std::snprintf(b, sizeof b, "%s %d", h.scoreName[i], h.scoreKills[i]);
      const float w = hudTextWidth(b, 2.0f * k);
      hudText(r, W - 16 * k - w, y, 2.0f * k, b, h.scoreMe[i] ? 0.5f : 0.85f, h.scoreMe[i] ? 0.9f : 0.85f, h.scoreMe[i] ? 1.0f : 0.85f, 0.95f);
      y += 22 * k;
    }
    y += 10 * k;
    for (int i = 0; i < 4; ++i) {
      if (!h.feed[i] || h.feedA[i] <= 0.01f) continue;
      const float w = hudTextWidth(h.feed[i], 1.8f * k);
      hudText(r, W - 16 * k - w, y, 1.8f * k, h.feed[i], 1.0f, 0.8f, 0.5f, clampf(h.feedA[i], 0, 1));
      y += 20 * k;
    }
  }
  if (h.dead) {
    r.hudRect(0, 0, W, H, 0.35f, 0.0f, 0.0f, 0.4f);
    hudTextCentered(r, cx, cy - 40 * k, 5 * k, "ELIMINADO", 1.0f, 0.3f, 0.25f, 1.0f);
    char b[40];
    std::snprintf(b, sizeof b, "REAPARECES EN %d", (int)std::ceil(h.respawnIn));
    hudTextCentered(r, cx, cy + 20 * k, 2.6f * k, b, 1, 1, 1, 0.95f);
  }
  // arriba a la izquierda: bajas y FPS
  {
    char buf[40];
    std::snprintf(buf, sizeof buf, "BAJAS %d", h.kills);
    hudText(r, 16 * k, 14 * k, 2.4f * k, buf, 1, 1, 1, 0.95f);
    std::snprintf(buf, sizeof buf, "FPS %d", (int)std::lround(h.fps));
    hudText(r, 16 * k, 42 * k, 2.0f * k, buf, 0.6f, 0.9f, 0.6f, 0.8f);
  }
  if (h.prompt) hudTextCentered(r, cx, cy + 120 * k, 2.6f * k, h.prompt, 1, 1, 0.6f, 1);
  if (h.tip && h.tipT > 0) hudTextCentered(r, cx, cy - 130 * k, 2.6f * k, h.tip, 1, 1, 1, clampf(h.tipT * 2, 0, 1));

  if (in.touch.enabled) {
    const TouchHud& t = in.touch;
    if (t.joyActive) {
      r.hudRing(t.joyBaseX, t.joyBaseY, 0, t.joyRadius, 28, 0, 6.2832f, 1, 1, 1, 0.12f);
      r.hudRing(t.joyKnobX, t.joyKnobY, 0, t.joyRadius * 0.4f, 20, 0, 6.2832f, 1, 1, 1, 0.4f);
    }
    button(r, t.btn[BtnFire], "FUEGO", 1.0f, 0.35f, 0.3f);
    button(r, t.btn[BtnAds], "MIRA", 0.6f, 0.8f, 1.0f);
    button(r, t.btn[BtnReload], "RECARGA", 1, 1, 1);
    button(r, t.btn[BtnSwitch], "CAMBIO", 1, 1, 1);
    button(r, t.btn[BtnPickup], "RECOGER", 1.0f, 0.9f, 0.3f);
    button(r, t.btn[BtnJump], "SALTO", 1, 1, 1);
    button(r, t.btn[BtnGrenade], "GRANADA", 1.0f, 0.55f, 0.2f);
  }
}

}  // namespace av
