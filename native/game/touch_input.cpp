#include "touch_input.h"

#include <algorithm>
#include <cmath>

namespace av {

int touchHitButton(const TouchHud& t, float x, float y) {
  int best = -1;
  float bd = 1.25f;
  for (int b = 0; b < BtnCount; ++b) {
    const TouchButton& k = t.btn[b];
    if (!k.visible || k.r <= 0) continue;
    const float dx = x - k.x, dy = y - k.y, d = std::sqrt(dx * dx + dy * dy) / k.r;
    if (d < bd) { bd = d; best = b; }
  }
  return best;
}

TouchInput::Pointer* TouchInput::find(int id) {
  for (Pointer& p : ptrs_) if (p.role != Pointer::None && p.id == id) return &p;
  return nullptr;
}

void TouchInput::press(InputState& in, int b, bool down) {
  TouchHud& t = in.touch;
  t.btn[b].down = down;
  switch (b) {
    case BtnFire: case BtnFireL: in.fire = t.btn[BtnFire].down || t.btn[BtnFireL].down; if (down) in.firePress = true; break;
    case BtnAds:
      if (t.adsHold) in.ads = down;
      else if (down) in.ads = !in.ads;
      t.btn[b].on = in.ads;
      break;
    case BtnMelee: if (down) in.meleePress = true; break;
    case BtnCrouch: if (down) { in.crouch = !in.crouch; t.btn[b].on = in.crouch; } break;
    case BtnPause: if (down) in.backPress = true; break;
    case BtnBoard: in.board = down; break;
    case BtnJump:
      in.jump = down;
      if (down && in.crouch) in.crouch = t.btn[BtnCrouch].on = false;  // agachado, SALTO pone de pie
      break;
    case BtnReload: if (down) in.reloadPress = true; break;
    case BtnSwitch: if (down) in.switchPress = true; break;
    case BtnPickup: if (down) in.pickupPress = true; break;
    case BtnGrenade: if (down) in.grenadePress = true; break;
    default: break;
  }
}

void TouchInput::stick(InputState& in, float x, float y) {
  TouchHud& t = in.touch;
  const float R = t.joyRadius > 1 ? t.joyRadius : 1;
  float dx = x - t.joyBaseX, dy = y - t.joyBaseY, len = std::sqrt(dx * dx + dy * dy);
  if (len > R) {  // el joystick sigue al dedo: al cambiar de sentido responde sin tener que volver al centro
    t.joyBaseX += dx * (1 - R / len); t.joyBaseY += dy * (1 - R / len);
    dx *= R / len; dy *= R / len; len = R;
  }
  t.joyKnobX = t.joyBaseX + dx; t.joyKnobY = t.joyBaseY + dy;
  // zona muerta del 12 % sin salto al salir de ella y velocidad máxima desde el 85 % del recorrido
  const float k = std::max(0.0f, std::min(1.0f, (len / R - 0.12f) / (0.85f - 0.12f)));
  in.moveX = len > 0 ? dx / len * k : 0;
  in.moveY = len > 0 ? -dy / len * k : 0;
}

void TouchInput::down(InputState& in, bool playing, int id, float x, float y) {
  Pointer* p = find(id);
  if (p) up(in, id);
  for (Pointer& q : ptrs_) if (q.role == Pointer::None) { p = &q; break; }
  if (!p) return;
  if (!playing) {
    in.uiX = x; in.uiY = y; in.uiTap = true;
    if (!in.uiHeld) { *p = {Pointer::Menu, id, -1, x, y}; in.uiHeld = true; }
    return;
  }
  TouchHud& t = in.touch;
  const int b = touchHitButton(t, x, y);
  *p = {Pointer::Look, id, b, x, y};
  if (b >= 0) { p->role = Pointer::Button; press(in, b, true); }
  else if (x < t.joyZoneX && !t.joyActive) {
    p->role = Pointer::Joy;
    t.joyActive = true;
    // cerca del borde la base se aparta un poco para que siempre quede recorrido hacia ese lado
    const float m = t.joyRadius * 0.6f;
    t.joyBaseX = std::max(x, m); t.joyBaseY = y;
    stick(in, x, y);
  }
}

void TouchInput::move(InputState& in, int id, float x, float y) {
  Pointer* p = find(id);
  if (!p) return;
  if (p->role == Pointer::Menu) { in.uiX = x; in.uiY = y; }
  else if (p->role == Pointer::Joy) stick(in, x, y);
  else if (p->role == Pointer::Look || (p->button != BtnPause && p->button != BtnBoard && p->button != BtnFireL)) {
    // mirar: zona libre y también arrastrando desde cualquier botón de combate. Normalizado por el tamaño de pantalla: el mismo
    // gesto gira lo mismo en un teléfono de 720p que en uno de 1440p (1,5 a 900 px de alto).
    const float k = 1.5f * 2.25f / (in.touch.unit > 0.1f ? in.touch.unit : 2.25f);
    in.lookDX += (x - p->lastX) * k;
    in.lookDY += (y - p->lastY) * k;
  }
  p->lastX = x; p->lastY = y;
}

void TouchInput::up(InputState& in, int id) {
  Pointer* p = find(id);
  if (!p) return;
  const Pointer q = *p;
  *p = Pointer{};
  if (q.role == Pointer::Menu) { in.uiHeld = false; in.uiRelease = true; }
  else if (q.role == Pointer::Joy) { in.moveX = in.moveY = 0; in.touch.joyActive = false; }
  else if (q.role == Pointer::Button) {
    for (const Pointer& o : ptrs_) if (o.role == Pointer::Button && o.button == q.button) return;  // otro dedo sigue en el mismo botón
    press(in, q.button, false);
  }
}

void TouchInput::cancel(InputState& in) {
  for (Pointer& p : ptrs_) p = Pointer{};
  in.moveX = in.moveY = 0;
  in.jump = in.fire = in.ads = in.crouch = in.board = false;
  in.touch.joyActive = false;
  if (in.uiHeld) { in.uiHeld = false; in.uiRelease = true; }
  for (TouchButton& b : in.touch.btn) b.down = b.on = false;
}

}  // namespace av
