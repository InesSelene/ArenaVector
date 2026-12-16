// Entrada abstracta: cada plataforma rellena esta estructura y el juego la consume.
#pragma once

namespace av {

struct TouchHud {            // lo que el HUD dibuja para el control táctil (Android)
  bool enabled = false;
  bool joyActive = false;
  float joyBaseX = 0, joyBaseY = 0, joyKnobX = 0, joyKnobY = 0, joyRadius = 0;
  float jumpX = 0, jumpY = 0, jumpR = 0;  // botón de salto (píxeles de pantalla)
  bool jumpDown = false;
};

struct InputState {
  float moveX = 0;      // -1 izquierda .. +1 derecha
  float moveY = 0;      // -1 atrás .. +1 adelante
  float lookDX = 0;     // acumulado desde el último fotograma, en píxeles (derecha +)
  float lookDY = 0;     // acumulado, en píxeles (abajo +)
  bool jump = false;    // mantenido
  bool fire = false;    // reservado (N2)
  TouchHud touch;
};

}  // namespace av
