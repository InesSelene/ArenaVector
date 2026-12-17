// Sonido del juego: los mismos disparadores que client/src/game/Game.js, bots.js y menu.js, sobre el mezclador de engine/audio.*.
// audio() no hace nada si no hay dispositivo (modo mudo, pruebas, capturas), así que aquí no se comprueba nada.
#include <algorithm>
#include <cmath>

#include "game.h"

namespace av {

float Game::volAt(const Vec3& p) const { return std::max(0.0f, 1.0f - length(p - eye()) / 70.0f); }

void Game::boomFx(const Vec3& c, float radius) {
  fx_.boom(c, radius);
  audio().play(Snd::Boom, volAt(c) + 0.15f);
  const float dc = length(c - eye());
  if (dc < radius * 1.6f) audio().ring(std::min(1.0f, 1.2f - dc / (radius * 1.6f)));
}

void Game::shotSound(const WeaponDef& d, float vol, bool supp, bool forceShot) {
  if (d.type == "beam" && !forceShot) { audio().play(Snd::Beam, vol); return; }
  const ShotProf p = shotProf(d, supp || d.supp);
  audio().play(Snd::Shot, vol, &p);
}

namespace {
struct Rl { const char* key; float out, in, rack; };
// Etapas de la recarga (buildReload de viewmodel.js): reload_out, reload_in y reload_rack (esta última solo si el cargador estaba vacío)
const Rl kRl[] = {{"pistol", 0.12f, 0.7f, 0.9f}, {"rifle", 0.3f, 0.77f, 0.93f}, {"smg", 0.3f, 0.75f, 0.9f}, {"carbine", 0.24f, 0.62f, 0.78f},
                  {"rail", 0.3f, 0.75f, 0.88f}, {"launcher", 0.4f, 0.84f, 0.92f}};
}  // namespace

void Game::reloadSounds(float prev, float p) {
  const WeaponDef* d = wpn_.cur().def;
  if (!d || pv_.dead) return;
  if (!(p > 0)) { shellN_ = -1; return; }
  if (d->shells) {  // escopeta: un cartucho cada quinto de 0,86 y bombeo al pasar el 0,9
    if (p < 0.86f) {
      const int i = (int)std::floor(p / 0.86f * 5.0f);
      if (i != shellN_) { shellN_ = i; audio().play(Snd::Shell); }
    } else if (prev < 0.9f && p >= 0.9f) audio().play(Snd::Pump);
    return;
  }
  if (d->hasHeat) {  // arco: ventilación al empezar
    if (prev < 0.05f && p >= 0.05f) audio().play(Snd::Vent);
    return;
  }
  for (const Rl& r : kRl) {
    if (d->key != r.key) continue;
    if (prev < r.out && p >= r.out) audio().play(Snd::ReloadOut);
    if (prev < r.in && p >= r.in) audio().play(Snd::ReloadIn);
    if (!rlPartial_ && prev < r.rack && p >= r.rack) audio().play(Snd::ReloadRack);
    return;
  }
}

void Game::remoteReloadSounds(Bot& b, float prevT) {
  // la web no suena la recarga ajena; aquí se oyen sus dos golpes principales (cargador fuera/dentro) atenuados por distancia
  if (b.nrD <= 0 || b.vit.dead) return;
  const float v = volAt(b.ps.pos) * 0.8f;
  const float p0 = 1.0f - prevT / b.nrD, p1 = 1.0f - b.nrT / b.nrD;
  if (p0 < 0.3f && p1 >= 0.3f) audio().play(Snd::ReloadOut, v);
  if (p0 < 0.75f && p1 >= 0.75f) audio().play(Snd::ReloadIn, v);
}

void Game::uiSound(int id, int kind, bool sel) {
  // ids de menu.cpp (Back 4, ToMenu 51) y menu_custom.cpp (Reset 361, Done 362, ArmReset 460, ArmBack 461)
  if (id == 4 || id == 51 || id == 361 || id == 362 || id == 460 || id == 461) { audio().play(Snd::UiBack); return; }
  if (kind == KTab) { audio().play(Snd::UiTab); return; }
  if (kind == KGhost || kind == KChip || kind == KBtn || kind == KText) { audio().play(sel && kind == KGhost ? Snd::UiOk : Snd::UiTab); return; }
  audio().play(Snd::UiOk);
}

}  // namespace av
