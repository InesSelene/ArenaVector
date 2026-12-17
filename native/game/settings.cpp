#include "settings.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace av {

void clampSettings(Settings& s) {
  if (s.quality < 0) s.quality = 0;
  if (s.quality > 2) s.quality = 2;
  if (!(s.sens >= 0.4f)) s.sens = 0.4f;
  if (s.sens > 2.5f) s.sens = 2.5f;
  if (s.fpsCap != 30 && s.fpsCap != 60) s.fpsCap = 0;
  if (s.map.empty() || s.map.size() > 24) s.map = "kepler";
}

bool loadSettings(const std::string& path, Settings& s) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  char line[96];
  while (std::fgets(line, sizeof line, f)) {
    char* eq = std::strchr(line, '=');
    if (!eq) continue;
    *eq = 0;
    char* v = eq + 1;
    for (char* p = v; *p; ++p) if (*p == '\n' || *p == '\r') *p = 0;
    if (!std::strcmp(line, "quality")) s.quality = std::atoi(v);
    else if (!std::strcmp(line, "sens")) s.sens = (float)std::atof(v);
    else if (!std::strcmp(line, "fps")) s.fpsCap = std::atoi(v);
    else if (!std::strcmp(line, "map")) s.map = v;
  }
  std::fclose(f);
  clampSettings(s);
  return true;
}

bool saveSettings(const std::string& path, const Settings& s) {
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  std::fprintf(f, "quality=%d\nsens=%.2f\nfps=%d\nmap=%s\n", s.quality, (double)s.sens, s.fpsCap, s.map.c_str());
  std::fclose(f);
  return true;
}

}  // namespace av
