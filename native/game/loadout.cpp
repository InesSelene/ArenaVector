#include "loadout.h"

#include <cstdio>
#include <cstdlib>

#include "assets.h"
#include "nlohmann/json.hpp"

namespace av {

bool parseHex(const std::string& s, unsigned& out) {
  if (s.size() != 7 || s[0] != '#') return false;
  char* e = nullptr;
  const unsigned long v = std::strtoul(s.c_str() + 1, &e, 16);
  if (!e || *e) return false;
  out = (unsigned)v;
  return true;
}

std::string hexOf(unsigned c) {
  char b[10];
  std::snprintf(b, sizeof b, "#%06x", c & 0xffffffu);
  return b;
}

bool loadCustomizeData(CustomizeData& out, std::string& err) {
  std::string txt;
  if (!assetReadText("customize.json", txt)) { err = "falta data/customize.json"; return false; }
  const nlohmann::json j = nlohmann::json::parse(txt, nullptr, false);
  if (j.is_discarded() || !j.contains("colors")) { err = "customize.json no válido"; return false; }
  out = CustomizeData{};
  auto pal = [&](const char* k, std::vector<NamedColor>& v) {
    for (const auto& e : j[k]) { NamedColor c; c.name = e[0].get<std::string>(); parseHex(e[1].get<std::string>(), c.rgb); v.push_back(std::move(c)); }
  };
  pal("colors", out.colors); pal("visors", out.visors);
  auto names = [&](const char* k, std::vector<std::string>& v) { v = j[k].get<std::vector<std::string>>(); };
  names("helmets", out.helmets); names("chests", out.chests); names("shoulders", out.shoulders); names("knees", out.knees);
  names("packs", out.packs); names("emblems", out.emblems); names("finishes", out.finishes);
  out.loaded = true;
  out.defaults = loadoutFromJson(out, j["defaults"]);
  return true;
}

void clampLoadout(const CustomizeData& d, Loadout& l) {
  auto cl = [](int& v, size_t n, int def) { if (v < 0 || v >= (int)n) v = def; };
  cl(l.helmet, d.helmets.size(), 0); cl(l.chest, d.chests.size(), 0); cl(l.shoulder, d.shoulders.size(), 0); cl(l.shoulderL, d.shoulders.size(), 0);
  cl(l.knee, d.knees.size(), 0); cl(l.pack, d.packs.size(), 0); cl(l.emblem, d.emblems.size(), 0); cl(l.fin, d.finishes.size(), 1);
}

nlohmann::json loadoutToJson(const Loadout& l) {
  return nlohmann::json{{"c1", hexOf(l.c1)}, {"c2", hexOf(l.c2)}, {"visor", hexOf(l.visor)}, {"ec", hexOf(l.ec)}, {"helmet", l.helmet}, {"chest", l.chest},
                        {"shoulder", l.shoulder}, {"shoulderL", l.shoulderL}, {"knee", l.knee}, {"pack", l.pack}, {"emblem", l.emblem}, {"fin", l.fin}};
}

Loadout loadoutFromJson(const CustomizeData& d, const nlohmann::json& j) {
  Loadout l = d.loaded ? d.defaults : Loadout{};
  if (!j.is_object()) return l;
  auto col = [&](const char* k, unsigned& v) { if (j.contains(k) && j[k].is_string()) { unsigned c; if (parseHex(j[k].get<std::string>(), c)) v = c; } };
  col("c1", l.c1); col("c2", l.c2); col("visor", l.visor);
  l.ec = l.visor; col("ec", l.ec);
  auto num = [&](const char* k, int& v) { if (j.contains(k) && j[k].is_number()) { const double x = j[k].get<double>(); v = x > -1e6 && x < 1e6 ? (int)x : 0; } };
  num("helmet", l.helmet); num("chest", l.chest); num("shoulder", l.shoulder);
  l.shoulderL = l.shoulder; num("shoulderL", l.shoulderL);
  num("knee", l.knee); num("pack", l.pack); num("emblem", l.emblem); num("fin", l.fin);
  if (d.loaded) clampLoadout(d, l);
  return l;
}

}  // namespace av
