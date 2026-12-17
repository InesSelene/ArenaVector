// Disposición de los controles táctiles: copia de la capa táctil de la web (client/src/style.css, #tcl): FUEGO grande abajo a la derecha y el resto
// de botones en arco a su izquierda y encima, medidos desde la esquina inferior derecha. Respeta los márgenes seguros (muesca / esquinas).
#pragma once
#include "input.h"

namespace av {

/// Rellena posición y radio de todos los botones y del joystick. W, H = tamaño de pantalla en píxeles; ins = márgenes seguros en píxeles.
void layoutTouchHud(TouchHud& t, float W, float H, const Insets& ins);
/// Etiqueta (nombre del icono en data/ui/icons.json) de cada botón.
const char* touchIconName(int btn);

}  // namespace av
