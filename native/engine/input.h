// Entrada abstracta: cada plataforma rellena esta estructura y el juego la consume.
#pragma once

namespace av {

/// Botones táctiles del lado derecho (posición y radio en píxeles de pantalla).
enum TouchBtn { BtnFire = 0, BtnAds, BtnReload, BtnSwitch, BtnPickup, BtnJump, BtnGrenade, BtnMelee, BtnCrouch, BtnPause, BtnBoard, BtnFireL, BtnCount };  // BtnFireL = segundo FUEGO a la izquierda (opcional)
/// x, y = centro; r = radio (los botones son círculos; PAUSA se dibuja como cuadrado redondeado del mismo radio). on = interruptor activo (MIRA, AGACHAR).
struct TouchButton { float x = 0, y = 0, r = 0; bool down = false, visible = true, on = false; };

/// Márgenes seguros de la pantalla en píxeles (muesca, esquinas redondeadas, barras del sistema).
struct Insets { float l = 0, t = 0, r = 0, b = 0; };

struct TouchHud {            // lo que el HUD dibuja para el control táctil (Android)
  bool enabled = false;
  bool joyActive = false;
  float joyBaseX = 0, joyBaseY = 0, joyKnobX = 0, joyKnobY = 0, joyRadius = 0;
  float hintX = 0, hintY = 0, hintR = 0;  // círculo de ayuda del joystick (dónde aparece)
  float joyZoneX = 0;                     // el joystick flotante nace a la izquierda de esta x
  float unit = 1;                         // píxeles por unidad de diseño (alto de diseño / 400)
  float opacity = 0.85f;                  // opacidad de los controles (ajuste del jugador)
  bool adsHold = false;                   // MIRA: false = tocar para alternar, true = apuntar mientras se mantiene
  TouchButton btn[BtnCount];
};

struct InputState {
  float moveX = 0;      // -1 izquierda .. +1 derecha
  float moveY = 0;      // -1 atrás .. +1 adelante
  float lookDX = 0;     // acumulado desde el último fotograma, en píxeles (derecha +)
  float lookDY = 0;     // acumulado, en píxeles (abajo +)
  bool jump = false;    // mantenido
  bool fire = false;    // mantenido
  bool crouch = false;  // agachado (mantenido en PC con C; interruptor en táctil)
  bool ads = false;     // mantenido (apuntar)
  bool board = false;   // mantenido: marcador (Tab en PC, botón MARCADOR en táctil)
  // Flancos: la plataforma los pone a true al pulsar; el juego los consume (los pone a false) en update().
  bool firePress = false, reloadPress = false, switchPress = false, pickupPress = false, grenadePress = false, meleePress = false;
  // Menús: toque/clic en píxeles de pantalla (uiTap = flanco, lo consume el juego) y botón atrás/Esc.
  float uiX = 0, uiY = 0;
  bool uiTap = false, backPress = false;
  bool uiHeld = false, uiRelease = false;  // dedo/botón aún pulsado (uiX/uiY siguen al puntero) y flanco al soltar: arrastres en menús
  Insets insets;        // márgenes seguros (los rellena la plataforma; el HUD los respeta)
  TouchHud touch;
};

}  // namespace av
