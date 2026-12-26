// Disposición de los controles táctiles: FUEGO donde cae el pulgar derecho (no en la esquina), los botones más usados en un anillo a su alrededor y el
// joystick bajo el pulgar izquierdo. El jugador puede mover y cambiar de tamaño cada control (TouchConfig, editor de game/menu_touch.cpp).
// Respeta los márgenes seguros (muesca / esquinas).
#pragma once
#include <string>

#include "input.h"

namespace av {

constexpr int kTouchJoy = BtnCount;            // el joystick, como un elemento más del editor
constexpr int kTouchItems = BtnCount + 1;

/// Ajustes de los controles táctiles del jugador. Posiciones en unidades de diseño (pantalla = 400 de alto) desde la esquina inferior derecha
/// (joystick y FUEGO izquierdo: inferior izquierda), así valen igual en otro teléfono u otra resolución.
struct TouchConfig {
  struct Item { bool moved = false; float x = 0, y = 0; float scale = 1; };
  float opacity = 0.85f;    // 0.3 .. 1
  bool leftFire = false;    // segundo botón de FUEGO a la izquierda
  bool adsHold = false;     // apuntar solo mientras se mantiene MIRA
  Item item[kTouchItems];
};

std::string touchConfigToString(const TouchConfig& c);
/// Texto vacío o dañado = valores de fábrica en lo que falte; todo se limita a rangos válidos.
TouchConfig touchConfigFromString(const std::string& s);
/// PAUSA y MARCADOR son fijos; lo demás se puede mover.
inline bool touchEditable(int item) { return item >= 0 && item < kTouchItems && item != BtnPause && item != BtnBoard; }
/// Deja el centro del elemento en (px, py) (píxeles de pantalla); el siguiente layoutTouchHud lo limita a la zona segura.
void touchMoveItem(TouchConfig& c, int item, float px, float py, float W, float H, const Insets& ins);

/// Rellena posición y radio de todos los botones y del joystick. W, H = tamaño de pantalla en píxeles; ins = márgenes seguros en píxeles.
void layoutTouchHud(TouchHud& t, float W, float H, const Insets& ins, const TouchConfig& cfg = TouchConfig{});
/// Etiqueta (nombre del icono en data/ui/icons.json) de cada botón.
const char* touchIconName(int btn);
/// Nombre en pantalla de cada elemento ("FUEGO", "JOYSTICK"...).
const char* touchItemName(int item);

}  // namespace av
