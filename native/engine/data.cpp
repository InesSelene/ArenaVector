#include "data.h"

#include <cstdio>
#include <cstdlib>

#include <nlohmann/json.hpp>

#include "assets.h"
#include "gltf_loader.h"

namespace av {
using nlohmann::json;

static bool readJson(const std::string& rel, json& j, std::string& err) {
  std::string txt;
  if (!assetReadText(rel, txt)) { err = "no se encuentra " + rel; return false; }
  j = json::parse(txt, nullptr, false);
  if (j.is_discarded()) { err = "JSON inválido: " + rel; return false; }
  return true;
}

/// Color "#rrggbb" (gamma, como Color3.FromHexString de Babylon) o [r,g,b].
static Vec3 color3(const json& j, Vec3 def) {
  if (j.is_array() && j.size() >= 3) return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
  if (j.is_string()) {
    std::string s = j.get<std::string>();
    if (!s.empty() && s[0] == '#') s.erase(0, 1);
    if (s.size() == 6) {
      unsigned v = (unsigned)std::strtoul(s.c_str(), nullptr, 16);
      return {((v >> 16) & 255) / 255.0f, ((v >> 8) & 255) / 255.0f, (v & 255) / 255.0f};
    }
  }
  return def;
}

static Vec3 pos3(const json& a) { return babylonToWorld(a[0].get<float>(), a[1].get<float>(), a[2].get<float>()); }

const WeaponDef* WeaponTable::find(const std::string& key) const {
  for (auto& w : list) if (w.key == key) return &w;
  return nullptr;
}

bool loadWeapons(WeaponTable& out, std::string& err) {
  json j;
  if (!readJson("weapons.json", j, err)) return false;
  try {
    out = WeaponTable{};
    out.version = j.value("version", 0);
    for (auto it = j.at("WEAPONS").begin(); it != j.at("WEAPONS").end(); ++it) {
      const json& w = it.value();
      WeaponDef d;
      d.key = it.key();
      d.name = w.value("name", d.key);
      d.shortName = w.value("short", d.name);
      d.type = w.value("type", "auto");
      d.dmg = w.value("dmg", 0.0f); d.head = w.value("head", 1.0f); d.rate = w.value("rate", 0.1f);
      d.reload = w.value("reload", 1.0f); d.spread = w.value("spread", 0.0f); d.adsSpread = w.value("adsSpread", 0.0f);
      d.adsZoom = w.value("adsZoom", 1.0f); d.range = w.value("range", 100.0f);
      d.mag = w.value("mag", 0); d.reserve = w.value("reserve", 0); d.pellets = w.value("pellets", 1);
      d.color = w.value("col", "#ffffff");
      d.start = w.value("start", false);
      out.list.push_back(std::move(d));
    }
    for (auto& v : j.at("RC_PAT")) out.recoilPattern.push_back(v.get<float>());
    for (auto& v : j.at("START")) out.startKeys.push_back(v.get<std::string>());
  } catch (const std::exception& e) { err = std::string("weapons.json: ") + e.what(); return false; }
  return true;
}

bool loadMapData(const std::string& id, MapData& out, std::string& err) {
  json j;
  if (!readJson("maps/" + id + ".json", j, err)) return false;
  try {
    out = MapData{};
    out.id = j.at("id").get<std::string>();
    out.name = j.value("name", out.id);
    out.desc = j.value("desc", "");
    if (j.contains("size") && j["size"].size() >= 2) { out.sizeX = j["size"][0].get<float>(); out.sizeZ = j["size"][1].get<float>(); }
    const json& e = j.at("ENV");
    MapEnv& env = out.env;
    env.fog = color3(e.at("fog"), env.fog);
    env.density = e.value("density", env.density);
    env.clear = color3(e.at("clear"), env.clear);
    float hi = e.at("hemi").value("i", 1.0f), si = e.at("sun").value("i", 1.0f);
    env.hemiSky = color3(e["hemi"].at("d"), {1, 1, 1}) * hi;
    env.hemiGround = color3(e["hemi"].at("g"), {0.3f, 0.3f, 0.3f}) * hi;
    const json& sd = e["sun"].at("dir");
    env.sunDir = normalize(babylonToWorld(sd[0].get<float>(), sd[1].get<float>(), sd[2].get<float>()));
    env.sunColor = color3(e["sun"].at("d"), {1, 1, 1}) * si;
    for (auto& s : j.at("SPAWNS")) out.spawns.push_back(pos3(s));
    for (auto& p : j.at("PICKS")) out.picks.push_back({p.at("w").get<std::string>(), pos3(p.at("p"))});
    for (auto& p : j.at("PADS")) {
      // Kepler: {p:[x,y,z], v:[x,y,z]}. Otros mapas pueden usar la misma forma.
      if (p.is_object() && p.contains("p") && p.contains("v")) out.pads.push_back({pos3(p["p"]), pos3(p["v"])});
    }
    if (j.contains("navNodes")) for (auto& n : j["navNodes"]) out.navNodes.push_back(pos3(n));
  } catch (const std::exception& ex) { err = "maps/" + id + ".json: " + ex.what(); return false; }
  return true;
}

bool loadMapIds(std::vector<std::string>& out, std::string& err) {
  json j;
  if (!readJson("manifest.json", j, err)) return false;
  try { out.clear(); for (auto& m : j.at("maps")) out.push_back(m.get<std::string>()); } catch (const std::exception& e) { err = e.what(); return false; }
  return true;
}

}  // namespace av
