// HUD en 2D con el kit de interfaz (engine/ui.h): fuentes SDF de Chakra Petch, paneles de cristal neón y botones con aro luminoso, como client/src/game/hud.js.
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
  Insets ins;               // márgenes seguros (muesca)
  float nv = 0;             // visión nocturna 0..1 (capa verde)
  float hp = 100, sh = 100; // vida y escudo (0..100)
  bool dead = false;
  float ringPx = 0;  // radio en pantalla del aro de la mira (ACOG/telescopio); 0 = sin ocular
  int ringKind = 0;   // 1 = ACOG, 2 = telescopio
  int optic = 0;      // mira montada: 0 = alza y punto, 1 = reflex (punto rojo), 2 = holografica, 3 = ACOG, 4 = telescopio
  float sway[2] = {0, 0};  // balanceo de la reticula de la optica (px)
  int grenades = 0;         // granadas que le quedan al jugador
  float respawnIn = 0;      // s hasta reaparecer (si dead)
  float hurt = 0;           // destello rojo 0..1
  struct Ind { float ang = 0, a = 0; };  // indicador de dirección del daño: ángulo en pantalla (0 = delante, + = derecha) y opacidad
  Ind ind[4];
  const char* feed[4] = {nullptr, nullptr, nullptr, nullptr};  // últimas bajas
  float feedA[4] = {0, 0, 0, 0};
  struct Kill { const char *killer = nullptr, *victim = nullptr, *icon = nullptr; int kt = -1, vt = -1; bool head = false, me = false; };
  Kill feedKill[4];          // si `victim` no es nulo, la línea es una baja: nombres con el color de su equipo y arma en medio
  // --- ritmo de la partida ---
  float countdown = 0;       // s hasta empezar la ronda (0 = en juego)
  const char* medal = nullptr; const char* medalSub = nullptr; float medalT = 0;   // baja, racha o asistencia propia
  const char* ann = nullptr; float annT = 0; int annTone = 0;                       // aviso del marcador
  const char* killer = nullptr; const char* killerWpn = nullptr; int killerTeam = -1;  // quién te eliminó
  bool shielded = false;     // protección al reaparecer
  int ping = 0;              // ms (0 = sin medir o anfitrión)
  bool netBad = false;       // hace rato que no llega nada del anfitrión
  int nScores = 0;           // marcador completo
  const char* scoreName[12] = {};
  int scoreKills[12] = {}, scoreDeaths[12] = {}, scoreAssists[12] = {}, scorePing[12] = {}, scoreTeam[12] = {};
  bool scoreMe[12] = {};
  bool teams = false;        // 6 contra 6: marcador azul/rojo
  int myTeam = 0, teamScore[2] = {0, 0}, teamLimit = 75;
  // --- cabecera y radar (hud.js: marcador, rastreador de movimiento) ---
  int myKills = 0, leadKills = 0;
  bool leadMe = true;
  int timeSec = 600;                     // tiempo de partida restante
  struct Blip { float x = 0, y = 0; bool fire = false, mate = false; };   // x = derecha, y = delante, en metros respecto al jugador
  Blip blips[12];
  int nBlips = 0;
  float radarYaw = 0;
  float time = 0;                        // reloj para animaciones (barrido del radar, parpadeo)
  bool showBoard = false;                // marcador completo (Tab / botón MARCADOR)
  bool showFps = false;
};

/// Carga data/ui/icons.json (UV del atlas) y la textura en el renderizador. Llamar tras Renderer::init (y tras cada pérdida de contexto).
bool hudLoadIcons(Renderer& r);
/// Dibuja el icono `name` ("fire", "aim"...) centrado en (cx, cy) con lado `size` px y color/alfa dados. false si no existe.
bool hudIcon(Renderer& r, const char* name, float cx, float cy, float size, float cr, float cg, float cb, float ca);

/// Escribe texto con sombra (compatibilidad: usa la fuente Chakra Petch; `scale` ~ 1/10 del tamaño en px, `y` = borde superior). Devuelve el ancho dibujado en píxeles. `scale` = píxeles por punto de la fuente.
float hudText(Renderer& r, float x, float y, float scale, const char* s, float cr, float cg, float cb, float ca, bool shadow = true);
float hudTextWidth(const char* s, float scale);
void hudTextCentered(Renderer& r, float cx, float y, float scale, const char* s, float cr, float cg, float cb, float ca);

/// Dibuja solo los controles táctiles, sin partida (editor de controles). `selected` = elemento resaltado (TouchBtn o kTouchJoy; -1 = ninguno).
void drawTouchControls(Renderer& r, const TouchHud& t, int selected);
/// Dibuja crosshair, munición, barras, marcadores, botones táctiles y la mira telescópica. Se llama entre beginFrame y endFrame.
void drawHud(Renderer& r, const HudState& h, const InputState& in);

}  // namespace av
