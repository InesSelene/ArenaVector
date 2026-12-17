// Menú principal, selección de mapa, ajustes, pausa y pantalla de resultados. Todo con los cuadrados y la fuente del HUD,
// botones grandes pensados para el dedo. La disposición (layoutUi) se calcula cada fotograma en una tabla fija: sin asignaciones.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

#include "game.h"
#include "hud.h"

namespace av {

namespace {
enum Id {
  Play = 1, PickMap, OpenSettings, Back,
  MapBase = 10, MapRandom = 14,
  QLow = 20, QMid, QHigh, SensDown = 30, SensUp, Fps30 = 40, Fps60, FpsMax,
  Resume = 50, ToMenu, Again,
  OpenCustom = 60, OpenArmory, OpenMulti
};
struct MapEntry { const char* id; const char* label; };
const MapEntry kMaps[4] = {{"kepler", "ESTACION KEPLER"}, {"foundry", "FUNDICION IGNEA"}, {"glacier", "DOMO GLACIAR"}, {"garden", "JARDIN ORBITAL"}};
}  // namespace

void Game::initSettings(const std::string& prefFile, const Settings& defaults) {
  set_ = defaults;
  prefFile_ = prefFile;
  if (!prefFile.empty()) loadSettings(prefFile, set_);
  clampSettings(set_);
  if (set_.name == "Soldado") {  // nombre propio para distinguirse en la red (se guarda: no cambia entre partidas)
    char b[16];
    std::snprintf(b, sizeof b, "Soldado%02d", (int)(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count() % 90) + 10);
    set_.name = b;
    if (!prefFile.empty()) saveSettings(prefFile, set_);
  }
  applySettings(false);
}

void Game::applySettings(bool save) {
  clampSettings(set_);
  renderer_.setQuality(set_.quality == 0 ? Quality::Baja : (set_.quality == 1 ? Quality::Media : Quality::Alta));
  if (save && !prefFile_.empty()) saveSettings(prefFile_, set_);
}

bool Game::handleBack() {
  switch (screen_) {
    case Screen::Playing: screen_ = Screen::Paused; return true;
    case Screen::Paused: screen_ = Screen::Playing; return true;
    case Screen::Settings: screen_ = settingsBack_; applySettings(true); return true;
    case Screen::Maps: screen_ = Screen::Menu; return true;
    case Screen::Results: netLeave(); screen_ = Screen::Menu; return true;
    case Screen::Customize: case Screen::Armory: screen_ = Screen::Menu; return true;
    case Screen::Multi:
      if (nMulti_ != 0) { netLeave(); netSearch(false); nMulti_ = 0; return true; }  // de una subpantalla a la principal de Multijugador
      screen_ = Screen::Menu;
      return true;
    case Screen::Menu: return false;
  }
  return false;
}

bool Game::startMatch() {
  netLeave();
  std::string id = set_.map;
  if (id == "random") {  // al azar según el reloj, distinto del mapa actual
    const long long t = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    int k = (int)(t % 4);
    if (id = kMaps[k].id, id == map_.id) id = kMaps[(k + 1) % 4].id;
  }
  return startMatchOn(id);
}

/// Carga el mapa `id` (y lo sube a la GPU si cambió) sin empezar a jugar.
bool Game::loadMapFor(const std::string& id) {
  const bool change = id != map_.id;
  std::string err;
  if (!loadData(id, err)) { std::fprintf(stderr, "[arena] no se pudo cargar %s: %s\n", id.c_str(), err.c_str()); return false; }
  if (change && glReady_) renderer_.uploadMap(scene_, map_);
  pendingWinner_ = -1; roundOver_ = false;
  if (nrole_ == NetRole::Off) roundT_ = 600;
  return true;
}

bool Game::startMatchOn(const std::string& id) {
  if (!loadMapFor(id)) return false;
  screen_ = Screen::Playing;
  return true;
}

void Game::endMatch(int winner) {
  resWinner_ = winner;
  resN_ = 0;
  for (int i = 0; i < actorCount() && resN_ < kMaxActors; ++i) {
    if (i > 0 && bots_[(size_t)(i - 1)].gone) continue;
    ResultRow& q = res_[resN_++];
    q.name = actorName(i); q.kills = vitalsOf(i).kills; q.deaths = vitalsOf(i).deaths; q.me = i == 0;
  }
  roundOver_ = true; nEndT_ = 8.0f;
  netEnded(winner);
  std::stable_sort(res_, res_ + resN_, [](const ResultRow& a, const ResultRow& b) { return a.kills != b.kills ? a.kills > b.kills : a.deaths < b.deaths; });
  screen_ = Screen::Results;
}

void Game::debugScores() {
  for (size_t i = 0; i < bots_.size(); ++i) { bots_[i].vit.kills = 15 - 2 * (int)i - (int)(i % 2); bots_[i].vit.deaths = 4 + (int)i * 2; }
  pv_.kills = 9; pv_.deaths = 7;
  endMatch(1);
}

void Game::layoutUi() {
  if (screen_ == Screen::Customize || screen_ == Screen::Armory) { layoutCustom(); return; }
  if (screen_ == Screen::Multi) { layoutMulti(); return; }
  const float W = (float)renderer_.width(), H = (float)renderer_.height(), k = std::max(1.0f, H / 720.0f);
  uiN_ = 0;
  auto add = [&](float cx, float cy, float w, float h, const char* label, int id, bool sel = false) {
    if (uiN_ >= 48) return;
    ui_[uiN_++] = UiBtn{cx - w * 0.5f, cy - h * 0.5f, w, h, label, id, sel, false, 0};
  };
  const float bw = 460 * k, bh = 66 * k, gap = 80 * k, cx = W * 0.5f;
  const float y0 = H * 0.5f - 10 * k;
  static char mapLbl[40];
  switch (screen_) {
    case Screen::Menu: {
      const char* ml = set_.map == "random" ? "ALEATORIO" : "";
      for (const MapEntry& m : kMaps) if (set_.map == m.id) ml = m.label;
      std::snprintf(mapLbl, sizeof mapLbl, "MAPA: %s", ml);
      const float hw = (bw - 10 * k) * 0.5f, off = hw * 0.5f + 5 * k, ry = y0 - 40 * k;
      add(cx, ry, bw, bh * 1.15f, "JUGAR", Play, true);
      add(cx - off, ry + gap * 1.15f, hw, bh, "PERSONALIZAR", OpenCustom);
      add(cx + off, ry + gap * 1.15f, hw, bh, "ARMERO", OpenArmory);
      add(cx - off, ry + gap * 2.15f, hw, bh, "MULTIJUGADOR", OpenMulti);
      add(cx + off, ry + gap * 2.15f, hw, bh, "AJUSTES", OpenSettings);
      add(cx, ry + gap * 3.15f, bw, bh, mapLbl, PickMap);
      break;
    }
    case Screen::Maps: {
      const float cw = 380 * k, ch = 62 * k, g = 76 * k;
      for (int i = 0; i < 4; ++i) add(cx + (i % 2 ? 1 : -1) * (cw * 0.55f), y0 - 70 * k + (float)(i / 2) * g, cw, ch, kMaps[i].label, MapBase + i, set_.map == kMaps[i].id);
      add(cx, y0 - 70 * k + 2 * g, cw * 2.1f, ch, "ALEATORIO", MapRandom, set_.map == "random");
      add(cx, y0 - 70 * k + 3.3f * g, bw * 0.7f, ch, "VOLVER", Back);
      break;
    }
    case Screen::Settings: {
      const float sw = 150 * k, sh = 60 * k, rowY = H * 0.5f - 60 * k, g = 112 * k;
      add(cx - sw * 1.1f, rowY, sw, sh, "BAJA", QLow, set_.quality == 0);
      add(cx, rowY, sw, sh, "MEDIA", QMid, set_.quality == 1);
      add(cx + sw * 1.1f, rowY, sw, sh, "ALTA", QHigh, set_.quality == 2);
      add(cx - sw * 1.1f, rowY + g, sw, sh, "-", SensDown);
      add(cx + sw * 1.1f, rowY + g, sw, sh, "+", SensUp);
      add(cx - sw * 1.1f, rowY + 2 * g, sw, sh, "30", Fps30, set_.fpsCap == 30);
      add(cx, rowY + 2 * g, sw, sh, "60", Fps60, set_.fpsCap == 60);
      add(cx + sw * 1.1f, rowY + 2 * g, sw, sh, "MAX", FpsMax, set_.fpsCap == 0);
      add(cx, rowY + 3.1f * g, bw * 0.7f, sh, "VOLVER", Back);
      break;
    }
    case Screen::Paused:
      add(cx, y0 - 40 * k, bw, bh * 1.15f, "REANUDAR", Resume, true);
      add(cx, y0 - 40 * k + gap * 1.2f, bw, bh, "AJUSTES", OpenSettings);
      add(cx, y0 - 40 * k + gap * 2.2f, bw, bh, "SALIR AL MENU", ToMenu);
      break;
    case Screen::Results:
      if (netActive()) { add(cx, H - 90 * k, 400 * k, bh, "SALIR", ToMenu); break; }   // en red la ronda nueva empieza sola
      add(cx - 215 * k, H - 90 * k, 400 * k, bh, "REVANCHA", Again, true);
      add(cx + 215 * k, H - 90 * k, 400 * k, bh, "MENU", ToMenu);
      break;
    default: break;
  }
}

void Game::uiAction(int id) {
  if (customAction(id) || multiAction(id)) return;
  switch (id) {
    case OpenCustom: screen_ = Screen::Customize; break;
    case OpenArmory: screen_ = Screen::Armory; break;
    case Play: case Again: startMatch(); break;
    case PickMap: screen_ = Screen::Maps; break;
    case OpenSettings: settingsBack_ = screen_ == Screen::Paused ? Screen::Paused : Screen::Menu; screen_ = Screen::Settings; break;
    case Back: handleBack(); break;
    case QLow: case QMid: case QHigh: set_.quality = id - QLow; applySettings(true); break;
    case SensDown: set_.sens = std::max(0.4f, std::round((set_.sens - 0.1f) * 10.0f) / 10.0f); applySettings(true); break;
    case SensUp: set_.sens = std::min(2.5f, std::round((set_.sens + 0.1f) * 10.0f) / 10.0f); applySettings(true); break;
    case Fps30: set_.fpsCap = 30; applySettings(true); break;
    case Fps60: set_.fpsCap = 60; applySettings(true); break;
    case FpsMax: set_.fpsCap = 0; applySettings(true); break;
    case Resume: screen_ = Screen::Playing; break;
    case ToMenu: netLeave(); screen_ = Screen::Menu; break;
    default:
      if (id >= MapBase && id < MapBase + 4) { set_.map = kMaps[id - MapBase].id; applySettings(true); screen_ = Screen::Menu; }
      else if (id == MapRandom) { set_.map = "random"; applySettings(true); screen_ = Screen::Menu; }
      break;
  }
}

void Game::drawUi() {
  Renderer& r = renderer_;
  const float W = (float)r.width(), H = (float)r.height(), k = std::max(1.0f, H / 720.0f), cx = W * 0.5f;
  layoutUi();
  const bool results = screen_ == Screen::Results, showcase = screen_ == Screen::Customize || screen_ == Screen::Armory;
  r.hudRect(0, 0, W, H, 0.02f, 0.04f, 0.07f, showcase ? 0.3f : (results ? 0.82f : (screen_ == Screen::Paused ? 0.62f : 0.55f)));
  r.hudRect(0, 0, W, 5 * k, 0.2f, 0.85f, 1.0f, 0.9f);
  r.hudRect(0, H - 5 * k, W, 5 * k, 0.2f, 0.85f, 1.0f, 0.9f);
  if (showcase) drawCustom();
  if (screen_ == Screen::Multi) drawMulti();
  else if (screen_ == Screen::Menu && nErrT_ > 0 && !nErr_.empty()) hudTextCentered(r, cx, H - 60 * k, 2.6f * k, nErr_.c_str(), 1.0f, 0.55f, 0.35f, 1.0f);
  const char* title = "ARENA VECTOR";
  const char* sub = nullptr;
  switch (screen_) {
    case Screen::Maps: title = "ELEGIR MAPA"; break;
    case Screen::Settings: title = "AJUSTES"; break;
    case Screen::Paused: title = "PAUSA"; break;
    case Screen::Menu: sub = "TODOS CONTRA TODOS  -  15 BAJAS PARA GANAR"; break;
    case Screen::Results: title = resWinner_ == 0 ? "VICTORIA" : "FIN DE PARTIDA"; break;
    case Screen::Multi: title = "MULTIJUGADOR"; break;
    default: break;
  }
  const float ty = screen_ == Screen::Menu ? H * 0.17f : H * 0.12f;
  if (showcase) {
  } else if (screen_ == Screen::Menu) {
    const float pulse = 0.85f + 0.15f * std::sin(menuT_ * 2.0f);
    hudTextCentered(r, cx, ty, 9.0f * k, title, 0.3f * pulse, 0.9f * pulse, 1.0f * pulse, 1.0f);
  } else {
    hudTextCentered(r, cx, ty, 6.0f * k, title, results && resWinner_ == 0 ? 0.4f : 0.3f, results && resWinner_ == 0 ? 1.0f : 0.9f, results && resWinner_ == 0 ? 0.5f : 1.0f, 1.0f);
  }
  if (screen_ == Screen::Results && netActive() && nStarted_) {
    char b[40];
    std::snprintf(b, sizeof b, "NUEVA RONDA EN %d", (int)std::ceil(std::max(0.0f, nEndT_)));
    hudTextCentered(r, cx, H - 150 * k, 2.6f * k, b, 0.75f, 0.85f, 0.95f, 0.9f);
  }
  if (sub && !showcase) hudTextCentered(r, cx, ty + 90 * k, 2.4f * k, sub, 0.75f, 0.85f, 0.95f, 0.85f);
  if (results) {
    char b[64];
    if (resWinner_ == 0) std::snprintf(b, sizeof b, "GANAS LA PARTIDA CON %d BAJAS", pv_.kills);
    else std::snprintf(b, sizeof b, "GANA %s CON %d BAJAS", actorName(resWinner_), vitalsOf(resWinner_).kills);
    hudTextCentered(r, cx, ty + 70 * k, 2.8f * k, b, 1.0f, 0.9f, 0.5f, 1.0f);
    const float rw = 640 * k, x0 = cx - rw * 0.5f, rh = 44 * k;
    float y = ty + 130 * k;
    r.hudRect(x0, y - 6 * k, rw, rh * 0.8f, 0.12f, 0.2f, 0.3f, 0.7f);
    hudText(r, x0 + 14 * k, y, 2.4f * k, "#", 0.7f, 0.85f, 1.0f, 1.0f);
    hudText(r, x0 + 70 * k, y, 2.4f * k, "JUGADOR", 0.7f, 0.85f, 1.0f, 1.0f);
    hudText(r, x0 + rw - 250 * k, y, 2.4f * k, "BAJAS", 0.7f, 0.85f, 1.0f, 1.0f);
    hudText(r, x0 + rw - 120 * k, y, 2.4f * k, "MUERTES", 0.7f, 0.85f, 1.0f, 1.0f);
    y += rh;
    for (int i = 0; i < resN_; ++i, y += rh * 0.9f) {
      const ResultRow& q = res_[i];
      if (q.me) r.hudRect(x0, y - 6 * k, rw, rh * 0.8f, 0.2f, 0.55f, 0.8f, 0.35f);
      else if (i == 0) r.hudRect(x0, y - 6 * k, rw, rh * 0.8f, 0.9f, 0.7f, 0.2f, 0.2f);
      const float cr = q.me ? 0.5f : 0.92f, cg = q.me ? 0.9f : 0.92f, cb = q.me ? 1.0f : 0.92f;
      char n[8]; std::snprintf(n, sizeof n, "%d", i + 1);
      hudText(r, x0 + 14 * k, y, 2.6f * k, n, cr, cg, cb, 1.0f);
      hudText(r, x0 + 70 * k, y, 2.6f * k, q.me ? "TU" : q.name, cr, cg, cb, 1.0f);
      std::snprintf(n, sizeof n, "%d", q.kills); hudText(r, x0 + rw - 250 * k, y, 2.6f * k, n, cr, cg, cb, 1.0f);
      std::snprintf(n, sizeof n, "%d", q.deaths); hudText(r, x0 + rw - 120 * k, y, 2.6f * k, n, cr, cg, cb, 1.0f);
    }
  }
  if (screen_ == Screen::Settings) {
    const float sw = 150 * k, rowY = H * 0.5f - 60 * k, g = 112 * k;
    hudTextCentered(r, cx, rowY - 56 * k, 2.6f * k, "CALIDAD", 0.75f, 0.85f, 0.95f, 1.0f);
    char b[24];
    std::snprintf(b, sizeof b, "%.1f", (double)set_.sens);
    hudTextCentered(r, cx, rowY + g - 56 * k, 2.6f * k, "SENSIBILIDAD", 0.75f, 0.85f, 0.95f, 1.0f);
    hudTextCentered(r, cx, rowY + g - 8 * k, 3.4f * k, b, 1.0f, 1.0f, 1.0f, 1.0f);
    hudTextCentered(r, cx, rowY + 2 * g - 56 * k, 2.6f * k, "LIMITE DE FPS", 0.75f, 0.85f, 0.95f, 1.0f);
    (void)sw;
  }
  // botones
  for (int i = 0; i < uiN_; ++i) {
    const UiBtn& b = ui_[i];
    if (b.swatch) {  // muestra de color
      const Vec3 c = rgbOf(b.rgb);
      r.hudRect(b.x, b.y, b.w, b.h, c.x, c.y, c.z, 1.0f);
      const float e = (b.sel ? 5.0f : 2.0f) * k;
      const float ar = b.sel ? 1.0f : 0.3f, ag = b.sel ? 1.0f : 0.6f;
      r.hudRect(b.x - e, b.y - e, b.w + 2 * e, e, ar, ag, 1, 0.9f); r.hudRect(b.x - e, b.y + b.h, b.w + 2 * e, e, ar, ag, 1, 0.9f);
      r.hudRect(b.x - e, b.y, e, b.h, ar, ag, 1, 0.9f); r.hudRect(b.x + b.w, b.y, e, b.h, ar, ag, 1, 0.9f);
      continue;
    }
    const float lr = b.sel ? 0.1f : 0.07f, lg = b.sel ? 0.42f : 0.12f, lb = b.sel ? 0.6f : 0.18f;
    r.hudRect(b.x, b.y, b.w, b.h, lr, lg, lb, 0.92f);
    const float e = 3 * k, ar = b.sel ? 0.35f : 0.3f, ag = b.sel ? 1.0f : 0.6f, ab = 1.0f;
    r.hudRect(b.x, b.y, b.w, e, ar, ag, ab, 0.9f); r.hudRect(b.x, b.y + b.h - e, b.w, e, ar, ag, ab, 0.9f);
    r.hudRect(b.x, b.y, e, b.h, ar, ag, ab, 0.9f); r.hudRect(b.x + b.w - e, b.y, e, b.h, ar, ag, ab, 0.9f);
    float sc = 3.6f * k;
    const float tw = hudTextWidth(b.label, sc);
    if (tw > b.w - 24 * k) sc *= (b.w - 24 * k) / tw;
    hudTextCentered(r, b.x + b.w * 0.5f, b.y + b.h * 0.5f - 4.2f * sc, sc, b.label, 1, 1, 1, 1);
  }
}

}  // namespace av
