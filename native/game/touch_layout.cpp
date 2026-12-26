#include "touch_layout.h"
#include "ui_scale.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace av {

namespace {
// Centro {x, y} desde la esquina inferior de su lado y radio, en unidades de diseño. 1 u = 0,17 mm en un móvil de 6,5": 26 u de radio son ~9 mm de botón.
struct Spec { int btn; float x, y, r; bool left; };
const Spec kSpec[] = {
    {BtnFire, 92, 104, 44, false},                                                                     // reposo del pulgar derecho
    {BtnAds, 40, 178, 30, false},    {BtnJump, 178, 92, 29, false},    {BtnCrouch, 142, 32, 26, false},  // anillo: lo más usado
    {BtnReload, 112, 190, 26, false}, {BtnGrenade, 172, 158, 26, false}, {BtnMelee, 44, 32, 26, false},
    {BtnSwitch, 236, 134, 27, false}, {BtnPickup, 244, 66, 31, false},                                   // segundo arco
    {BtnFireL, 62, 226, 32, true},
};
constexpr float kJoyX = 112, kJoyY = 108, kJoyR = 56;

struct Safe { float u, l, t, r, b; };
Safe safeOf(float W, float H, const Insets& ins) {
  const float u = uiDesignH(W, H) / 400.0f;
  return {u, std::max(12.0f * u, ins.l), std::max(8.0f * u, ins.t), std::max(12.0f * u, ins.r), std::max(8.0f * u, ins.b)};
}
bool isLeft(int item) { return item == kTouchJoy || item == BtnFireL; }
float clampTo(float v, float lo, float hi) { return hi < lo ? (lo + hi) * 0.5f : std::max(lo, std::min(hi, v)); }
float finite(float v, float lo, float hi, float def) { return std::isfinite(v) ? std::max(lo, std::min(hi, v)) : def; }
}  // namespace

const char* touchIconName(int b) {
  switch (b) {
    case BtnFire: case BtnFireL: return "fire"; case BtnAds: return "aim"; case BtnReload: return "reload"; case BtnSwitch: return "swap";
    case BtnPickup: return "use"; case BtnJump: return "jump"; case BtnGrenade: return "grenade"; case BtnMelee: return "melee";
    case BtnCrouch: return "crouch"; case BtnPause: return "pause"; case BtnBoard: return "board"; default: return "";
  }
}

const char* touchItemName(int b) {
  switch (b) {
    case BtnFire: return "FUEGO"; case BtnFireL: return "FUEGO IZQ."; case BtnAds: return "MIRA"; case BtnReload: return "RECARGA";
    case BtnSwitch: return "ARMA"; case BtnPickup: return "RECOGER"; case BtnJump: return "SALTO"; case BtnGrenade: return "GRANADA";
    case BtnMelee: return "GOLPE"; case BtnCrouch: return "AGACHAR"; case kTouchJoy: return "JOYSTICK"; default: return "";
  }
}

std::string touchConfigToString(const TouchConfig& c) {
  char b[64];
  std::snprintf(b, sizeof b, "1;%d;%d;%d", (int)std::lround(c.opacity * 100), c.leftFire ? 1 : 0, c.adsHold ? 1 : 0);
  std::string s = b;
  for (int i = 0; i < kTouchItems; ++i) {
    const TouchConfig::Item& q = c.item[i];
    if (!q.moved && q.scale == 1.0f) continue;
    // enteros (décimas y %): el texto no depende del separador decimal del sistema
    std::snprintf(b, sizeof b, ";%s:%d:%d:%d:%d", i == kTouchJoy ? "joy" : i == BtnFireL ? "fireL" : touchIconName(i), q.moved ? 1 : 0, (int)std::lround(q.x * 10), (int)std::lround(q.y * 10), (int)std::lround(q.scale * 100));
    s += b;
  }
  return s;
}

TouchConfig touchConfigFromString(const std::string& s) {
  TouchConfig c;
  int op = 85, lf = 0, ah = 0;
  if (std::sscanf(s.c_str(), "1;%d;%d;%d", &op, &lf, &ah) != 3) return c;
  c.opacity = finite((float)op / 100.0f, 0.3f, 1.0f, 0.85f); c.leftFire = lf != 0; c.adsHold = ah != 0;
  size_t p = 0;
  for (int n = 0; n < 4 && p != std::string::npos; ++n) p = s.find(';', n ? p + 1 : 0);
  while (p != std::string::npos) {
    char name[12];
    int mv = 0, x = 0, y = 0, sc = 100;
    if (std::sscanf(s.c_str() + p + 1, "%11[a-zA-Z]:%d:%d:%d:%d", name, &mv, &x, &y, &sc) == 5)
      for (int i = 0; i < kTouchItems; ++i) {
        if (!touchEditable(i) || std::string(name) != (i == kTouchJoy ? "joy" : i == BtnFireL ? "fireL" : touchIconName(i))) continue;
        TouchConfig::Item& q = c.item[i];
        q.moved = mv != 0; q.x = finite((float)x / 10.0f, 0, 2000, 0); q.y = finite((float)y / 10.0f, 0, 2000, 0); q.scale = finite((float)sc / 100.0f, 0.7f, 1.5f, 1);
      }
    p = s.find(';', p + 1);
  }
  return c;
}

void touchMoveItem(TouchConfig& c, int item, float px, float py, float W, float H, const Insets& ins) {
  if (!touchEditable(item)) return;
  const Safe s = safeOf(W, H, ins);
  TouchConfig::Item& q = c.item[item];
  q.moved = true;
  q.x = std::max(0.0f, isLeft(item) ? (px - s.l) / s.u : (W - s.r - px) / s.u);
  q.y = std::max(0.0f, (H - s.b - py) / s.u);
}

void layoutTouchHud(TouchHud& t, float W, float H, const Insets& ins, const TouchConfig& cfg) {
  const Safe s = safeOf(W, H, ins);
  const float u = s.u;
  t.enabled = true;
  t.unit = u;
  t.opacity = cfg.opacity;
  t.adsHold = cfg.adsHold;
  auto place = [&](int item, float dx, float dy, float r0, bool left, float& ox, float& oy, float& rad) {
    const TouchConfig::Item& q = cfg.item[item];
    rad = r0 * q.scale * u;
    const float x = (q.moved ? q.x : dx) * u, y = (q.moved ? q.y : dy) * u;
    ox = clampTo(left ? s.l + x : W - s.r - x, s.l + rad, W - s.r - rad);
    oy = clampTo(H - s.b - y, s.t + rad, H - s.b - rad);
  };
  for (const Spec& q : kSpec) { TouchButton& b = t.btn[q.btn]; place(q.btn, q.x, q.y, q.r, q.left, b.x, b.y, b.r); }
  t.btn[BtnFireL].visible = cfg.leftFire;
  // pausa y marcador: cuadrados de 44 u arriba a la derecha
  TouchButton& p = t.btn[BtnPause];
  p.r = 22.0f * u; p.x = W - s.r - p.r; p.y = s.t + p.r;
  TouchButton& bd = t.btn[BtnBoard];
  bd.r = 22.0f * u; bd.x = W - s.r - 52.0f * u - bd.r; bd.y = s.t + bd.r;
  // joystick flotante: nace donde se apoya el dedo a la izquierda del 42 % de la pantalla; en reposo se ve dónde cae el pulgar
  place(kTouchJoy, kJoyX, kJoyY, kJoyR, true, t.hintX, t.hintY, t.hintR);
  t.joyRadius = t.hintR;
  t.joyZoneX = W * 0.42f;
  if (!t.joyActive) { t.joyBaseX = t.joyKnobX = t.hintX; t.joyBaseY = t.joyKnobY = t.hintY; }
}

}  // namespace av
