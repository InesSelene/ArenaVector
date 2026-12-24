// Escala de la interfaz sin dependencias (la usan los menús, el HUD y la disposición táctil).
#pragma once

namespace av {
/// Alto "de diseño" para escalar la interfaz: los menús y el HUD están pensados para 16:9 apaisado; en tabletas 4:3/16:10 o
/// ventanas de escritorio altas se escala por el ancho para que nada se monte (perfil sobre el título, botones táctiles).
inline float uiDesignH(float W, float H) { return W * 0.5625f < H ? W * 0.5625f : H; }
}  // namespace av
