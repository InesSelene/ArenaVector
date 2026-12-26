// Toques -> InputState, sin depender de la plataforma: joystick flotante, botones y arrastre para mirar. Android le pasa cada dedo.
#pragma once
#include "input.h"

namespace av {

/// Botón pulsable bajo (x, y) o -1. La zona de toque es un 25 % mayor que el dibujo; donde dos zonas se cruzan gana el botón más cercano.
int touchHitButton(const TouchHud& t, float x, float y);

class TouchInput {
 public:
  /// playing = false: menús (el toque es un clic y el primer dedo se sigue para arrastrar).
  void down(InputState& in, bool playing, int id, float x, float y);
  void move(InputState& in, int id, float x, float y);
  void up(InputState& in, int id);
  /// Suelta todo (cambio de pantalla, pérdida de foco, gesto del sistema).
  void cancel(InputState& in);

 private:
  struct Pointer { enum Role { None, Joy, Look, Button, Menu } role = None; int id = -1, button = -1; float lastX = 0, lastY = 0; };
  static constexpr int kMax = 10;
  Pointer ptrs_[kMax];
  Pointer* find(int id);
  void press(InputState& in, int b, bool down);
  void stick(InputState& in, float x, float y);
};

}  // namespace av
