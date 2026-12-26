// Menú principal, selección de mapa, ajustes, pausa y pantalla de resultados. Todo con los cuadrados y la fuente del HUD,
// botones grandes pensados para el dedo. La disposición (layoutUi) se calcula cada fotograma en una tabla fija: sin asignaciones.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

#include "audio.h"
#include "diag.h"
#include "game.h"
#include "hud.h"
#include "menu_touch.h"
#include "ui.h"

namespace av {

namespace {
enum Id {
  Play = 1, PickMap, OpenSettings, Back,
  MapBase = 10, MapRandom = 19,
  QLow = 20, QMid, QHigh, QAuto, QUltra, SensDown = 30, SensUp, VolDown, VolUp, Fps30 = 40, Fps60, FpsMax,
  Resume = 50, ToMenu, Again,
  OpenCustom = 60, OpenArmory, OpenMulti
};
struct MapEntry { const char* id; const char* label; };
constexpr int kMapCount = 5;
const MapEntry kMaps[kMapCount] = {{"kepler", "ESTACIÓN KEPLER"}, {"foundry", "FUNDICIÓN ÍGNEA"}, {"glacier", "DOMO GLACIAR"}, {"garden", "JARDÍN ORBITAL"}, {"zenith", "CIUDADELA CÉNIT"}};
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

void Game::setRecommendedQuality(int q) {
  recQuality_ = q < 0 ? 0 : (q > 3 ? 3 : q);
  if (set_.qAuto && set_.quality != recQuality_) { set_.quality = recQuality_; applySettings(!prefFile_.empty()); }
  else applySettings(false);
  // el render puede haber limitado la calidad (GLES2: solo Baja)
  set_.quality = (int)renderer_.quality();
}

void Game::applySettings(bool save) {
  clampSettings(set_);
  touchCfg_ = touchConfigFromString(set_.hud);
  audio().setVolume((float)set_.vol / 100.0f);
  renderer_.setQuality(qualityFromInt(set_.quality));
  if (save && !prefFile_.empty()) saveSettings(prefFile_, set_);
}

bool Game::handleBack() {
  switch (screen_) {
    case Screen::Playing: screen_ = Screen::Paused; return true;
    case Screen::Paused: screen_ = Screen::Playing; return true;
    case Screen::Settings: screen_ = settingsBack_; applySettings(true); return true;
    case Screen::HudEdit: screen_ = hudBack_; return true;
    case Screen::Maps: screen_ = Screen::Menu; return true;
    case Screen::Results: netLeave(); screen_ = Screen::Menu; return true;
    case Screen::Armory: if (armView_ != 0) { armView_ = 0; return true; } screen_ = Screen::Menu; return true;
    case Screen::Customize: screen_ = Screen::Menu; return true;
    case Screen::Multi:
      if (nMulti_ == 6) { nMulti_ = 5; return true; }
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
    int k = (int)(t % kMapCount);
    if (id = kMaps[k].id, id == map_.id) id = kMaps[(k + 1) % kMapCount].id;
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
  startCountdown(kCountdown);
  screen_ = Screen::Playing;
  return true;
}

void Game::endMatch(int winner) {
  resWinner_ = winner;
  resTeam_ = teamScore_[0] == teamScore_[1] ? -1 : (teamScore_[0] > teamScore_[1] ? 0 : 1);
  resN_ = 0;
  for (int i = 0; i < actorCount() && resN_ < kMaxActors; ++i) {
    if (i > 0 && bots_[(size_t)(i - 1)].gone) continue;
    ResultRow& q = res_[resN_++];
    q.name = actorName(i); q.kills = vitalsOf(i).kills; q.deaths = vitalsOf(i).deaths; q.assists = vitalsOf(i).assists; q.me = i == 0; q.team = teamOf(i);
  }
  roundOver_ = true; nEndT_ = 8.0f;
  netEnded(winner);
  std::stable_sort(res_, res_ + resN_, [](const ResultRow& a, const ResultRow& b) { return a.kills != b.kills ? a.kills > b.kills : a.deaths < b.deaths; });
  screen_ = Screen::Results;
}

void Game::debugScores() {
  for (size_t i = 0; i < bots_.size(); ++i) { bots_[i].vit.kills = std::max(0, 11 - (int)i); bots_[i].vit.deaths = 4 + (int)i * 2; bots_[i].vit.assists = (int)(i * 5 % 7); }
  pv_.kills = 9; pv_.deaths = 7; pv_.assists = 4;
  teamScore_[0] = teamScore_[1] = 0;
  for (int i = 0; i < actorCount(); ++i) teamScore_[teamOf(i)] += vitalsOf(i).kills;
  endMatch(1);
}

/// Resultados por equipos: título, marcador grande y una columna de seis por equipo (la propia a la izquierda).
void Game::drawTeamResults(float k) {
  const float W = (float)renderer_.width(), cx = W * 0.5f;
  char b[64];
  ui::textIn(ui::Semi, 54 * k, 0, W, 62 * k, iWon() ? "VICTORIA" : (resTeam_ < 0 ? "EMPATE" : "DERROTA"), iWon() ? ui::col::warm : ui::col::ink, ui::Center, 10 * k, false);
  const float cw = 520 * k, gap = 24 * k, rh = 48 * k, y0 = 118 * k;
  for (int c = 0; c < 2; ++c) {
    const int team = c == 0 ? pteam_ : 1 - pteam_;
    const Vec3 tc = teamColor(team);
    const ui::Color col{std::min(1.0f, tc.x + 0.12f), std::min(1.0f, tc.y + 0.12f), std::min(1.0f, tc.z + 0.12f), 1};
    const float x = c == 0 ? cx - gap * 0.5f - cw : cx + gap * 0.5f, hh = 84 * k;
    ui::fill(ui::box(x, y0, cw, hh + 34 * k + kTeamSize * rh + 12 * k), ui::col::steelTop, ui::col::steelBot);
    ui::fillH(ui::box(x, y0, cw, hh), ui::alpha(col, 0.75f), ui::alpha(col, 0.25f));
    ui::stroke(ui::box(x, y0, cw, hh + 34 * k + kTeamSize * rh + 12 * k), std::max(1.0f, 1.3f * k), resTeam_ == team ? ui::col::warm : ui::col::line);
    ui::textIn(ui::Semi, 30 * k, x + 20 * k, 300 * k, y0 + hh * 0.5f, team == 0 ? "EQUIPO AZUL" : "EQUIPO ROJO", ui::col::white, ui::Left, 3 * k, true);
    std::snprintf(b, sizeof b, "%d", teamScore_[team]);
    ui::textIn(ui::Bold, 58 * k, x + cw - 170 * k, 150 * k, y0 + hh * 0.5f, b, ui::col::white, ui::Right, 0, false);
    float y = y0 + hh;
    ui::textIn(ui::Reg, 16 * k, x + 20 * k, 200 * k, y + 19 * k, "JUGADOR", ui::col::mut, ui::Left, 2 * k, false);
    ui::textIn(ui::Reg, 16 * k, x + cw - 330 * k, 100 * k, y + 19 * k, "BAJAS", ui::col::mut, ui::Right, 2 * k, false);
    ui::textIn(ui::Reg, 16 * k, x + cw - 225 * k, 100 * k, y + 19 * k, "ASIST.", ui::col::mut, ui::Right, 2 * k, false);
    ui::textIn(ui::Reg, 16 * k, x + cw - 130 * k, 110 * k, y + 19 * k, "MUERTES", ui::col::mut, ui::Right, 2 * k, false);
    y += 34 * k;
    for (int i = 0; i < resN_; ++i) {
      const ResultRow& q = res_[i];
      if (q.team != team) continue;
      if (q.me) ui::fillH(ui::box(x, y, cw, rh - 3 * k), ui::alpha(ui::col::neon, 0.3f), ui::alpha(ui::col::neon, 0.05f));
      const ui::Color tx = q.me ? ui::col::acc : ui::col::ink;
      const float cy = y + (rh - 3 * k) * 0.5f;
      ui::textIn(ui::Semi, 23 * k, x + 20 * k, 200 * k, cy, q.me ? "TÚ" : ui::upper(q.name), tx, ui::Left, 1.5f * k, true);
      std::snprintf(b, sizeof b, "%d", q.kills); ui::textIn(ui::Semi, 23 * k, x + cw - 330 * k, 100 * k, cy, b, tx, ui::Right, 0, false);
      std::snprintf(b, sizeof b, "%d", q.assists); ui::textIn(ui::Semi, 23 * k, x + cw - 225 * k, 100 * k, cy, b, tx, ui::Right, 0, false);
      std::snprintf(b, sizeof b, "%d", q.deaths); ui::textIn(ui::Semi, 23 * k, x + cw - 130 * k, 110 * k, cy, b, tx, ui::Right, 0, false);
      y += rh;
    }
  }
}

void Game::layoutUi() {
  if (screen_ == Screen::Customize || screen_ == Screen::Armory) { layoutCustom(); return; }
  if (screen_ == Screen::Multi) { layoutMulti(); return; }
  if (screen_ == Screen::HudEdit) { layoutHudEdit(); return; }
  const float W = (float)renderer_.width(), H = (float)renderer_.height(), k = uiDesignH(W, H) / 720.0f;
  uiN_ = 0;
  // lista de filas a la izquierda como el menú web: x 115, ancho 665, filas de 79 px
  const float rx = 115 * k, rw = 665 * k, ry = 137 * k, rp = 79 * k, rh = 78 * k;
  auto row = [&](int i, const char* label, int id, bool sel = false, const char* sub = "") {
    if (uiN_ >= 48) return;
    UiBtn b; b.x = rx; b.y = ry + (float)i * rp; b.w = rw; b.h = rh; b.label = label; b.id = id; b.sel = sel; b.kind = KRow; b.sub = sub;
    ui_[uiN_++] = b;
  };
  auto box = [&](float cx, float cy, float w, float h, const char* label, int id, bool sel, int kind) {
    if (uiN_ >= 48) return;
    UiBtn b; b.x = cx - w * 0.5f; b.y = cy - h * 0.5f; b.w = w; b.h = h; b.label = label; b.id = id; b.sel = sel; b.kind = kind;
    ui_[uiN_++] = b;
  };
  static char mapLbl[40];
  switch (screen_) {
    case Screen::Menu: {
      const char* ml = set_.map == "random" ? "ALEATORIO" : "";
      for (const MapEntry& m : kMaps) if (set_.map == m.id) ml = m.label;
      std::snprintf(mapLbl, sizeof mapLbl, "%s", ml);
      row(0, "JUGAR PRÁCTICA", Play, menuSel_ == 0);
      row(1, "MULTIJUGADOR", OpenMulti, menuSel_ == 1);
      row(2, "MAPA", PickMap, menuSel_ == 2, mapLbl);
      // resumen de lo que lleva el jugador junto a cada fila (como el mapa): se ve de un vistazo sin entrar
      static char armLbl[48], wpnLbl[64];
      std::snprintf(armLbl, sizeof armLbl, "%s", (size_t)lo_.helmet < cdata_.helmets.size() ? ui::upper(cdata_.helmets[(size_t)lo_.helmet].c_str()) : "");
      {
        const WeaponDef* w0 = pw_.find(loadoutKey(0));
        const WeaponDef* w1 = pw_.find(loadoutKey(1));
        std::string a0 = w0 ? ui::upper(w0->shortName.c_str()) : "";
        const std::string a1 = w1 ? ui::upper(w1->shortName.c_str()) : "";
        if (!a1.empty()) a0 += (a0.empty() ? "" : " + ") + a1;
        std::snprintf(wpnLbl, sizeof wpnLbl, "%s", a0.c_str());
      }
      row(3, "ARMADURA", OpenCustom, menuSel_ == 3, armLbl);
      row(4, "ARMERO", OpenArmory, menuSel_ == 4, wpnLbl);
      row(5, "AJUSTES", OpenSettings, menuSel_ == 5);
      break;
    }
    case Screen::Maps:
      for (int i = 0; i < kMapCount; ++i) row(i, kMaps[i].label, MapBase + i, set_.map == kMaps[i].id);
      row(kMapCount, "ALEATORIO", MapRandom, set_.map == "random");
      row(kMapCount + 1, "VOLVER", Back);
      break;
    case Screen::Settings: {
      row(0, "CALIDAD", 0); row(1, "SENSIBILIDAD", 0); row(2, "VOLUMEN", 0); row(3, "LÍMITE DE FPS", 0); row(4, "CONTROLES", kOpenHudEdit, false, "MOVER Y AJUSTAR"); row(5, "VOLVER", Back);
      box(rx + 59 * k, ry + 6.0f * rp + 25 * k, 118 * k, 50 * k, "AUTO", QAuto, set_.qAuto, KChip);  // calidad según el equipo
      ui_[0].kind = ui_[1].kind = ui_[2].kind = ui_[3].kind = KText; ui_[0].sub = ui_[1].sub = ui_[2].sub = ui_[3].sub = "l";
      const float cw = 118 * k, ch = 50 * k, g = 8 * k, x0 = rx + rw - 3 * cw - 2 * g - 12 * k;
      for (int r = 0; r < 4; ++r) {
        const float cy = ry + (float)r * rp + rh * 0.5f;
        static char sens[16], vol[16];  // uno por fila: las etiquetas se guardan por puntero
        if (r == 0) {  // cuatro botones en el mismo ancho que los tres de las otras filas
          static const char* qn[4] = {"BAJA", "MEDIA", "ALTA", "ULTRA"};
          static const int qi[4] = {QLow, QMid, QHigh, QUltra};
          const float qw = (3 * cw - g) / 4;
          for (int i = 0; i < 4; ++i) box(x0 + qw * (i + 0.5f) + g * i, cy, qw, ch, qn[i], qi[i], set_.quality == i, KChip);
        }
        else if (r == 1) { std::snprintf(sens, sizeof sens, "%.1f", (double)set_.sens); box(x0 + cw * 0.5f, cy, cw, ch, "−", SensDown, false, KChip); box(x0 + cw * 2.5f + 2 * g, cy, cw, ch, "+", SensUp, false, KChip); box(x0 + cw * 1.5f + g, cy, cw, ch, sens, 0, false, KText); }
        else if (r == 2) { std::snprintf(vol, sizeof vol, "%d", set_.vol); box(x0 + cw * 0.5f, cy, cw, ch, "−", VolDown, false, KChip); box(x0 + cw * 2.5f + 2 * g, cy, cw, ch, "+", VolUp, false, KChip); box(x0 + cw * 1.5f + g, cy, cw, ch, vol, 0, false, KText); }
        else { box(x0 + cw * 0.5f, cy, cw, ch, "30", Fps30, set_.fpsCap == 30, KChip); box(x0 + cw * 1.5f + g, cy, cw, ch, "60", Fps60, set_.fpsCap == 60, KChip); box(x0 + cw * 2.5f + 2 * g, cy, cw, ch, "MAX", FpsMax, set_.fpsCap == 0, KChip); }
      }
      break;
    }
    case Screen::Paused:
      row(0, "REANUDAR", Resume, true); row(1, "CONTROLES", kOpenHudEdit); row(2, "AJUSTES", OpenSettings); row(3, "SALIR AL MENÚ", ToMenu);
      break;
    case Screen::Results:
      if (netActive()) { box(W * 0.5f, H - 60 * k, 320 * k, 56 * k, "SALIR", ToMenu, false, KGhost); break; }   // en red la ronda nueva empieza sola
      box(W * 0.5f - 170 * k, H - 60 * k, 320 * k, 56 * k, "REVANCHA", Again, true, KGhost);
      box(W * 0.5f + 170 * k, H - 60 * k, 320 * k, 56 * k, "MENÚ", ToMenu, false, KGhost);
      break;
    default: break;
  }
}

void Game::uiAction(int id) {
  if (customAction(id) || multiAction(id) || hudEditAction(id)) return;
  switch (id) {
    case OpenCustom: screen_ = Screen::Customize; break;
    case OpenArmory: screen_ = Screen::Armory; armView_ = 0; break;
    case Play: case Again: startMatch(); break;
    case PickMap: screen_ = Screen::Maps; break;
    case OpenSettings: settingsBack_ = screen_ == Screen::Paused ? Screen::Paused : Screen::Menu; screen_ = Screen::Settings; break;
    case Back: handleBack(); break;
    case QUltra: set_.quality = 3; set_.qAuto = false; applySettings(true); break;
    case QLow: case QMid: case QHigh: set_.quality = id - QLow; set_.qAuto = false; applySettings(true); break;
    case QAuto: set_.qAuto = true; if (recQuality_ >= 0) set_.quality = recQuality_; applySettings(true); break;
    case SensDown: set_.sens = std::max(0.4f, std::round((set_.sens - 0.1f) * 10.0f) / 10.0f); applySettings(true); break;
    case SensUp: set_.sens = std::min(2.5f, std::round((set_.sens + 0.1f) * 10.0f) / 10.0f); applySettings(true); break;
    case VolDown: set_.vol = std::max(0, (set_.vol - 1) / 10 * 10); applySettings(true); break;
    case VolUp: set_.vol = std::min(100, set_.vol / 10 * 10 + 10); applySettings(true); break;
    case Fps30: set_.fpsCap = 30; applySettings(true); break;
    case Fps60: set_.fpsCap = 60; applySettings(true); break;
    case FpsMax: set_.fpsCap = 0; applySettings(true); break;
    case Resume: screen_ = Screen::Playing; break;
    case ToMenu: netLeave(); screen_ = Screen::Menu; break;
    default:
      if (id >= MapBase && id < MapBase + kMapCount) { set_.map = kMaps[id - MapBase].id; applySettings(true); screen_ = Screen::Menu; }
      else if (id == MapRandom) { set_.map = "random"; applySettings(true); screen_ = Screen::Menu; }
      break;
  }
}

namespace {
using namespace ui;
/// Pinta un botón según su tipo (estilo de la web: filas del menú, cajas de opciones, pestañas, tarjetas del Armero).
void paintBtn(const Game::UiBtn& b, float k, float s, float an, float flash) {
  const Color sel = alpha(col::white, 0.2f);
  switch (b.kind) {
    case Game::KRow: {
      // `an` (0..1) = barra de selección con la transición de color de .12 s del CSS; `flash` = destello al pulsar
      const float a = std::max(an, 0.0f);
      if (a > 0.01f || flash > 0.01f) fillH(box(b.x, b.y, b.w, b.h), alpha(col::white, 0.27f * a + 0.2f * flash), alpha(col::white, 0.06f * a + 0.05f * flash));
      const float cy = b.y + b.h * 0.5f;
      textIn(a > 0.5f ? Semi : Reg, 25 * k, b.x + 22 * k, b.w * 0.6f, cy, b.label, mix(ui::hex(0xaebdc8), col::ink, a), Left, 5.2f * k, false);
      if (b.sub[0]) textIn(Reg, 25 * k, b.x + 326 * k, b.w - 340 * k, cy, b.sub, col::ink, Left, 3.5f * k, true);
      if (a > 0.01f) textIn(Bold, 26 * k, b.x + b.w - 70 * k - (1 - a) * 10 * k, 50 * k, cy, "›", alpha(col::ink, a), Right, 0, false);
      break;
    }
    case Game::KText:
      if (b.sel) fillH(box(b.x, b.y, b.w, b.h), alpha(col::white, 0.3f), alpha(col::white, 0.04f));
      textIn(Semi, 23 * k, b.x + (b.sub[0] == 'l' ? 22 * k : 0), b.w, b.y + b.h * 0.5f, b.label, b.sel ? col::ink : alpha(col::dim, 0.92f), b.sub[0] == 'l' ? Left : Center, 5 * k, false);
      break;
    case Game::KBtn: case Game::KChip: {
      const float f = b.kind == Game::KChip ? 0.75f : 1.0f;
      fill(box(b.x, b.y, b.w, b.h), alpha(col::white, b.sel ? 0.2f : 0.06f));
      stroke(box(b.x, b.y, b.w, b.h), std::max(1.0f, 1.3f * k), b.sel ? alpha(col::ink, 0.8f) : alpha(col::line, 0.9f));
      if (b.icon[0] == 'e' && b.icon[1] == 'm') {  // casilla de emblema (Personalizar): dibujo en el color del emblema y el nombre debajo
        const Vec3 ec = rgbOf(b.rgb);
        iconCentered(b.icon, b.x + b.w * 0.5f, b.y + b.h * 0.42f, 44 * k, Color{ec.x, ec.y, ec.z, 1});
        textIn(b.sel ? Semi : Reg, 13 * k, b.x + 2 * k, b.w - 4 * k, b.y + b.h - 13 * k, b.label, b.sel ? col::ink : alpha(col::dim, 0.95f), Center, 1.2f * k, true);
        break;
      }
      textIn(b.sel ? Semi : Reg, 22 * k * f, b.x + 6 * k, b.w - 12 * k, b.y + b.h * 0.5f, b.label, b.sel ? col::ink : alpha(col::dim, 0.95f), Center, 3.2f * k * f, true);
      break;
    }
    case Game::KGhost: {
      fill(box(b.x, b.y, b.w, b.h), b.sel ? alpha(col::white, 0.16f) : alpha(col::dark, 0.55f));
      stroke(box(b.x, b.y, b.w, b.h), std::max(1.0f, 1.3f * k), b.sel ? alpha(col::ink, 0.7f) : alpha(col::white, 0.22f));
      textIn(Semi, (b.h > 40 * s ? 22.0f * k : 9.5f * s), b.x + 4 * s, b.w - 8 * s, b.y + b.h * 0.5f, b.label, b.sel ? col::ink : col::mut, Center, (b.h > 40 * s ? 4.0f * k : 1.6f * s), true);
      break;
    }
    case Game::KTab: {
      if (b.icon[0] == 's') {  // ranura del Armero: caja con texto naranja; activa = papel claro
        fill(box(b.x, b.y, b.w, b.h), b.sel ? col::paper : alpha(col::dark, 0.7f));
        stroke(box(b.x, b.y, b.w, b.h), std::max(1.0f, 0.7f * s), alpha(col::white, 0.16f));
        textIn(Semi, 9.2f * s, b.x, b.w, b.y + b.h * 0.5f, b.label, b.sel ? col::dark : col::hl, Center, 1.4f * s, true);
      } else {
        if (b.sel) { fillH(box(b.x, b.y, b.w, b.h), alpha(col::white, 0.3f), alpha(col::white, 0.04f)); fill(box(b.x, b.y + b.h - 3 * k, b.w, 3 * k), alpha(col::ink, 0.9f)); }
        textIn(b.sel ? Semi : Reg, 19 * k, b.x, b.w, b.y + b.h * 0.5f - 1.5f * k, b.label, b.sel ? col::ink : alpha(col::dim, 0.9f), Center, 3.4f * k, true);
      }
      break;
    }
    case Game::KSwatch: {
      const Vec3 c = rgbOf(b.rgb);
      fill(box(b.x, b.y, b.w, b.h), Color{c.x, c.y, c.z, 1});
      stroke(box(b.x - 3 * k, b.y - 3 * k, b.w + 6 * k, b.h + 6 * k), b.sel ? 3 * k : 1.3f * k, b.sel ? col::ink : alpha(col::line, 1.2f));
      break;
    }
    case Game::KWeapon: {
      fill(box(b.x, b.y, b.w, b.h), b.sel ? col::paper : alpha(col::dark, 0.62f));
      if (b.sel) fill(box(b.x, b.y, 2.6f * s, b.h), col::hl);
      icon(b.icon, b.x + 11 * s, b.y + b.h * 0.2f, 40 * s, b.h * 0.6f, b.sel ? col::dark : alpha(col::ink2, 0.95f));
      textIn(Semi, 12 * s, b.x + 66 * s, b.w - 70 * s, b.y + b.h * 0.5f, b.label, b.sel ? col::dark : col::ink2, Left, 2.1f * s, true);
      break;
    }
    case Game::KOpt: {
      fill(box(b.x, b.y, b.w, b.h), alpha(col::white, b.sel ? 0.14f : 0.085f));
      if (b.sel) fill(box(b.x, b.y, 2.4f * s, b.h), col::hl);
      const bool two = b.h >= 25 * s;  // con poco alto solo cabe el nombre (la descripción se solapaba con él)
      const float u = std::min(1.0f, b.h / 35.0f);
      textIn(Semi, 9.0f * u * s, b.x + 11 * s, b.w - 16 * s, b.y + b.h * (two ? 0.33f : 0.5f), b.label, col::ink2, Left, 1.5f * s * u, true);
      if (two) textIn(Reg, 7.4f * u * s, b.x + 11 * s, b.w - 16 * s, b.y + b.h * 0.74f, b.sub, col::mut, Left, 0, true);
      break;
    }
    default: break;
  }
  (void)sel;
}
}  // namespace

void Game::drawUi() {
  Renderer& r = renderer_;
  const float W = (float)r.width(), H = (float)r.height(), k = uiDesignH(W, H) / 720.0f, s = uiDesignH(W, H) / 400.0f, cx = W * 0.5f;
  layoutUi();
  ui::begin(r);
  const bool results = screen_ == Screen::Results, showcase = screen_ == Screen::Customize || screen_ == Screen::Armory;
  // transición de pantalla: el velo y el contenido entran en 0,25 s (como `#ui::before{transition:opacity .25s}`) y el contenido se desliza un poco
  if (screen_ != lastScr_) { lastScr_ = screen_; scrT0_ = menuT_; }
  const float dtU = std::max(0.0f, std::min(0.1f, menuT_ - lastDrawT_));
  lastDrawT_ = menuT_;
  if (screen_ == Screen::HudEdit) { drawHudEdit(); return; }
  const float tt = std::max(0.0f, std::min(1.0f, (menuT_ - scrT0_) / 0.25f)), fade = tt * tt * (3.0f - 2.0f * tt);
  if (screen_ == Screen::Customize) {  // body[data-screen=customize] #ui::before: el mismo velo, girado (el panel está a la derecha)
    ui::setAlpha(fade);
    struct St { float p; unsigned c; float a; };
    const St st[4] = {{0.0f, 0x071019, 0.93f}, {0.34f, 0x0a1824, 0.70f}, {0.66f, 0x0c1e2c, 0.20f}, {1.0f, 0x0c1e2c, 0.04f}};
    for (int i = 0; i < 3; ++i) {
      const float x0 = std::round(W * (1.0f - st[i + 1].p)), x1 = std::round(W * (1.0f - st[i].p));
      ui::fillH(ui::box(x0, 0, x1 - x0, H), ui::hex(st[i + 1].c, st[i + 1].a), ui::hex(st[i].c, st[i].a));
    }
    ui::rect(0, 0, W, H, ui::hex(0x0e2232, 0.28f));
    const float vx = W * 0.16f, vy = H * 0.24f;
    const ui::Color d = ui::hex(0x02060a, 0.5f), z = ui::hex(0x02060a, 0);
    ui::rectV(0, 0, W, vy, d, z); ui::rectV(0, H - vy, W, vy, z, d);
    ui::fillH(ui::box(0, 0, vx, H), d, z); ui::fillH(ui::box(W - vx, 0, vx, H), z, d);
  }
  if (!showcase) {
    ui::setAlpha(fade);
    if (menuOrbit()) {
      // #ui::before de style.css: degradado frío de izquierda a derecha, capa azul acero y viñeta
      struct St { float p; unsigned c; float a; };
      const St st[4] = {{0.0f, 0x071019, 0.93f}, {0.32f, 0x0a1824, 0.74f}, {0.62f, 0x0c1e2c, 0.26f}, {1.0f, 0x0c1e2c, 0.06f}};
      for (int i = 0; i < 3; ++i) ui::fillH(ui::box(std::round(W * st[i].p), 0, std::round(W * st[i + 1].p) - std::round(W * st[i].p), H),  // bordes en píxel entero y sin solape (antes salían dos líneas verticales)
                                                  ui::hex(st[i].c, st[i].a), ui::hex(st[i + 1].c, st[i + 1].a));
      ui::rect(0, 0, W, H, ui::hex(0x0e2232, 0.28f));
      const float vx = W * 0.16f, vy = H * 0.24f;
      const ui::Color d = ui::hex(0x02060a, 0.5f), z = ui::hex(0x02060a, 0);
      ui::rectV(0, 0, W, vy, d, z); ui::rectV(0, H - vy, W, vy, z, d);
      ui::fillH(ui::box(0, 0, vx, H), d, z); ui::fillH(ui::box(W - vx, 0, vx, H), z, d);
      const float vp = 34 * s, vlen = ui::textWidth(ui::Semi, vp, "MENÚ PRINCIPAL", 0.14f * vp);
      ui::textUp(ui::Semi, vp, 10 * s + vp * 0.84f, H * 0.5f + vlen * 0.5f, "MENÚ PRINCIPAL", ui::hex(0xbed4e2, 0.13f), 0.14f * vp);
    } else {
      // velo oscuro a la izquierda (listas) o total (resultados / pausa)
      const float a = results ? 0.84f : (screen_ == Screen::Paused ? 0.7f : 0.62f);
      ui::fillH(ui::box(0, 0, W, H), ui::alpha(ui::hex(0x070b10), a), ui::alpha(ui::hex(0x070b10), results ? a : 0.12f));
      ui::rectV(0, 0, W, 70 * k, ui::hex(0x04070b, 0.55f), ui::hex(0x04070b, 0));
    }
  }
  ui::setAlpha(fade); ui::setOffset(-(1.0f - fade) * 22 * k, 0);
  if (screen_ == Screen::Multi) drawMulti();
  const char* title = "MENÚ PRINCIPAL";
  switch (screen_) {
    case Screen::Maps: title = "MAPA"; break;
    case Screen::Settings: title = "AJUSTES"; break;
    case Screen::Paused: title = "PAUSA"; break;
    case Screen::Results: title = iWon() ? "VICTORIA" : (!teams_ ? "FIN DE PARTIDA" : (resTeam_ < 0 ? "EMPATE" : "DERROTA")); break;
    case Screen::Multi: title = "MULTIJUGADOR"; break;
    default: break;
  }
  if (!showcase) {
    if (!results) {
      const float hx = 115 * k, hy = 90 * k;
      const float d = 17 * k, dx = hx + 21 * k;
      const float pts[8] = {dx, hy - d, dx + d, hy, dx, hy + d, dx - d, hy};
      ui::poly(pts, 4, ui::alpha(ui::col::ink, 0.0f));
      ui::line(pts[0], pts[1], pts[2], pts[3], 2.2f * k, ui::col::ink); ui::line(pts[2], pts[3], pts[4], pts[5], 2.2f * k, ui::col::ink);
      ui::line(pts[4], pts[5], pts[6], pts[7], 2.2f * k, ui::col::ink); ui::line(pts[6], pts[7], pts[0], pts[1], 2.2f * k, ui::col::ink);
      ui::disc(dx, hy, 4.5f * k, ui::col::ink, ui::col::ink);
      ui::textIn(ui::Semi, 36 * k, hx + 58 * k, 600 * k, hy, ui::upper(title), ui::col::ink, ui::Left, 6.5f * k, false);
      ui::rect(hx, 121 * k, 665 * k, std::max(1.0f, 1.5f * k), ui::alpha(ui::col::ink, 0.34f));
    }
  }
  if (screen_ == Screen::Menu) {
    // placa del jugador (arriba a la derecha)
    const float px = W - 523 * k - 22 * k, py = 15 * k, pw = 511 * k, ph = 85 * k;
    ui::fill(ui::box(px, py, pw, ph), ui::col::steelTop, ui::col::steelBot);
    ui::stroke(ui::box(px, py, pw, ph), std::max(1.0f, 1.3f * k), ui::col::line);
    {  // emblema del jugador (menu.js drawCard): fondo del color 1, recuadro oscuro al 45 % y el emblema en su color
      const ui::Color c1 = ui::hex(lo_.c1), ec = ui::hex(lo_.ec);
      char en[12];
      std::snprintf(en, sizeof en, "emb_%d", lo_.emblem);
      ui::fill(ui::box(px + 12 * k, py + 12 * k, 62 * k, 62 * k), c1);
      ui::fill(ui::box(px + 12 * k + 62 * k * 0.07f, py + 12 * k + 62 * k * 0.07f, 62 * k * 0.86f, 62 * k * 0.86f), ui::Color{0, 0, 0, 0.45f});
      ui::stroke(ui::box(px + 12 * k, py + 12 * k, 62 * k, 62 * k), 2 * k, ui::hex(0x5a8ad8));
      ui::iconCentered(en, px + 43 * k, py + 43 * k, 62 * k, ec);
    }
    const float nw = ui::textWidth(ui::Semi, 30 * k, set_.name.c_str(), 1 * k);
    ui::textIn(ui::Semi, 30 * k, px + 92 * k, 300 * k, py + 28 * k, set_.name.c_str(), ui::col::ink, ui::Left, 1 * k, true);
    ui::textIn(ui::Reg, 22 * k, px + 92 * k + std::min(nw, 300 * k) + 12 * k, 120 * k, py + 28 * k, "- SOLD", ui::col::dim, ui::Left, 2.5f * k, true);
    ui::textIn(ui::Reg, 20 * k, px + 92 * k, 300 * k, py + 62 * k, "SOLDADO  |  NIVEL 1", ui::col::dim, ui::Left, 3 * k, true);
    ui::textIn(ui::Semi, 28 * k, px + pw - 190 * k, 150 * k, py + 28 * k, "0", ui::col::ink, ui::Right, 0, false);
    ui::textIn(ui::Reg, 17 * k, px + pw - 36 * k, 30 * k, py + 33 * k, "cR", ui::col::dim, ui::Left, 0, false);
    {  // la línea de ayuda describe la fila elegida
      static const char* const kHelp[6] = {"6 contra 6 con bots en el mapa elegido.", "Partidas por Wi-Fi o por internet con otros jugadores.", "Elige dónde se juega (o uno al azar).",
                                           "Casco, pecho, hombreras, emblema, colores y acabado.", "Armas principal y secundaria, miras y accesorios.", "Calidad gráfica, sensibilidad, volumen y FPS."};
      ui::textIn(ui::Reg, 20 * k, 137 * k, 640 * k, 632 * k, kHelp[std::max(0, std::min(5, menuSel_))], ui::col::dim, ui::Left, 0, true);
    }
    if (nErrT_ > 0 && !nErr_.empty()) ui::textIn(ui::Reg, 20 * k, 137 * k, 640 * k, 670 * k, ui::upper(nErr_.c_str()), ui::col::warm, ui::Left, 1 * k, true);
  }
  if (screen_ == Screen::Paused) ui::textIn(ui::Reg, 20 * k, 137 * k, 640 * k, 490 * k, "Partida en pausa.", ui::col::dim, ui::Left, 0, true);
  if (screen_ == Screen::Results && netActive() && nStarted_) {
    char b[40];
    std::snprintf(b, sizeof b, "NUEVA RONDA EN %d", (int)std::ceil(std::max(0.0f, nEndT_)));
    ui::textIn(ui::Reg, 22 * k, 0, W, H - 120 * k, b, ui::col::dim, ui::Center, 3 * k, true);
  }
  if (results && teams_) drawTeamResults(k);
  if (results && !teams_) {
    char b[64];
    ui::textIn(ui::Semi, 54 * k, 0, W, 70 * k, ui::upper(title), iWon() ? ui::col::warm : ui::col::ink, ui::Center, 10 * k, false);
    if (resWinner_ == 0) std::snprintf(b, sizeof b, "GANAS LA PARTIDA CON %d BAJAS", pv_.kills);
    else std::snprintf(b, sizeof b, "GANA %s CON %d BAJAS", actorName(resWinner_), vitalsOf(resWinner_).kills);
    ui::textIn(ui::Reg, 24 * k, 0, W, 122 * k, ui::upper(b), ui::col::dim, ui::Center, 4 * k, true);
    const float rw = 700 * k, x0 = cx - rw * 0.5f, rh = 40 * k;
    float y = 160 * k;
    ui::fill(ui::box(x0 - 14 * k, y - 8 * k, rw + 28 * k, (float)(resN_ + 1) * rh + 26 * k), ui::col::steelTop, ui::col::steelBot);
    ui::stroke(ui::box(x0 - 14 * k, y - 8 * k, rw + 28 * k, (float)(resN_ + 1) * rh + 26 * k), std::max(1.0f, 1.3f * k), ui::col::line);
    const float cyh = y + rh * 0.5f;
    ui::textIn(ui::Reg, 17 * k, x0 + 14 * k, 60 * k, cyh, "#", ui::col::mut, ui::Left, 2 * k, false);
    ui::textIn(ui::Reg, 17 * k, x0 + 70 * k, 300 * k, cyh, "JUGADOR", ui::col::mut, ui::Left, 3 * k, false);
    ui::textIn(ui::Reg, 17 * k, x0 + rw - 260 * k, 120 * k, cyh, "BAJAS", ui::col::mut, ui::Right, 3 * k, false);
    ui::textIn(ui::Reg, 17 * k, x0 + rw - 130 * k, 120 * k, cyh, "MUERTES", ui::col::mut, ui::Right, 3 * k, false);
    ui::rect(x0, y + rh, rw, std::max(1.0f, k), ui::col::ln);
    y += rh + 6 * k;
    for (int i = 0; i < resN_; ++i, y += rh) {
      const ResultRow& q = res_[i];
      if (q.me) ui::fillH(ui::box(x0, y, rw, rh - 3 * k), ui::alpha(ui::col::neon, 0.28f), ui::alpha(ui::col::neon, 0.04f));
      else if (i == 0) ui::fillH(ui::box(x0, y, rw, rh - 3 * k), ui::alpha(ui::col::warm, 0.22f), ui::alpha(ui::col::warm, 0.03f));
      const ui::Color c = q.me ? ui::col::acc : ui::col::ink;
      const float cy = y + (rh - 3 * k) * 0.5f;
      char n[8]; std::snprintf(n, sizeof n, "%d", i + 1);
      ui::textIn(ui::Semi, 22 * k, x0 + 14 * k, 50 * k, cy, n, c, ui::Left, 0, false);
      ui::textIn(ui::Semi, 22 * k, x0 + 70 * k, 330 * k, cy, q.me ? "TÚ" : ui::upper(q.name), c, ui::Left, 2 * k, true);
      std::snprintf(n, sizeof n, "%d", q.kills); ui::textIn(ui::Semi, 22 * k, x0 + rw - 260 * k, 120 * k, cy, n, c, ui::Right, 0, false);
      std::snprintf(n, sizeof n, "%d", q.deaths); ui::textIn(ui::Semi, 22 * k, x0 + rw - 130 * k, 120 * k, cy, n, c, ui::Right, 0, false);
    }
  }
  if (screen_ == Screen::Settings) {
    // datos del equipo bajo la lista (para que los testers puedan mandar una captura): teléfono, chip, RAM, Android, GPU y API
    const float tx = 115 * k + 130 * k, ty = 137 * k + 6.0f * 79 * k + 12 * k;
    static char ql[96];
    std::snprintf(ql, sizeof ql, "CALIDAD %s%s", set_.qAuto ? "AUTOMÁTICA" : "MANUAL",
                  recQuality_ >= 0 ? (recQuality_ == 0 ? "  |  RECOMENDADA BAJA" : (recQuality_ == 1 ? "  |  RECOMENDADA MEDIA" : (recQuality_ == 2 ? "  |  RECOMENDADA ALTA" : "  |  RECOMENDADA ULTRA"))) : "");
    ui::textIn(ui::Semi, 15 * k, tx, 560 * k, ty, ql, ui::col::acc, ui::Left, 1 * k, true);
    const std::string info = diagSummary();
    const size_t nl = info.find('\n');
    ui::textIn(ui::Reg, 13 * k, tx, 560 * k, ty + 19 * k, info.substr(0, nl).c_str(), ui::col::dim, ui::Left, 0, true);
    if (nl != std::string::npos) ui::textIn(ui::Reg, 13 * k, tx, 560 * k, ty + 36 * k, info.substr(nl + 1).c_str(), ui::col::dim, ui::Left, 0, true);
  }
  if (showcase) drawCustom();
  int ri = 0;
  for (int i = 0; i < uiN_; ++i) {
    const UiBtn& b = ui_[i];
    float an = b.sel ? 1.0f : 0.0f, fl = 0;
    if (b.kind == KRow && ri < 8) {
      rowAnim_[ri] += ((b.sel ? 1.0f : 0.0f) - rowAnim_[ri]) * std::min(1.0f, dtU / 0.12f);
      an = rowAnim_[ri++];
    }
    if (b.id == pressId_ && menuT_ - pressT_ < 0.18f) fl = 1.0f - (menuT_ - pressT_) / 0.18f;
    paintBtn(b, k, s, an, fl);
  }
  ui::unclip();
  ui::setAlpha(1); ui::setOffset(0, 0);
}

}  // namespace av
