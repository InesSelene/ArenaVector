// Controles táctiles: disposición sin solapes en muchas pantallas, reparto de los toques, joystick, interruptores, ajustes guardados y editor.
#include <cmath>
#include <cstdio>
#include <string>

#include "game.h"
#include "settings.h"
#include "touch_input.h"
#include "touch_layout.h"

using namespace av;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FALLO %s:%d: %s -> ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static float gapOf(const TouchHud& t, int a, int b) {
  const float dx = t.btn[a].x - t.btn[b].x, dy = t.btn[a].y - t.btn[b].y;
  return std::sqrt(dx * dx + dy * dy) - t.btn[a].r - t.btn[b].r;
}

int main() {
  struct Scr { float w, h; Insets in; const char* n; };
  const Scr scr[] = {{1600, 720, {60, 0, 0, 0}, "20:9 720p"}, {1280, 720, {}, "16:9 720p"}, {1280, 720, {70, 0, 70, 0}, "16:9 con muesca"}, {2400, 1080, {90, 0, 90, 0}, "20:9 1080p"},
                     {2608, 1200, {110, 0, 0, 40}, "19.5:9 1200p"}, {2000, 1200, {}, "tableta 5:3"}, {1600, 1200, {}, "tableta 4:3"}, {960, 540, {}, "16:9 540p"}};
  TouchConfig left; left.leftFire = true;
  for (const Scr& s : scr) {
    TouchHud t;
    layoutTouchHud(t, s.w, s.h, s.in, left);
    for (int i = 0; i < BtnCount; ++i) {
      const TouchButton& b = t.btn[i];
      CHECK(b.x - b.r >= s.in.l - 0.5f && b.x + b.r <= s.w - s.in.r + 0.5f && b.y - b.r >= s.in.t - 0.5f && b.y + b.r <= s.h - s.in.b + 0.5f, "%s: botón %s fuera de la zona segura", s.n, touchIconName(i));
      CHECK(touchHitButton(t, b.x, b.y) == i, "%s: el centro de %s pulsa otro botón", s.n, touchIconName(i));
      for (int j = i + 1; j < BtnCount; ++j) CHECK(gapOf(t, i, j) >= 6 * t.unit, "%s: %s y %s a %.1f u", s.n, touchIconName(i), touchIconName(j), gapOf(t, i, j) / t.unit);
      if (i != BtnFireL) CHECK(b.x - b.r > s.w * 0.5f + 40 * t.unit, "%s: %s tapa la mira", s.n, touchIconName(i));
    }
    CHECK(t.hintX + t.hintR < t.joyZoneX && t.hintY + t.hintR < s.h, "%s: joystick en su zona", s.n);
    const float dx = t.btn[BtnFireL].x - t.hintX, dy = t.btn[BtnFireL].y - t.hintY;
    CHECK(std::sqrt(dx * dx + dy * dy) - t.btn[BtnFireL].r - t.hintR > 6 * t.unit, "%s: FUEGO izquierdo sobre el joystick", s.n);
  }

  // ---- toques ----
  InputState in;
  layoutTouchHud(in.touch, 1600, 720, {});
  in.touch.btn[BtnPickup].visible = false;
  TouchInput ti;
  const TouchHud& t = in.touch;
  auto at = [&](int b) { return t.btn[b]; };
  // disparar y mirar arrastrando, con el joystick en el otro dedo
  ti.down(in, true, 0, 200, 500); ti.move(in, 0, 200, 500 - t.joyRadius);
  CHECK(t.joyActive && in.moveY > 0.99f && std::fabs(in.moveX) < 0.01f, "adelante a tope: %.2f %.2f", in.moveX, in.moveY);
  ti.down(in, true, 1, at(BtnFire).x, at(BtnFire).y); ti.move(in, 1, at(BtnFire).x - 40, at(BtnFire).y);
  CHECK(in.fire && in.firePress && in.lookDX < -1, "disparar y girar a la vez");
  // el joystick sigue al dedo: tras pasarse 200 px, volver un radio y pico ya invierte el sentido
  ti.move(in, 0, 200, 100); ti.move(in, 0, 200, 100 + t.joyRadius * 1.6f);
  CHECK(in.moveY < -0.5f, "cambio de sentido inmediato: %.2f", in.moveY);
  ti.up(in, 0); CHECK(!t.joyActive && in.moveX == 0 && in.moveY == 0, "soltar el joystick");
  ti.up(in, 1); CHECK(!in.fire, "soltar FUEGO");
  // zona muerta sin salto
  ti.down(in, true, 0, 200, 500); ti.move(in, 0, 200 + t.joyRadius * 0.1f, 500); CHECK(in.moveX == 0, "zona muerta");
  ti.move(in, 0, 200 + t.joyRadius * 0.16f, 500); CHECK(in.moveX > 0 && in.moveX < 0.15f, "arranque suave: %.2f", in.moveX); ti.up(in, 0);
  // cualquier botón de combate deja mirar; PAUSA no
  for (int b : {BtnAds, BtnJump, BtnReload, BtnGrenade, BtnSwitch, BtnMelee}) {
    in.lookDX = 0; ti.down(in, true, 2, at(b).x, at(b).y); ti.move(in, 2, at(b).x + 30, at(b).y); ti.up(in, 2);
    CHECK(in.lookDX > 1, "mirar desde %s", touchIconName(b));
  }
  // mismo gesto (en proporción a la pantalla), mismo giro en 720p y 1440p
  in.lookDX = 0; ti.down(in, true, 2, 900, 300); ti.move(in, 2, 980, 300); ti.up(in, 2); const float a = in.lookDX;
  InputState hi; layoutTouchHud(hi.touch, 3200, 1440, {}); TouchInput th; th.down(hi, true, 2, 1800, 600); th.move(hi, 2, 1960, 600);
  CHECK(std::fabs(hi.lookDX - a) < 0.5f, "giro igual en 720p y 1440p: %.1f %.1f", a, hi.lookDX);
  // interruptores
  in.ads = false; in.touch.btn[BtnAds].on = false;
  ti.down(in, true, 3, at(BtnAds).x, at(BtnAds).y); ti.up(in, 3); CHECK(in.ads && t.btn[BtnAds].on, "MIRA alterna");
  ti.down(in, true, 3, at(BtnAds).x, at(BtnAds).y); ti.up(in, 3); CHECK(!in.ads, "MIRA se quita");
  in.touch.adsHold = true;
  ti.down(in, true, 3, at(BtnAds).x, at(BtnAds).y); CHECK(in.ads, "MIRA mantenida"); ti.up(in, 3); CHECK(!in.ads, "MIRA suelta");
  ti.down(in, true, 3, at(BtnCrouch).x, at(BtnCrouch).y); ti.up(in, 3); CHECK(in.crouch, "agachado");
  ti.down(in, true, 3, at(BtnJump).x, at(BtnJump).y); CHECK(!in.crouch && !t.btn[BtnCrouch].on, "SALTO pone de pie"); ti.up(in, 3);
  // dos FUEGO a la vez: sigue disparando hasta soltar los dos
  layoutTouchHud(in.touch, 1600, 720, {}, left);
  ti.down(in, true, 4, at(BtnFireL).x, at(BtnFireL).y); ti.down(in, true, 5, at(BtnFire).x, at(BtnFire).y); ti.up(in, 4);
  CHECK(in.fire, "queda FUEGO derecho"); ti.up(in, 5); CHECK(!in.fire, "los dos sueltos");
  ti.down(in, true, 6, at(BtnBoard).x, at(BtnBoard).y); ti.cancel(in); CHECK(!in.board && !in.fire && !in.ads, "cancelar suelta todo");

  // ---- ajustes ----
  TouchConfig c; c.opacity = 0.55f; c.leftFire = c.adsHold = true; c.item[BtnGrenade].scale = 1.25f;
  touchMoveItem(c, BtnJump, 1100, 400, 1600, 720, {}); touchMoveItem(c, kTouchJoy, 250, 420, 1600, 720, {});
  const TouchConfig d = touchConfigFromString(touchConfigToString(c));
  CHECK(touchConfigToString(d) == touchConfigToString(c) && d.leftFire && d.adsHold && d.item[BtnJump].moved, "ida y vuelta: %s", touchConfigToString(d).c_str());
  TouchHud q; layoutTouchHud(q, 1600, 720, {}, d);
  CHECK(std::fabs(q.btn[BtnJump].x - 1100) < 1 && std::fabs(q.btn[BtnJump].y - 400) < 1 && std::fabs(q.hintX - 250) < 1, "cada control donde se dejó");
  layoutTouchHud(q, 3200, 1440, {}, d);
  CHECK(std::fabs(q.btn[BtnJump].x - 2200) < 2 && std::fabs(q.btn[BtnJump].y - 800) < 2, "misma posición con otra resolución");
  for (const char* bad : {"", "basura", "1;999;x", "1;900;1;0;jump:1:99999:-5:900;pause:1:0:0:100;;:", "1;50;0;0;jump:1:nan"}) {
    const TouchConfig e = touchConfigFromString(bad);
    layoutTouchHud(q, 1600, 720, {}, e);
    CHECK(e.opacity >= 0.3f && e.opacity <= 1 && q.btn[BtnJump].x > 0 && q.btn[BtnJump].x < 1600 && q.btn[BtnJump].y > 0 && q.btn[BtnPause].x > 1500, "texto dañado: %s", bad);
  }
  Settings s; s.hud = touchConfigToString(c);
  CHECK(saveSettings("test_touch_ajustes.txt", s), "guardar"); Settings r; loadSettings("test_touch_ajustes.txt", r); std::remove("test_touch_ajustes.txt");
  CHECK(r.hud == s.hud, "hud en ajustes.txt: %s", r.hud.c_str());

  std::printf(g_fail ? "%d fallos\n" : "controles táctiles: OK\n", g_fail);
  return g_fail ? 1 : 0;
}
