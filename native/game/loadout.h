// Personalización del soldado (port de customize.js / soldier.js: sanitizeLoadout): colores, casco, pecho, hombros, rodillas, mochila, emblema y acabado.
// Las paletas y los nombres de pieza vienen de data/customize.json. El mismo objeto viaja por la red ({"lo": {...}} del protocolo LAN) y se guarda en ajustes.
#pragma once
#include <string>
#include <vector>

#include "nlohmann/json_fwd.hpp"
#include "vmath.h"

namespace av {

struct Loadout {
  unsigned c1 = 0x2f6fd6, c2 = 0x4a525c, visor = 0x3fd8f2, ec = 0x3fd8f2;  // 0xRRGGBB
  int helmet = 0, chest = 0, shoulder = 0, shoulderL = 0, knee = 0, pack = 0, emblem = 0, fin = 1;
  bool operator==(const Loadout& o) const {
    return c1 == o.c1 && c2 == o.c2 && visor == o.visor && ec == o.ec && helmet == o.helmet && chest == o.chest && shoulder == o.shoulder && shoulderL == o.shoulderL &&
           knee == o.knee && pack == o.pack && emblem == o.emblem && fin == o.fin;
  }
};

struct NamedColor { std::string name; unsigned rgb = 0; };

struct CustomizeData {
  std::vector<NamedColor> colors, visors;
  std::vector<std::string> helmets, chests, shoulders, knees, packs, emblems, finishes;
  Loadout defaults;
  bool loaded = false;
};

bool loadCustomizeData(CustomizeData& out, std::string& err);
inline Vec3 rgbOf(unsigned c) { return {(float)((c >> 16) & 255) / 255.0f, (float)((c >> 8) & 255) / 255.0f, (float)(c & 255) / 255.0f}; }
/// "#rrggbb" -> 0xRRGGBB (false si no es válido).
bool parseHex(const std::string& s, unsigned& out);
std::string hexOf(unsigned c);

/// Corrige índices fuera de rango (sin tocar los colores).
void clampLoadout(const CustomizeData& d, Loadout& lo);
/// JSON del protocolo: {"c1":"#..","c2":..,"visor":..,"ec":..,"helmet":0,"chest":0,"shoulder":0,"shoulderL":0,"knee":0,"pack":0,"emblem":0,"fin":1}.
nlohmann::json loadoutToJson(const Loadout& lo);
/// Lee un JSON del protocolo con los mismos valores por defecto que sanitizeLoadout de la web.
Loadout loadoutFromJson(const CustomizeData& d, const nlohmann::json& j);
/// Atuendo aleatorio (bots) con el generador dado (uni() en [0,1)).
template <class R>
Loadout randomLoadout(const CustomizeData& d, R& rng) {
  auto pick = [&](size_t n) { return n ? (int)(rng.uni() * (float)n) % (int)n : 0; };
  Loadout l = d.defaults;
  if (!d.colors.empty()) { l.c1 = d.colors[(size_t)pick(d.colors.size())].rgb; l.c2 = d.colors[(size_t)pick(d.colors.size())].rgb; }
  if (!d.visors.empty()) { l.visor = d.visors[(size_t)pick(d.visors.size())].rgb; l.ec = d.visors[(size_t)pick(d.visors.size())].rgb; }
  l.helmet = pick(d.helmets.size()); l.chest = pick(d.chests.size()); l.shoulder = pick(d.shoulders.size()); l.shoulderL = pick(d.shoulders.size());
  l.knee = pick(d.knees.size()); l.pack = pick(d.packs.size()); l.emblem = pick(d.emblems.size()); l.fin = pick(d.finishes.size());
  return l;
}

}  // namespace av
