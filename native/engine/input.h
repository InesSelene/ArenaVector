// Entrada abstracta: cada plataforma rellena esta estructura y el juego la consume.
#pragma once

namespace av {

/// Botones táctiles del lado derecho (posición y radio en píxeles de pantalla).
enum TouchBtn { BtnFire = 0, BtnAds, BtnReload, BtnSwitch, BtnPickup, BtnJump, BtnGrenade, BtnCount };
struct TouchButton { float x = 0, y = 0, r = 0; bool down = false, visible = true; };

struct TouchHud {            // lo que el HUD dibuja para el control táctil (Android)
  bool enabled = false;
  bool joyActive = false;
  float joyBaseX = 0, joyBaseY = 0, joyKnobX = 0, joyKnobY = 0, joyRadius = 0;
  TouchButton btn[BtnCount];
};

struct InputState {
  float moveX = 0;      // -1 izquierda .. +1 derecha
  float moveY = 0;      // -1 atrás .. +1 adelante
  float lookDX = 0;     // acumulado desde el último fotograma, en píxeles (derecha +)
  float lookDY = 0;     // acumulado, en píxeles (abajo +)
  bool jump = false;    // mantenido
  bool fire = false;    // mantenido
  bool ads = false;     // mantenido (apuntar)
  // Flancos: la plataforma los pone a true al pulsar; el juego los consume (los pone a false) en update().
  bool firePress = false, reloadPress = false, switchPress = false, pickupPress = false, grenadePress = false;
  // Menús: toque/clic en píxeles de pantalla (uiTap = flanco, lo consume el juego) y botón atrás/Esc.
  float uiX = 0, uiY = 0;
  bool uiTap = false, backPress = false;
  TouchHud touch;
};

}  // namespace av
