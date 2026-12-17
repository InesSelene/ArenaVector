// HUD en 2D con cuadrados y triángulos (Renderer::hudRect/hudTri) y fuente de mapa de bits stb_easy_font. Sin texturas.
#pragma once
#include "data.h"
#include "input.h"
#include "renderer.h"
#include "weapon.h"

namespace av {

struct HudState {
  const WeaponState* wpn = nullptr;
  float spreadPx = 8;       // apertura de la mira en píxeles
  bool enemyAimed = false;  // la mira apunta a un muñeco
  float hitT = 0, killT = 0;  // temporizadores del marcador de impacto
  bool hitHead = false;
  int kills = 0;
  float fps = 0;
  const char* prompt = nullptr;   // "RECOGER ..." (ya con la tecla)
  const char* tip = nullptr; float tipT = 0;
  bool touch = false;
  float nv = 0;             // visión nocturna 0..1 (capa verde)
};

/// Escribe texto (ASCII) con sombra. Devuelve el ancho dibujado en píxeles. `scale` = píxeles por punto de la fuente.
float hudText(Renderer& r, float x, float y, float scale, const char* s, float cr, float cg, float cb, float ca, bool shadow = true);
float hudTextWidth(const char* s, float scale);
void hudTextCentered(Renderer& r, float cx, float y, float scale, const char* s, float cr, float cg, float cb, float ca);

/// Dibuja crosshair, munición, barras, marcadores, botones táctiles y la mira telescópica. Se llama entre beginFrame y endFrame.
void drawHud(Renderer& r, const HudState& h, const InputState& in);

}  // namespace av
