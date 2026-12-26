#include "settings.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace av {

void clampSettings(Settings& s) {
  if (s.quality < 0) s.quality = 0;
  if (s.quality > 3) s.quality = 3;  // Ultra
  if (!(s.sens >= 0.4f)) s.sens = 0.4f;
  if (s.sens > 2.5f) s.sens = 2.5f;
  if (s.vol < 0) s.vol = 0;
  if (s.vol > 100) s.vol = 100;
  if (s.fpsCap != 30 && s.fpsCap != 60) s.fpsCap = 0;
  if (s.map.empty() || s.map.size() > 24) s.map = "kepler";
  if (s.name.empty() || s.name.size() > 14) s.name.resize(s.name.empty() ? 0 : 14);
  if (s.name.empty()) s.name = "Soldado";
  if (s.loP.size() > 16) s.loP.clear();
  if (s.loS.size() > 16) s.loS.clear();
  if (s.hud.size() > 600) s.hud.clear();
  if (s.lastIp.size() > 21) s.lastIp.resize(21);
  for (char& c : s.lastIp) if (!((c >= '0' && c <= '9') || c == '.' || c == ':')) c = '.';
  for (char& c : s.name) if (c == '\n' || c == '\r' || c == '"' || c == '\\') c = '_';
}

bool loadSettings(const std::string& path, Settings& s) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  static char line[2048];
  while (std::fgets(line, sizeof line, f)) {
    char* eq = std::strchr(line, '=');
    if (!eq) continue;
    *eq = 0;
    char* v = eq + 1;
    for (char* p = v; *p; ++p) if (*p == '\n' || *p == '\r') *p = 0;
    if (!std::strcmp(line, "quality")) s.quality = std::atoi(v);
    else if (!std::strcmp(line, "qa")) s.qAuto = std::atoi(v) != 0;
    else if (!std::strcmp(line, "sens")) s.sens = (float)std::atof(v);
    else if (!std::strcmp(line, "vol")) s.vol = std::atoi(v);
    else if (!std::strcmp(line, "fps")) s.fpsCap = std::atoi(v);
    else if (!std::strcmp(line, "map")) s.map = v;
    else if (!std::strcmp(line, "lo")) s.loJson = v;
    else if (!std::strcmp(line, "arm")) s.armJson = v;
    else if (!std::strcmp(line, "wp")) s.loP = v;
    else if (!std::strcmp(line, "ws")) s.loS = v;
    else if (!std::strcmp(line, "name")) s.name = v;
    else if (!std::strcmp(line, "ip")) s.lastIp = v;
    else if (!std::strcmp(line, "hud")) s.hud = v;
  }
  std::fclose(f);
  clampSettings(s);
  return true;
}

bool saveSettings(const std::string& path, const Settings& s) {
  // primero a un archivo aparte: si el teléfono cierra el juego a media escritura no se pierden los ajustes ni la armadura
  const std::string tmp = path + ".tmp";
  std::FILE* f = std::fopen(tmp.c_str(), "wb");
  if (!f) return false;
  std::fprintf(f, "quality=%d\nqa=%d\nsens=%.2f\nvol=%d\nfps=%d\nmap=%s\nname=%s\n", s.quality, s.qAuto ? 1 : 0, (double)s.sens, s.vol, s.fpsCap, s.map.c_str(), s.name.c_str());
  if (!s.loJson.empty()) std::fprintf(f, "lo=%s\n", s.loJson.c_str());
  if (!s.lastIp.empty()) std::fprintf(f, "ip=%s\n", s.lastIp.c_str());
  if (!s.hud.empty()) std::fprintf(f, "hud=%s\n", s.hud.c_str());
  if (!s.armJson.empty()) std::fprintf(f, "arm=%s\n", s.armJson.c_str());
  if (!s.loP.empty()) std::fprintf(f, "wp=%s\n", s.loP.c_str());
  if (!s.loS.empty()) std::fprintf(f, "ws=%s\n", s.loS.c_str());
  const bool ok = std::ferror(f) == 0;
  if (std::fclose(f) != 0 || !ok || std::rename(tmp.c_str(), path.c_str()) != 0) { std::remove(tmp.c_str()); return false; }
  return true;
}

}  // namespace av
