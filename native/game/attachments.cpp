#include "attachments.h"

#include <algorithm>
#include <cmath>

#include "assets.h"
#include "nlohmann/json.hpp"

namespace av {

const char* const kStatNames[kStatCount] = {"DANO", "ALCANCE", "PRECISION", "CONTROL", "CADENCIA", "MOVILIDAD"};

const AttachOpt* AttachData::find(int s, const std::string& id) const {
  if (s < 0 || s >= kAttSlots) return nullptr;
  for (const AttachOpt& o : catalog[s]) if (o.id == id) return &o;
  return nullptr;
}

const std::vector<std::string>* AttachData::optionsOf(const std::string& w, int s) const {
  if (s < 0 || s >= kAttSlots) return nullptr;
  auto it = allowed[s].find(w);
  return it == allowed[s].end() ? nullptr : &it->second;
}

int AttachData::slotsOf(const std::string& w, int* out) const {
  int n = 0;
  for (int s = 0; s < kAttSlots; ++s) if (optionsOf(w, s)) out[n++] = s;
  return n;
}

bool AttachData::isFactory(const std::string& w, int s, const std::string& id) const {
  if (s == 0) { auto it = defOptic.find(w); return id == (it == defOptic.end() ? "iron" : it->second); }
  return id == "none" || id == "std";
}

AttachCfg AttachData::defaultCfg(const std::string& w) const {
  AttachCfg c;
  for (int s = 0; s < kAttSlots; ++s) {
    const auto* o = optionsOf(w, s);
    if (!o) continue;
    if (s == 0) { auto it = defOptic.find(w); c.opt[0] = it == defOptic.end() ? "iron" : it->second; }
    else c.opt[s] = std::find(o->begin(), o->end(), "none") != o->end() ? "none" : "std";
  }
  return c;
}

AttachCfg AttachData::sanitize(const std::string& w, const AttachCfg& in) const {
  AttachCfg c = defaultCfg(w);
  for (int s = 0; s < kAttSlots; ++s) {
    const auto* o = optionsOf(w, s);
    if (o && std::find(o->begin(), o->end(), in.opt[s]) != o->end()) c.opt[s] = in.opt[s];
  }
  return c;
}

WeaponDef AttachData::apply(const WeaponDef& base, const AttachCfg& cfg0) const {
  const AttachCfg c = sanitize(base.key, cfg0);
  WeaponDef W = base;
  AttachMod M;
  bool supp = false, noflash = false;
  for (int s = 0; s < kAttSlots; ++s) {
    const AttachOpt* a = find(s, c.opt[s]);
    if (!a || isFactory(base.key, s, c.opt[s])) continue;
    const AttachMod& m = a->mod;
    M.dmg *= m.dmg; M.range *= m.range; M.spread *= m.spread; M.adsSpread *= m.adsSpread; M.rv *= m.rv; M.rh *= m.rh; M.rate *= m.rate;
    M.magK *= m.magK; M.reload *= m.reload; M.adsK *= m.adsK; M.moveK *= m.moveK;
    if (s == 0) { if (m.zoom > 0) W.adsZoom = m.zoom; W.scope = m.scope; }
    supp = supp || m.supp; noflash = noflash || m.noflash;
  }
  W.dmg = base.dmg * M.dmg; W.range = base.range * M.range;
  W.spread = base.spread * M.spread; W.adsSpread = base.adsSpread * M.adsSpread;
  W.rcV = base.rcV * M.rv; W.rcH = base.rcH * M.rh;
  if (base.mag > 0) W.mag = std::max(1, (int)std::lround(base.mag * M.magK));
  W.reload = base.reload * M.reload; W.rate = base.rate * M.rate;
  W.adsK = M.adsK; W.moveK = M.moveK; W.supp = supp; W.noflash = noflash;
  return W;
}

void statBars(const WeaponDef& W, float out[kStatCount]) {
  auto cl = [](float x) { return std::max(0.0f, std::min(100.0f, x)); };
  const float dmgTot = W.dmg * (W.pellets > 1 ? (float)W.pellets * 0.6f : 1.0f);
  out[0] = cl(100.0f * std::pow(dmgTot / 110.0f, 0.55f));
  out[1] = cl(100.0f * std::pow(W.range / 400.0f, 0.6f));
  out[2] = cl(100.0f * (1.0f - (W.adsSpread * 0.6f + W.spread * 0.4f) / 0.05f));
  out[3] = cl(100.0f - (W.rcV * 1000.0f + W.rcH * 600.0f) * 2.0f);
  out[4] = cl(100.0f * std::min(1.0f, std::pow(0.06f / std::max(0.001f, W.rate), 0.55f)));
  out[5] = cl(92.0f - W.adsZoom * 8.0f + (W.adsK - 1.0f) * 40.0f + (W.moveK - 1.0f) * 150.0f);
}

bool loadAttachData(AttachData& out, std::string& err) {
  std::string txt;
  if (!assetReadText("attachments.json", txt)) { err = "falta data/attachments.json"; return false; }
  const nlohmann::json j = nlohmann::json::parse(txt, nullptr, false);
  if (j.is_discarded() || !j.contains("catalog")) { err = "attachments.json no válido"; return false; }
  out = AttachData{};
  int n = 0;
  for (const auto& s : j["slots"]) {
    if (n >= kAttSlots) break;
    out.slot[n] = s.get<std::string>();
    out.slotName[n] = j["slotNames"].value(out.slot[n], out.slot[n]);
    for (auto it = j["catalog"][out.slot[n]].begin(); it != j["catalog"][out.slot[n]].end(); ++it) {
      AttachOpt o;
      o.id = it.key(); o.name = it.value().value("name", o.id); o.desc = it.value().value("desc", "");
      const auto& m = it.value()["mod"];
      auto f = [&](const char* k, float& v) { if (m.contains(k)) v = m[k].get<float>(); };
      f("dmg", o.mod.dmg); f("range", o.mod.range); f("spread", o.mod.spread); f("adsSpread", o.mod.adsSpread); f("rv", o.mod.rv); f("rh", o.mod.rh);
      f("rate", o.mod.rate); f("magK", o.mod.magK); f("reload", o.mod.reload); f("adsK", o.mod.adsK); f("moveK", o.mod.moveK); f("zoom", o.mod.zoom);
      o.mod.scope = m.value("scope", false); o.mod.supp = m.value("supp", false); o.mod.noflash = m.value("noflash", false);
      out.catalog[n].push_back(std::move(o));
    }
    ++n;
  }
  for (auto it = j["allowed"].begin(); it != j["allowed"].end(); ++it)
    for (int s = 0; s < n; ++s)
      if (it.value().contains(out.slot[s])) out.allowed[s][it.key()] = it.value()[out.slot[s]].get<std::vector<std::string>>();
  for (auto it = j["defaults"].begin(); it != j["defaults"].end(); ++it) out.defOptic[it.key()] = it.value().get<std::string>();
  out.loaded = true;
  return true;
}

}  // namespace av
