#include "data.h"

#include <cstdio>
#include <algorithm>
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

Vec3 WeaponDef::rgb() const { return color3(json(color), {1, 1, 1}); }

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
      if (w.contains("snd")) {
        const json& sn = w["snd"];
        d.sndSfx = sn.value("sfx", ""); d.sndDur = sn.value("dur", 0.13f); d.sndVol = sn.value("vol", 0.2f);
        d.sndThump = sn.value("thump", 0) != 0; d.sndWave = sn.value("wave", "square");
        if (sn.contains("f") && sn["f"].is_array() && sn["f"].size() >= 2) { d.sndF0 = sn["f"][0].get<float>(); d.sndF1 = sn["f"][1].get<float>(); }
      }
      d.burst = w.value("burst", 1); d.burstGap = w.value("burstGap", 0.055f); d.charge = w.value("charge", 0.0f);
      d.reticle = w.value("reticle", "dot"); d.scope = w.value("scope", false); d.shells = w.value("shells", false);
      if (w.contains("heat")) {
        const json& h = w["heat"];
        d.hasHeat = true; d.heatPerShot = h.value("perShot", 0.02f); d.heatCool = h.value("cool", 0.4f);
        d.heatOver = h.value("over", 1.0f); d.heatResume = h.value("resume", 0.45f);
      }
      if (w.contains("projectile")) {
        const json& p = w["projectile"];
        d.hasProjectile = true; d.projSpeed = p.value("speed", 24.0f); d.projRadius = p.value("radius", 4.0f); d.projLife = p.value("life", 5.0f);
      }
      if (w.contains("rc")) {
        const json& r = w["rc"];
        d.rcV = r.value("v", 0.0f); d.rcH = r.value("h", 0.0f); d.rcRec = r.value("rec", 7.0f); d.rcBloom = r.value("bloom", 0.0f);
      }
      out.list.push_back(std::move(d));
    }
    for (auto& v : j.at("RC_PAT")) out.recoilPattern.push_back(v.get<float>());
    for (auto& v : j.at("START")) out.startKeys.push_back(v.get<std::string>());
  } catch (const std::exception& e) { err = std::string("weapons.json: ") + e.what(); return false; }
  return true;
}

bool loadMapData(const std::string& id, MapData& out, std::string& err) {
  std::string txt;
  if (assetReadText("maps/" + id + ".json", txt)) return loadMapDataPath("maps/" + id + ".json", out, err);
  // mapa 100 % nativo (kit de mapas): sin exportación web
  if (!loadMapDataPath("native/maps/" + id + ".json", out, err)) return false;
  out.nativeOnly = true;
  return true;
}

bool loadMapDataPath(const std::string& rel, MapData& out, std::string& err) {
  json j;
  if (!readJson(rel, j, err)) return false;
  const std::string id = rel;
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
    env.hemiInt = hi; env.sunInt = si;
    env.hemiDiff = color3(e["hemi"].at("d"), {1, 1, 1}); env.hemiGnd = color3(e["hemi"].at("g"), {0.3f, 0.3f, 0.3f}); env.sunDiff = color3(e["sun"].at("d"), {1, 1, 1});
    for (auto& s : j.at("SPAWNS")) out.spawns.push_back(pos3(s));
    for (auto& p : j.at("PICKS")) out.picks.push_back({p.at("w").get<std::string>(), pos3(p.at("p"))});
    if (j.contains("PADS")) for (auto& p : j["PADS"]) {
      // Kepler: {p:[x,y,z], v:[x,y,z]}. Otros mapas pueden usar la misma forma.
      if (p.is_object() && p.contains("p") && p.contains("v")) out.pads.push_back({pos3(p["p"]), pos3(p["v"])});
    }
    if (j.contains("navNodes")) for (auto& n : j["navNodes"]) out.navNodes.push_back(pos3(n));
    if (j.contains("LINKS")) for (auto& l : j["LINKS"]) out.links.push_back({pos3(l[0]), pos3(l[1])});
    if (e.contains("showcase")) out.showcase = pos3(e["showcase"]);
    out.killY = e.value("killY", -1e9f);
    if (j.contains("mats")) {
      for (auto it = j["mats"].begin(); it != j["mats"].end(); ++it) {
        const json& m = it.value();
        MapMat mm;
        mm.base = color3(m.value("base", json::array({1, 1, 1})), {1, 1, 1});
        mm.emit = color3(m.value("emit", json::array({0, 0, 0})), {0, 0, 0});
        mm.alpha = m.value("alpha", 1.0f); mm.unlit = m.value("unlit", false); mm.spec = m.value("spec", 0.0f);
        mm.tex = m.value("tex", ""); mm.uScale = m.value("u", 1.0f); mm.vScale = m.value("v", 1.0f);
        if (m.contains("pulse") && m["pulse"].size() >= 3) for (int k = 0; k < 3; ++k) mm.pulse[k] = m["pulse"][k].get<float>();
        out.mats[it.key()] = mm;
      }
    }
    if (j.contains("sky")) { out.skyFile = j["sky"].value("file", ""); out.skyRotY = j["sky"].value("rotY", 0.0f); }
    if (j.contains("AMB")) {
      const json& a = j["AMB"];
      out.amb.daySeconds = a.value("daySeconds", 300.0f); out.amb.weatherSeconds = a.value("weatherSeconds", 70.0f);
      const json& ws = a.at("weathers");
      for (auto it = a.at("weights").begin(); it != a.at("weights").end(); ++it) {
        WeatherDef w;
        w.key = it.key(); w.weight = it.value().get<float>();
        if (ws.contains(w.key)) {
          const json& d = ws[w.key];
          w.fx = d.value("fx", ""); w.fog = d.value("fog", 1.0f); w.gray = d.value("gray", 0.0f); w.k = d.value("k", 1.0f);
          if (d.contains("tint")) w.tint = color3(d["tint"], {1, 1, 1});
        }
        out.amb.weathers.push_back(w);
      }
    }
  } catch (const std::exception& ex) { err = id + ": " + ex.what(); return false; }
  return true;
}

bool loadMapIds(std::vector<std::string>& out, std::string& err) {
  json j;
  if (!readJson("manifest.json", j, err)) return false;
  try { out.clear(); for (auto& m : j.at("maps")) out.push_back(m.get<std::string>()); } catch (const std::exception& e) { err = e.what(); return false; }
  // mapas 100 % nativos (kit de mapas): data/native/maps.json
  json n; std::string e2;
  if (readJson("native/maps.json", n, e2) && n.contains("maps"))
    for (auto& m : n["maps"]) { const std::string s = m.get<std::string>(); if (std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s); }
  return true;
}

}  // namespace av
