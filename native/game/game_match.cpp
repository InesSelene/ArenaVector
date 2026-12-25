// Ritmo de la partida: cuenta atrás, protección al reaparecer, asistencias, rachas, quién te eliminó y avisos del marcador.
// El anfitrión decide lo que afecta al juego (protección, asistencias); los avisos se calculan en cada teléfono con lo que ya sabe.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "game.h"

namespace av {

namespace {
constexpr float kAssistDamage = 40.0f, kAssistWindow = 8.0f;   // daño mínimo y s de validez para contar una asistencia
constexpr float kMultiWindow = 4.0f;                           // s entre bajas para encadenarlas
}

void Game::startCountdown(float sec) {
  freezeT_ = sec; lastCount_ = 0; annLead_ = 0; annT_ = 0; medalT_ = 0;
  streak_ = multi_ = 0;
  for (auto& row : dmgBy_) for (DmgBy& d : row) d = DmgBy{};
}

/// Recién aparecido y sin haber disparado: no recibe daño durante `kSpawnShield` s.
bool Game::spawnShielded(int id) const {
  return id >= 0 && id < kMaxActors && time_ - spawnAt_[id] < kSpawnShield && lastShot_[id] < spawnAt_[id];
}

void Game::matchSpawned(int id) {
  if (id < 0 || id >= kMaxActors) return;
  spawnAt_[id] = freezeT_ > 0 || time_ < kickUntil_ ? -99.0f : time_;  // al empezar la ronda no hace falta: nadie está cerca
  for (DmgBy& d : dmgBy_[id]) d = DmgBy{};
  if (id == kPlayerId) { streak_ = multi_ = 0; killerId_ = -1; }
}

void Game::noteDamage(int victim, int attacker, float amt) {
  if (victim < 0 || victim >= kMaxActors || attacker < 0 || attacker >= kMaxActors || victim == attacker) return;
  DmgBy& d = dmgBy_[victim][attacker];
  if (time_ - d.t > kAssistWindow) d.amt = 0;
  d.amt += amt; d.t = time_;
}

/// Reparte las asistencias de una baja y devuelve quiénes la reciben (máscara de combatientes).
unsigned Game::giveAssists(int victim, int attacker) {
  unsigned m = 0;
  if (victim < 0 || victim >= kMaxActors) return 0;
  for (int a = 0; a < actorCount() && a < kMaxActors; ++a) {
    const DmgBy& d = dmgBy_[victim][a];
    if (a == attacker || a == victim || d.amt < kAssistDamage || time_ - d.t > kAssistWindow) continue;
    if (a > 0 && bots_[(size_t)(a - 1)].gone) continue;
    ++vitalsOf(a).assists;
    m |= 1u << a;
  }
  for (DmgBy& d : dmgBy_[victim]) d = DmgBy{};
  return m;
}

void Game::medal(const char* title, const char* sub) {
  std::snprintf(medal_, sizeof medal_, "%s", title);
  std::snprintf(medalSub_, sizeof medalSub_, "%s", sub);
  medalT_ = 1.8f;
}

void Game::announce(const char* text, int tone) {
  std::snprintf(ann_, sizeof ann_, "%s", text);
  annTone_ = tone; annT_ = 2.6f;
}

/// Una baja vista desde este teléfono: lista de bajas, medallas propias y quién te eliminó.
void Game::matchKill(int victim, int attacker, bool head, const char* weapon, bool iAssist) {
  const bool real = attacker >= 0 && attacker < actorCount() && attacker != victim;
  for (int i = 3; i > 0; --i) feed_[i] = feed_[i - 1];
  Feed& f = feed_[0];
  f = Feed{};
  f.t = 5.0f; f.kill = true; f.head = head && real;
  auto nm = [&](char (&o)[20], int a) { std::snprintf(o, sizeof o, "%s", a == kPlayerId ? "T\xC3\x9A" : actorName(a)); };
  nm(f.victim, victim); f.vt = teams_ ? teamOf(victim) : -1;
  if (real) { nm(f.killer, attacker); f.kt = teams_ ? teamOf(attacker) : -1; }
  f.me = attacker == kPlayerId || victim == kPlayerId;
  for (const WeaponDef& d : weapons_.list) if (weapon && d.name == weapon) std::snprintf(f.icon, sizeof f.icon, "w_%s", d.key.c_str());
  if (!f.icon[0]) std::snprintf(f.icon, sizeof f.icon, "%s", weapon && !std::strcmp(weapon, "golpe") ? "melee" : weapon && std::strstr(weapon, "ranada") ? "grenade" : "");

  if (victim == kPlayerId) {
    killerId_ = real ? attacker : -1;
    std::snprintf(killerName_, sizeof killerName_, "%s", real ? actorName(attacker) : "");
    std::snprintf(killerWpn_, sizeof killerWpn_, "%s", real && weapon ? weapon : "");
    streak_ = multi_ = 0;
    return;
  }
  if (attacker == kPlayerId) {
    killT_ = 0.45f; hitHead_ = head;
    audio().play(Snd::Kill);
    ++streak_;
    multi_ = time_ - lastKillT_ < kMultiWindow ? multi_ + 1 : 1;
    lastKillT_ = time_;
    char sub[40];
    std::snprintf(sub, sizeof sub, "%s", f.victim);
    if (multi_ >= 4) medal("BAJA M\xC3\x9ALTIPLE", sub);
    else if (multi_ == 3) medal("TRIPLE BAJA", sub);
    else if (multi_ == 2) medal("DOBLE BAJA", sub);
    else if (streak_ >= 5 && streak_ % 5 == 0) { char t[32]; std::snprintf(t, sizeof t, "RACHA DE %d", streak_); medal(t, sub); }
    else medal(head ? "TIRO A LA CABEZA" : "BAJA", sub);
  } else if (iAssist) medal("ASISTENCIA", f.victim);
}

/// Cuenta atrás y avisos del marcador. Se llama en cada paso fijo.
void Game::stepMatch(float dt) {
  medalT_ = std::max(0.0f, medalT_ - dt); annT_ = std::max(0.0f, annT_ - dt);
  if (freezeT_ > 0) {
    const int n = (int)std::ceil(freezeT_);
    if (n != lastCount_) { lastCount_ = n; audio().play(Snd::UiTab); }
    freezeT_ -= dt;
    if (freezeT_ <= 0) { freezeT_ = 0; audio().play(Snd::UiOk); announce("\xC2\xA1" "A LUCHAR!", 0); annPrevT_ = roundT_; annTop_ = 0; }
    return;
  }
  if (roundOver_ || !teams_ || useDummies_) return;
  const int me = teamScore_[pteam_], they = teamScore_[1 - pteam_], lead = me > they ? 1 : (me < they ? -1 : 0), top = std::max(me, they);
  const int left = kTeamKillLimit - 10;
  if (annPrevT_ > 60.0f && roundT_ <= 60.0f && roundT_ > 50.0f) announce("QUEDA 1 MINUTO", 0);
  else if (annTop_ < left && top >= left && top < kTeamKillLimit) announce(me >= they ? "A TU EQUIPO LE FALTAN 10 BAJAS" : "AL RIVAL LE FALTAN 10 BAJAS", me >= they ? 1 : -1);
  else if (lead != 0 && lead != annLead_ && top >= 5) announce(lead > 0 ? "TU EQUIPO SE PONE POR DELANTE" : "EL RIVAL SE PONE POR DELANTE", lead);
  if (lead != 0 && top >= 5) annLead_ = lead;
  annPrevT_ = roundT_; annTop_ = top;
  if (pv_.dead && killerId_ > 0 && killerId_ < actorCount() && actorAlive(killerId_)) {  // la vista gira hacia quien te eliminó
    const Vec3 d = actorPos(killerId_) + Vec3{0, 1.2f, 0} - eye();
    const float h = std::hypot(d.x, d.z), dy = std::atan2(-d.x, -d.z) - player_.yaw, k = std::min(1.0f, dt * 5.0f);
    if (h > 0.5f) { player_.yaw += std::atan2(std::sin(dy), std::cos(dy)) * k; player_.pitch += (clampf(std::atan2(d.y, h), -1.2f, 1.2f) - player_.pitch) * k; }
  }
}

/// Capturas y pruebas: provoca un momento de la partida.
void Game::debugMoment(const char* kind) {
  if (!std::strcmp(kind, "cuenta")) { startCountdown(kCountdown); return; }
  freezeT_ = 0;
  int mate = -1, foe[3] = {-1, -1, -1};
  for (int a = 1; a < actorCount(); ++a) {
    if (!actorAlive(a)) continue;
    if (friends(kPlayerId, a)) mate = a; else { foe[2] = foe[1]; foe[1] = foe[0]; foe[0] = a; }
  }
  if (mate < 0 || foe[2] < 0) return;
  for (int a = 0; a < kMaxActors; ++a) spawnAt_[a] = -99;
  auto wpn = [&](size_t i) { return weapons_.list[i % weapons_.list.size()].name.c_str(); };
  damageActor(foe[2], 9999, mate, false, actorPos(mate), wpn(5));
  if (!std::strcmp(kind, "protegido")) { spawnAt_[kPlayerId] = time_; return; }
  damageActor(foe[1], 9999, kPlayerId, true, player_.pos, wpn(0));
  if (!std::strcmp(kind, "baja")) { damageActor(mate, 9999, foe[0], false, actorPos(foe[0]), "granada"); lastKillT_ = time_; damageActor(foe[0], 9999, kPlayerId, false, player_.pos, wpn(0)); }
  else damageActor(kPlayerId, 9999, foe[0], true, actorPos(foe[0]), wpn(3));
}

}  // namespace av
