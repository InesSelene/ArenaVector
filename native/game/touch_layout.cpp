#include "touch_layout.h"
#include "ui_scale.h"

#include <algorithm>

namespace av {

namespace {
// Medidas de la web en px CSS: {derecha, abajo, tamaño} de la caja de cada botón respecto a la esquina inferior derecha del grupo (#tcl).
struct Spec { int btn; float right, bottom, size; };
const Spec kCluster[] = {
    {BtnFire, 0, 0, 92},    {BtnJump, 120, 20, 52},  {BtnReload, 104, 74, 52}, {BtnAds, 61, 111, 52}, {BtnSwitch, 4, 119, 52},
    {BtnGrenade, 167, 68, 52}, {BtnMelee, 135, 124, 52}, {BtnCrouch, 83, 162, 52}, {BtnPickup, 248, 16, 60},
};
}  // namespace

const char* touchIconName(int b) {
  switch (b) {
    case BtnFire: return "fire"; case BtnAds: return "aim"; case BtnReload: return "reload"; case BtnSwitch: return "swap";
    case BtnPickup: return "use"; case BtnJump: return "jump"; case BtnGrenade: return "grenade"; case BtnMelee: return "melee";
    case BtnCrouch: return "crouch"; case BtnPause: return "pause"; case BtnBoard: return "board"; default: return "";
  }
}

void layoutTouchHud(TouchHud& t, float W, float H, const Insets& ins) {
  // 1 px CSS = u píxeles: un móvil apaisado tiene ~400 px CSS de alto (escala 1 en la web); en pantallas más altas la web agranda (--vs) y aquí también.
  const float u = uiDesignH(W, H) / 400.0f;
  t.enabled = true;
  t.unit = u;
  const float sl = std::max(12.0f * u, ins.l), sr = std::max(12.0f * u, ins.r), st = std::max(8.0f * u, ins.t), sb = std::max(8.0f * u, ins.b);
  for (const Spec& s : kCluster) {
    TouchButton& b = t.btn[s.btn];
    b.r = s.size * 0.5f * u;
    b.x = W - sr - (s.right + s.size * 0.5f) * u;
    b.y = H - sb - (s.bottom + s.size * 0.5f) * u;
  }
  // pausa: cuadrado de 44 px CSS arriba a la derecha
  TouchButton& p = t.btn[BtnPause];
  p.r = 22.0f * u; p.x = W - sr - p.r; p.y = st + p.r;
  // marcador: otro cuadrado de 44 px a 52 px del borde (#tBoard)
  TouchButton& bd = t.btn[BtnBoard];
  bd.r = 22.0f * u; bd.x = W - sr - 52.0f * u - bd.r; bd.y = st + bd.r;
  // joystick flotante: a la izquierda del 42 % de la pantalla (como Input.js); la ayuda es un círculo de 100 px CSS
  t.joyRadius = 55.0f * u;
  t.joyZoneX = W * 0.42f;
  t.hintR = 59.0f * u; t.hintX = std::max(46.0f * u, sl) + t.hintR; t.hintY = H - std::max(30.0f * u, sb) - t.hintR;
  if (!t.joyActive) { t.joyBaseX = t.joyKnobX = t.hintX; t.joyBaseY = t.joyKnobY = t.hintY; }
}

}  // namespace av
