// Pantalla MULTIJUGADOR: CREAR PARTIDA (sala de espera del anfitrión), BUSCAR EN MI WI-FI (lista de salas por baliza UDP) y UNIRSE POR IP (teclado numérico).
// Páginas (nMulti_): 0 principal, 1 sala del anfitrión, 2 sala del cliente (esperando), 3 búsqueda, 4 IP, 5 POR INTERNET, 6 código de sala, 7 conectando por Internet.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

#include "game.h"
#include "hud.h"
#include "ui.h"

namespace av {

namespace {
enum Id { OpenMulti = 62, Host = 100, Search, ByIp, Inet = 106, InetHostBtn, InetJoinBtn, BotsDown = 110, BotsUp, Start, SwitchTeam, RoomBase = 120, Connect = 130, Digit = 140, Dot = 150, Del = 151, kBack = 4 };
}

std::string inetPlain(const std::string& s) {  // texto del HUD: mayúsculas sin acentos
  std::string o;
  for (size_t i = 0; i < s.size(); ++i) {
    const unsigned char c = (unsigned char)s[i];
    if (c == 0xC3 && i + 1 < s.size()) {
      const unsigned char d = (unsigned char)s[++i];
      o += (d == 0xA1 || d == 0x81) ? 'A' : (d == 0xA9 || d == 0x89) ? 'E' : (d == 0xAD || d == 0x8D) ? 'I' : (d == 0xB3 || d == 0x93) ? 'O' : (d == 0xBA || d == 0x9A) ? 'U' : (d == 0xB1 || d == 0x91) ? 'N' : '?';
    } else if (c < 0x80) {
      o += (char)std::toupper(c);
    }
  }
  return o;
}

void Game::openMulti(int page, const std::string& ip) {
  screen_ = Screen::Multi;
  nMulti_ = page;
  if (page == 3) netSearch(true);
  if (page == 4) ipText_ = ip.empty() ? set_.lastIp : ip;
}

void Game::layoutMulti() {
  const float W = (float)renderer_.width(), H = (float)renderer_.height(), k = uiDesignH(W, H) / 720.0f, cx = W * 0.5f;
  uiN_ = 0;
  auto add = [&](float x, float y, float w, float h, const char* label, int id, bool sel = false) {
    if (uiN_ >= 48) return;
    UiBtn b{x - w * 0.5f, y - h * 0.5f, w, h, label, id, sel, false, 0};
    b.kind = (id == BotsDown || id == BotsUp || id == SwitchTeam || (id >= Digit && id <= Del && id != 0)) ? KChip : (id == Start || id == Connect || id == kBack || id == 0) ? KGhost : KBtn;
    if (nMulti_ == 0 || nMulti_ == 3) { b.kind = KBtn; }
    ui_[uiN_++] = b;
  };
  const float bw = 480 * k, bh = 64 * k, g = 78 * k, y0 = H * 0.36f;
  static char lbl[8][40];
  switch (nMulti_) {
    case 0:
      add(cx, y0, bw, bh * 1.1f, "CREAR PARTIDA", Host, true);
      add(cx, y0 + g * 1.15f, bw, bh, "BUSCAR EN MI WI-FI", Search);
      add(cx, y0 + g * 2.15f, bw, bh, "UNIRSE POR IP", ByIp);
      add(cx, y0 + g * 3.15f, bw, bh, "POR INTERNET", Inet);
      add(cx, y0 + g * 4.3f, bw * 0.7f, bh, "VOLVER", kBack);
      break;
    case 5:
      add(cx, y0, bw, bh * 1.1f, "CREAR SALA", InetHostBtn, true);
      add(cx, y0 + g * 1.15f, bw, bh, "UNIRSE CON CODIGO", InetJoinBtn);
      add(cx, y0 + g * 2.6f, bw * 0.7f, bh, "VOLVER", kBack);
      break;
    case 7: add(cx, H - 90 * k, 400 * k, bh, "CANCELAR", kBack); break;
    case 1: {
      std::snprintf(lbl[0], sizeof lbl[0], "BOTS: %d", netBotTarget());
      add(cx - 380 * k, H * 0.775f, 70 * k, bh * 0.82f, "-", BotsDown);
      add(cx - 245 * k, H * 0.775f, 190 * k, bh * 0.82f, lbl[0], 0);
      add(cx - 105 * k, H * 0.775f, 70 * k, bh * 0.82f, "+", BotsUp);
      add(cx + 215 * k, H * 0.775f, 400 * k, bh * 0.82f, "CAMBIAR DE EQUIPO", SwitchTeam);
      add(cx - 215 * k, H - 90 * k, 400 * k, bh, "EMPEZAR", Start, true);
      add(cx + 215 * k, H - 90 * k, 400 * k, bh, "CANCELAR", kBack);
      break;
    }
    case 2:
      if (teams_ && !nRoom_.empty()) add(cx, H * 0.775f, 400 * k, bh * 0.82f, "CAMBIAR DE EQUIPO", SwitchTeam);
      add(cx, H - 90 * k, 400 * k, bh, "SALIR", kBack); break;
    case 3: {
      const int n = std::min(netRoomCount(), 6);
      for (int i = 0; i < n; ++i) {
        const NetRoom r = netRoom(i);
        std::snprintf(lbl[i], sizeof lbl[i], "%s  %d/%d", r.name.substr(0, 20).c_str(), r.players, r.max);
        add(cx, y0 + g * (float)i * 0.9f - 20 * k, bw * 1.25f, bh * 0.9f, lbl[i], RoomBase + i);
      }
      add(cx, H - 90 * k, 400 * k, bh, "VOLVER", kBack);
      break;
    }
    case 4:
    case 6: {
      static const char* const keys[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "0", "<"};
      const int ids[12] = {Digit + 1, Digit + 2, Digit + 3, Digit + 4, Digit + 5, Digit + 6, Digit + 7, Digit + 8, Digit + 9, Dot, Digit, Del};
      const float ks = 70 * k, kg = 78 * k, ky = H * 0.40f;
      for (int i = 0; i < 12; ++i) {
        if (nMulti_ == 6 && ids[i] == Dot) continue;  // el código solo lleva dígitos
        add(cx - kg + (float)(i % 3) * kg - 140 * k, ky + (float)(i / 3) * kg, ks, ks, keys[i], ids[i]);
      }
      add(cx + 180 * k, ky + kg * 0.5f, 250 * k, bh, "CONECTAR", Connect, true);
      add(cx + 180 * k, ky + kg * 1.7f, 250 * k, bh, "VOLVER", kBack);
      break;
    }
    default: break;
  }
}

bool Game::multiAction(int id) {
  std::string err;
  if (id == OpenMulti) { screen_ = Screen::Multi; nMulti_ = 0; return true; }
  if (screen_ != Screen::Multi) return false;
  if (id == Host) { netHost(nHostBots_, err); return true; }
  if (id == Search) { if (netSearch(true)) nMulti_ = 3; return true; }
  if (id == Inet) { nMulti_ = 5; return true; }
  if (id == InetHostBtn) {
    if (netHost(nHostBots_, err)) {
      if (!ihost_.start(netPort(), err, set_.name)) { nErr_ = inetPlain(err); nErrT_ = 5; }
    }
    return true;
  }
  if (id == InetJoinBtn) { ipText_.clear(); nMulti_ = 6; return true; }
  if (id == ByIp) { ipText_ = set_.lastIp; nMulti_ = 4; return true; }
  if (id == BotsDown) { nHostBots_ = std::max(0, netBotTarget() - 1); return true; }
  if (id == SwitchTeam) { netSwitchTeam(); return true; }
  if (id == BotsUp) { nHostBots_ = std::min(kMaxBots, netBotTarget() + 1); return true; }
  if (id == Start) { netBegin(); return true; }
  if (id >= RoomBase && id < RoomBase + 6) {
    const NetRoom r = netRoom(id - RoomBase);
    if (!r.ip.empty() && !netJoin(r.ip, r.port, err)) nMulti_ = 3;
    return true;
  }
  if (id == Connect && nMulti_ == 6) {
    if (ipText_.size() != 6) { nErr_ = "EL CODIGO TIENE 6 DIGITOS"; nErrT_ = 4; return true; }
    netLeave();
    if (icli_.start(ipText_, err)) nMulti_ = 7;
    else { nErr_ = inetPlain(err); nErrT_ = 5; }
    return true;
  }
  if (id == Connect) {
    std::string ip = ipText_;
    int port = net::kTcpPort;
    const size_t c = ip.find(':');
    if (c != std::string::npos) { port = std::atoi(ip.c_str() + c + 1); ip.resize(c); }
    set_.lastIp = ipText_;
    applySettings(true);
    if (!netJoin(ip, port, err)) nMulti_ = 4;
    return true;
  }
  if ((id >= Digit && id <= Digit + 9) || id == Dot) {
    if (nMulti_ == 6) { if (id != Dot && ipText_.size() < 6) ipText_ += (char)('0' + (id - Digit)); return true; }
    if (ipText_.size() < 21) ipText_ += id == Dot ? '.' : (char)('0' + (id - Digit));
    return true;
  }
  if (id == Del) { if (!ipText_.empty()) ipText_.pop_back(); return true; }
  return false;
}

/// Sala de espera: los dos equipos con sus seis puestos; los que nadie ocupa serán bots (o quedarán libres).
void Game::drawRoomTeams(float k, float y0) {
  Renderer& r = renderer_;
  const float cx = (float)r.width() * 0.5f, cw = 400 * k, rh = 34 * k, hh = 36 * k;
  int bots = nrole_ == NetRole::Host ? netBotTarget() : 0;
  int cnt[2] = {netHumans(0), netHumans(1)}, bt[2] = {0, 0};
  for (; bots > 0; --bots) { const int t = cnt[0] + bt[0] == cnt[1] + bt[1] ? 1 - pteam_ : (cnt[0] + bt[0] < cnt[1] + bt[1] ? 0 : 1); ++bt[t]; }  // mismo reparto que setupBots
  for (int c = 0; c < (teams_ ? 2 : 1); ++c) {
    const Vec3 tc = teamColor(c);
    const float x = c == 0 ? cx - cw - 15 * k : cx + 15 * k;
    r.hudRect(x, y0, cw, hh + kTeamSize * rh + 6 * k, 0.03f, 0.06f, 0.1f, 0.85f);
    r.hudRect(x, y0, cw, hh, tc.x, tc.y, tc.z, 0.75f);
    hudText(r, x + 14 * k, y0 + 7 * k, 2.4f * k, c == 0 ? "EQUIPO AZUL" : "EQUIPO ROJO", 1, 1, 1, 1);
    float y = y0 + hh + 6 * k;
    int n = 0;
    auto row = [&](const char* s, float cr, float cg, float cb) { if (n++ < kTeamSize) { hudText(r, x + 14 * k, y, 2.2f * k, s, cr, cg, cb, 1); y += rh; } };
    if (pteam_ == c) row(set_.name.c_str(), 0.5f, 0.95f, 1.0f);
    for (const Bot& b : bots_) if (!b.gone && b.remote && b.team == c) row(b.nameBuf, 0.92f, 0.92f, 0.92f);
    for (int i = 0; i < bt[c]; ++i) row("BOT", 0.5f, 0.58f, 0.66f);
    while (n < kTeamSize) row("LIBRE", 0.36f, 0.42f, 0.48f);
  }
}

void Game::drawMulti() {
  Renderer& r = renderer_;
  const float W = (float)r.width(), H = (float)r.height(), k = std::max(1.0f, uiDesignH(W, H) / 720.0f), cx = W * 0.5f;
  char b[96];
  auto line = [&](float y, float sc, const char* s, float cr, float cg, float cb) { hudTextCentered(r, cx, y, sc * k, s, cr, cg, cb, 1.0f); };
  if (nErrT_ > 0 && !nErr_.empty()) line(H * 0.22f, 2.6f, nErr_.c_str(), 1.0f, 0.55f, 0.35f);
  switch (nMulti_) {
    case 0:
      line(H * 0.25f, 2.4f, "PARTIDA EN LA MISMA RED WI-FI O POR INTERNET", 0.75f, 0.85f, 0.95f);
      break;
    case 5:
      line(H * 0.185f, 2.6f, "PARTIDA POR INTERNET", 0.75f, 0.85f, 0.95f);
      line(H * 0.245f, 2.0f, "UNO CREA LA SALA Y COMPARTE EL CODIGO DE 6 DIGITOS", 0.55f, 0.65f, 0.75f);
      break;
    case 6:
    case 7:
      if (nMulti_ == 7) {
        const int dots = (int)(menuT_ * 2.0f) % 4;
        std::snprintf(b, sizeof b, "CONECTANDO%.*s", dots, "...");
        line(H * 0.34f, 3.2f, b, 0.6f, 0.85f, 1.0f);
        line(H * 0.42f, 2.2f, inetPlain(icli_.status()).c_str(), 0.75f, 0.85f, 0.95f);
        break;
      }
      line(H * 0.20f, 2.6f, "ESCRIBE EL CODIGO DE LA SALA", 0.75f, 0.85f, 0.95f);
      {
        const float fw = 520 * k, fh = 70 * k, fy = H * 0.27f;
        r.hudRect(cx - fw * 0.5f, fy, fw, fh, 0.03f, 0.06f, 0.1f, 0.95f);
        r.hudRect(cx - fw * 0.5f, fy + fh - 3 * k, fw, 3 * k, 0.3f, 0.85f, 1.0f, 0.9f);
        std::snprintf(b, sizeof b, "%s%s", ipText_.c_str(), ((int)(menuT_ * 2.0f) & 1) && ipText_.size() < 6 ? "_" : "");
        hudTextCentered(r, cx, fy + fh * 0.5f - 12 * k, 4.0f * k, b, 1, 1, 1, 1);
      }
      break;
    case 1: {
      const std::string ip = net::localIp();
      if (ihost_.state() == net::InetHost::Ready) {
        std::snprintf(b, sizeof b, "CODIGO POR INTERNET: %s", ihost_.code().c_str());
        line(H * 0.145f, 3.4f, b, 1.0f, 0.9f, 0.4f);
      } else if (ihost_.state() == net::InetHost::Working) {
        line(H * 0.145f, 2.6f, "ABRIENDO SALA POR INTERNET...", 0.8f, 0.8f, 0.6f);
      } else if (ihost_.state() == net::InetHost::Failed) {
        line(H * 0.145f, 2.2f, "SIN INTERNET: SOLO WI-FI", 1.0f, 0.55f, 0.35f);
      }
      std::snprintf(b, sizeof b, "SALA: %s", nRoom_.c_str());
      line(H * 0.22f, 2.8f, b, 0.5f, 0.95f, 1.0f);
      std::snprintf(b, sizeof b, "TU IP: %s   PUERTO %d", ip.empty() ? "(sin red)" : ip.c_str(), nhost_.port());
      line(H * 0.28f, 2.4f, b, 0.9f, 0.9f, 0.6f);
      std::snprintf(b, sizeof b, "MAPA: %s   JUGADORES: %d/%d   6 VS 6", nMap_.c_str(), netPlayers(), net::kMaxPlayers);
      line(H * 0.33f, 2.4f, b, 0.75f, 0.85f, 0.95f);
      drawRoomTeams(k, H * 0.385f);
      break;
    }
    case 2:
      std::snprintf(b, sizeof b, "SALA: %s", nRoom_.empty() ? "CONECTANDO..." : nRoom_.c_str());
      line(H * 0.25f, 3.0f, b, 0.5f, 0.95f, 1.0f);
      line(H * 0.32f, 2.4f, nRoom_.empty() ? "ESPERANDO AL ANFITRION" : "ESPERANDO A QUE EL ANFITRION EMPIECE", 0.75f, 0.85f, 0.95f);
      if (!nRoom_.empty()) drawRoomTeams(k, H * 0.385f);
      break;
    case 3:
      line(H * 0.22f, 2.6f, "PARTIDAS ENCONTRADAS EN TU WI-FI", 0.75f, 0.85f, 0.95f);
      if (netRoomCount() == 0) {
        const int dots = (int)(menuT_ * 2.0f) % 4;
        std::snprintf(b, sizeof b, "BUSCANDO%.*s", dots, "...");
        line(H * 0.40f, 3.0f, b, 0.6f, 0.75f, 0.9f);
        line(H * 0.47f, 2.0f, "EL ANFITRION DEBE ESTAR EN LA MISMA RED", 0.55f, 0.65f, 0.75f);
      }
      break;
    case 4: {
      line(H * 0.20f, 2.6f, "ESCRIBE LA IP DEL ANFITRION", 0.75f, 0.85f, 0.95f);
      const float fw = 520 * k, fh = 70 * k, fy = H * 0.27f;
      r.hudRect(cx - fw * 0.5f, fy, fw, fh, 0.03f, 0.06f, 0.1f, 0.95f);
      r.hudRect(cx - fw * 0.5f, fy + fh - 3 * k, fw, 3 * k, 0.3f, 0.85f, 1.0f, 0.9f);
      std::snprintf(b, sizeof b, "%s%s", ipText_.c_str(), ((int)(menuT_ * 2.0f) & 1) ? "_" : "");
      hudTextCentered(r, cx, fy + fh * 0.5f - 12 * k, 4.0f * k, b, 1, 1, 1, 1);
      break;
    }
    default: break;
  }
}

}  // namespace av
