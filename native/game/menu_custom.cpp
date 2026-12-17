// Pantallas PERSONALIZAR (soldado que gira + piezas y colores) y ARMERO (arma que gira + accesorios y barras de estadísticas).
// Port de client/src/game/customize.js y armory.js con los botones grandes del resto de menús. Los datos salen de data/customize.json y data/attachments.json.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "game.h"
#include "hud.h"
#include "nlohmann/json.hpp"
#include "soldier_rig.h"
#include "viewmodel.h"

namespace av {

namespace {
enum Id { CatBase = 100, OptBase = 200, SwC1 = 300, SwC2 = 320, SwV = 340, Rand = 360, Reset = 361, Done = 362, WpnBase = 400, SlotBase = 420, ArmOpt = 440, ArmReset = 460, ArmBack = 461 };
constexpr int kCats = 8;
const char* const kCatNames[kCats] = {"CASCO", "PECHO", "HOMBRO IZQ.", "HOMBRO DER.", "RODILLAS", "MOCHILA", "EMBLEMA", "COLORES"};
char g_lbl[48][40];  // textos de botones de esta pantalla (la fuente solo tiene ASCII)
int g_lblN = 0;

/// UTF-8 -> ASCII en mayúsculas (la fuente de mapa de bits no tiene acentos).
const char* ascii(const std::string& s) {
  char* o = g_lbl[g_lblN++ % 48];
  size_t n = 0;
  for (size_t i = 0; i < s.size() && n + 1 < 40; ++i) {
    unsigned char c = (unsigned char)s[i];
    if (c == 0xC3 && i + 1 < s.size()) {
      const unsigned char d = (unsigned char)s[++i];
      char r = '?';
      switch (d) {
        case 0xA1: case 0x81: r = 'A'; break; case 0xA9: case 0x89: r = 'E'; break; case 0xAD: case 0x8D: r = 'I'; break;
        case 0xB3: case 0x93: r = 'O'; break; case 0xBA: case 0x9A: case 0xBC: case 0x9C: r = 'U'; break; case 0xB1: case 0x91: r = 'N'; break;
        default: break;
      }
      o[n++] = r;
    } else if (c < 128) o[n++] = (char)std::toupper(c);
  }
  o[n] = 0;
  return o;
}
}  // namespace

/* ---------- datos: guardado y aplicación ---------- */

void Game::loadPersonalization() {
  lo_ = cdata_.loaded ? cdata_.defaults : Loadout{};
  arm_.clear();
  if (!set_.loJson.empty()) {
    const nlohmann::json j = nlohmann::json::parse(set_.loJson, nullptr, false);
    if (!j.is_discarded()) lo_ = loadoutFromJson(cdata_, j);
  }
  if (!set_.armJson.empty()) {
    const nlohmann::json j = nlohmann::json::parse(set_.armJson, nullptr, false);
    if (!j.is_discarded() && j.is_object())
      for (auto it = j.begin(); it != j.end(); ++it) {
        AttachCfg c;
        for (int s = 0; s < kAttSlots; ++s) if (it.value().is_object() && it.value().contains(adata_.slot[s]) && it.value()[adata_.slot[s]].is_string()) c.opt[s] = it.value()[adata_.slot[s]].get<std::string>();
        arm_[it.key()] = adata_.sanitize(it.key(), c);
      }
  }
}

void Game::saveJson() {
  set_.loJson = loadoutToJson(lo_).dump();
  nlohmann::json a = nlohmann::json::object();
  for (const auto& kv : arm_) {
    nlohmann::json o = nlohmann::json::object();
    for (int s = 0; s < kAttSlots; ++s) if (!kv.second.opt[s].empty()) o[adata_.slot[s]] = kv.second.opt[s];
    a[kv.first] = o;
  }
  set_.armJson = a.dump();
  if (!prefFile_.empty()) saveSettings(prefFile_, set_);
}

void Game::refreshPlayerWeapons() {
  if (pw_.list.size() != weapons_.list.size()) pw_ = weapons_;  // la primera vez (o tras recargar): copia completa
  pw_.version = weapons_.version; pw_.recoilPattern = weapons_.recoilPattern; pw_.startKeys = weapons_.startKeys;
  for (size_t i = 0; i < weapons_.list.size(); ++i) {  // en su sitio: los punteros de wpn_ siguen valiendo
    const WeaponDef& b = weapons_.list[i];
    pw_.list[i] = adata_.loaded ? adata_.apply(b, armoryCfg(b.key)) : b;
  }
}

AttachCfg Game::armoryCfg(const std::string& w) const {
  auto it = arm_.find(w);
  return adata_.loaded ? (it == arm_.end() ? adata_.defaultCfg(w) : adata_.sanitize(w, it->second)) : AttachCfg{};
}

void Game::setArmoryCfg(const std::string& w, const AttachCfg& c) {
  arm_[w] = adata_.sanitize(w, c);
  // las estadísticas del arma en mano cambian al momento; cargador y reserva se conservan (dentro del nuevo tope)
  refreshPlayerWeapons();
  for (int sl = 0; sl < 2; ++sl) {
    WeaponSlot& s = const_cast<WeaponSlot&>(sl == 0 ? wpn_.cur() : wpn_.other());
    if (s.def && s.def->mag > 0 && s.ammo > s.def->mag) s.ammo = s.def->mag;
  }
  saveJson();
}

void Game::setLoadout(const Loadout& l) {
  lo_ = l;
  clampLoadout(cdata_, lo_);
  saveJson();
}

void Game::openArmory(const std::string& weapon, int slot) {
  for (size_t i = 0; i < pw_.list.size(); ++i) if (pw_.list[i].key == weapon) armWeapon_ = (int)i;
  armSlot_ = slot;
  screen_ = Screen::Armory;
}

/* ---------- botones ---------- */

void Game::layoutCustom() {
  const float W = (float)renderer_.width(), H = (float)renderer_.height(), k = std::max(1.0f, H / 720.0f), cx = W * 0.5f;
  g_lblN = 0;
  uiN_ = 0;
  auto add = [&](float x, float y, float w, float h, const char* label, int id, bool sel = false, bool sw = false, unsigned rgb = 0) {
    if (uiN_ >= 48) return;
    UiBtn b; b.x = x; b.y = y; b.w = w; b.h = h; b.label = label; b.id = id; b.sel = sel; b.swatch = sw; b.rgb = rgb;
    ui_[uiN_++] = b;
  };
  const float m = std::max(20 * k, 0.0f), colW = 230 * k, rW = 420 * k, top = 96 * k, bh = 56 * k, by = H - 68 * k;
  if (screen_ == Screen::Customize) {
    for (int i = 0; i < kCats; ++i) add(m, top + (float)i * 64 * k, colW, 56 * k, kCatNames[i], CatBase + i, i == custCat_);
    const float rx = W - m - rW;
    auto list = [&](const std::vector<std::string>& names, int cur, int cols) {
      const float cw = (rW - (float)(cols - 1) * 8 * k) / (float)cols, per = (float)((names.size() + (size_t)cols - 1) / (size_t)cols);
      for (size_t i = 0; i < names.size(); ++i) {
        const int col = (int)(i / (size_t)per), row = (int)(i % (size_t)per);
        add(rx + (float)col * (cw + 8 * k), top + 36 * k + (float)row * 62 * k, cw, 54 * k, ascii(names[i]), OptBase + (int)i, (int)i == cur);
      }
    };
    switch (custCat_) {
      case 0: list(cdata_.helmets, lo_.helmet, 1); break;
      case 1: list(cdata_.chests, lo_.chest, 1); break;
      case 2: list(cdata_.shoulders, lo_.shoulderL, 1); break;
      case 3: list(cdata_.shoulders, lo_.shoulder, 1); break;
      case 4: list(cdata_.knees, lo_.knee, 1); break;
      case 5: list(cdata_.packs, lo_.pack, 1); break;
      case 6: list(cdata_.emblems, lo_.emblem, 2); break;
      default: {
        const float s = 56 * k, g = 8 * k;
        auto grid = [&](const std::vector<NamedColor>& pal, unsigned cur, int base, float y0, int perRow) {
          for (size_t i = 0; i < pal.size(); ++i) add(rx + (float)((int)i % perRow) * (s + g), y0 + (float)((int)i / perRow) * (s + g), s, s, "", base + (int)i, pal[i].rgb == cur, true, pal[i].rgb);
        };
        grid(cdata_.colors, lo_.c1, SwC1, top + 36 * k, 6);
        grid(cdata_.colors, lo_.c2, SwC2, top + 36 * k + 2 * (s + g) + 52 * k, 6);
        grid(cdata_.visors, lo_.visor, SwV, top + 36 * k + 4 * (s + g) + 104 * k, 6);
        break;
      }
    }
    add(cx - 340 * k, by, 300 * k, bh, "ALEATORIO", Rand);
    add(cx, by, 300 * k, bh, "RESTABLECER", Reset);
    add(cx + 340 * k, by, 300 * k, bh, "LISTO", Done, true);
  } else {  // Armero
    for (size_t i = 0; i < pw_.list.size() && i < 8; ++i) add(m, top + (float)i * 62 * k, colW, 54 * k, ascii(pw_.list[i].shortName), WpnBase + (int)i, (int)i == armWeapon_);
    if (armWeapon_ >= (int)pw_.list.size()) armWeapon_ = 0;
    const std::string& key = pw_.list[(size_t)armWeapon_].key;
    int slots[kAttSlots];
    const int ns = adata_.slotsOf(key, slots);
    if (ns > 0 && std::find(slots, slots + ns, armSlot_) == slots + ns) armSlot_ = slots[0];
    const float rx = W - m - rW, sw = (rW - 16 * k) / 3.0f;
    const AttachCfg cfg = armoryCfg(key);
    for (int i = 0; i < ns; ++i) add(rx + (float)(i % 3) * (sw + 8 * k), top + (float)(i / 3) * 52 * k, sw, 44 * k, ascii(adata_.slotName[slots[i]]), SlotBase + slots[i], slots[i] == armSlot_);
    const auto* opts = adata_.optionsOf(key, armSlot_);
    if (opts) for (size_t i = 0; i < opts->size(); ++i) {
      const AttachOpt* o = adata_.find(armSlot_, (*opts)[i]);
      add(rx, top + 112 * k + (float)i * 52 * k, rW, 46 * k, ascii(o ? o->name : (*opts)[i]), ArmOpt + (int)i, cfg.opt[armSlot_] == (*opts)[i]);
    }
    add(m, by, colW, bh, "VOLVER", ArmBack);
    add(rx, by, rW, bh * 0.85f, "RESTAURAR", ArmReset);
  }
}

bool Game::customAction(int id) {
  if (screen_ == Screen::Customize) {
    Loadout l = lo_;
    if (id >= CatBase && id < CatBase + kCats) { custCat_ = id - CatBase; return true; }
    if (id >= OptBase && id < OptBase + 12) {
      const int i = id - OptBase;
      switch (custCat_) { case 0: l.helmet = i; break; case 1: l.chest = i; break; case 2: l.shoulderL = i; break; case 3: l.shoulder = i; break; case 4: l.knee = i; break; case 5: l.pack = i; break; case 6: l.emblem = i; break; default: break; }
      setLoadout(l);
      return true;
    }
    if (id >= SwC1 && id < SwC1 + 20 && (size_t)(id - SwC1) < cdata_.colors.size()) { l.c1 = cdata_.colors[(size_t)(id - SwC1)].rgb; setLoadout(l); return true; }
    if (id >= SwC2 && id < SwC2 + 20 && (size_t)(id - SwC2) < cdata_.colors.size()) { l.c2 = cdata_.colors[(size_t)(id - SwC2)].rgb; setLoadout(l); return true; }
    if (id >= SwV && id < SwV + 20 && (size_t)(id - SwV) < cdata_.visors.size()) { l.visor = l.ec = cdata_.visors[(size_t)(id - SwV)].rgb; setLoadout(l); return true; }
    if (id == Rand) { l = randomLoadout(cdata_, brng_); setLoadout(l); return true; }
    if (id == Reset) { setLoadout(cdata_.defaults); return true; }
    if (id == Done) { screen_ = Screen::Menu; return true; }
    return false;
  }
  if (screen_ == Screen::Armory) {
    if (id >= WpnBase && id < WpnBase + 8) { armWeapon_ = id - WpnBase; return true; }
    if (id >= SlotBase && id < SlotBase + kAttSlots) { armSlot_ = id - SlotBase; return true; }
    const std::string& key = pw_.list[(size_t)armWeapon_].key;
    if (id >= ArmOpt && id < ArmOpt + 10) {
      const auto* opts = adata_.optionsOf(key, armSlot_);
      if (opts && (size_t)(id - ArmOpt) < opts->size()) { AttachCfg c = armoryCfg(key); c.opt[armSlot_] = (*opts)[(size_t)(id - ArmOpt)]; setArmoryCfg(key, c); }
      return true;
    }
    if (id == ArmReset) { setArmoryCfg(key, adata_.defaultCfg(key)); return true; }
    if (id == ArmBack) { screen_ = Screen::Menu; return true; }
  }
  return false;
}

/* ---------- dibujo ---------- */

void Game::drawCustom() {
  Renderer& r = renderer_;
  const float W = (float)r.width(), H = (float)r.height(), k = std::max(1.0f, H / 720.0f), cx = W * 0.5f, m = 20 * k, colW = 230 * k, rW = 420 * k, top = 96 * k;
  // paneles laterales sobre la escena
  r.hudRect(m - 8 * k, top - 14 * k, colW + 16 * k, H - top - 14 * k, 0.02f, 0.04f, 0.07f, 0.6f);
  r.hudRect(W - m - rW - 10 * k, top - 14 * k, rW + 20 * k, H - top - 14 * k, 0.02f, 0.04f, 0.07f, 0.6f);
  hudTextCentered(r, cx, 26 * k, 5.0f * k, screen_ == Screen::Customize ? "PERSONALIZAR" : "ARMERO", 0.3f, 0.9f, 1.0f, 1.0f);
  const float rx = W - m - rW;
  if (screen_ == Screen::Customize) {
    if (custCat_ != 7) hudText(r, rx, top - 4 * k, 2.6f * k, kCatNames[custCat_], 0.7f, 0.9f, 1.0f, 1.0f);
    if (custCat_ == 7) {
      const float s = 56 * k, g = 8 * k;
      hudText(r, rx, top - 4 * k, 2.6f * k, "COLOR PRIMARIO", 0.7f, 0.9f, 1.0f, 1.0f);
      hudText(r, rx, top + 36 * k + 2 * (s + g) + 14 * k, 2.6f * k, "COLOR SECUNDARIO", 0.7f, 0.9f, 1.0f, 1.0f);
      hudText(r, rx, top + 36 * k + 4 * (s + g) + 66 * k, 2.6f * k, "COLOR DEL VISOR", 0.7f, 0.9f, 1.0f, 1.0f);
    }
  } else {
    const WeaponDef& w = pw_.list[(size_t)armWeapon_];
    const Vec3 c = w.rgb();
    hudTextCentered(r, cx, H - 150 * k, 3.6f * k, ascii(w.name), c.x, c.y, c.z, 1.0f);
    const AttachCfg cfg = armoryCfg(w.key);
    const AttachOpt* o = adata_.find(armSlot_, cfg.opt[armSlot_]);
    if (o) {
      hudTextCentered(r, cx, H - 108 * k, 2.2f * k, ascii(adata_.slotName[armSlot_] + std::string(": ") + o->name), 1, 1, 1, 0.95f);
      hudTextCentered(r, cx, H - 82 * k, 1.8f * k, ascii(o->desc), 0.75f, 0.85f, 0.95f, 0.9f);
    }
    // barras de estadísticas: fábrica en gris, cambio en verde (sube) o rojo (baja)
    float base[kStatCount], cur[kStatCount];
    statBars(adata_.apply(weapons_.list[(size_t)armWeapon_], adata_.defaultCfg(w.key)), base);
    statBars(w, cur);
    const float y0 = top + 112 * k + 5 * 52 * k + 8 * k, bw = rW * 0.5f;
    for (int i = 0; i < kStatCount; ++i) {
      const float y = y0 + (float)i * 26 * k, lo = std::min(base[i], cur[i]);
      hudText(r, rx, y, 1.9f * k, kStatNames[i], 0.8f, 0.85f, 0.9f, 1.0f);
      const float bx = rx + rW - bw - 44 * k;
      r.hudRect(bx - 2, y - 1, bw + 4, 14 * k, 0, 0, 0, 0.55f);
      r.hudRect(bx, y + 1, bw * lo / 100.0f, 10 * k, 0.55f, 0.65f, 0.75f, 0.95f);
      if (std::fabs(cur[i] - base[i]) > 0.5f) {
        const bool up = cur[i] > base[i];
        r.hudRect(bx + bw * lo / 100.0f, y + 1, bw * std::fabs(cur[i] - base[i]) / 100.0f, 10 * k, up ? 0.3f : 0.95f, up ? 0.95f : 0.3f, up ? 0.45f : 0.25f, 0.95f);
        char b[12]; std::snprintf(b, sizeof b, "%s%d", up ? "+" : "-", (int)std::lround(std::fabs(cur[i] - base[i])));
        hudText(r, bx + bw + 8 * k, y, 1.9f * k, b, up ? 0.4f : 1.0f, up ? 1.0f : 0.4f, 0.4f, 1.0f);
      }
    }
  }
}

void Game::drawPreview3D(const CameraView& cam) {
  Renderer& r = renderer_;
  const Vec3 f = forwardFromAngles(cam.yaw, 0);
  if (screen_ == Screen::Armory) {
    const WeaponDef& d = pw_.list[(size_t)armWeapon_];
    const WeaponModel* wm = wmodel(&d);
    if (!wm) return;
    const Vec3 pos = cam.eye + f * 1.9f + Vec3{0, -0.12f, 0};
    Mat4 base = makeTRS(pos, 0, menuT_ * 0.7f + 0.6f, 0, 1.55f);
    base = mul(base, makeTRS({0, 0, 0}, 0, 1.5708f, 0, 1.0f));
    drawWeaponGlb(r, *wm, mul(base, makeTRS({0, 0, -0.1f}, 0, 0, 0, 1)), rgbOf(lo_.c1), 0, false, 0);
    return;
  }
  if (!soldierOk_ || prevGpu_ < 0) return;
  rebuildBotModels();
  const Vec3 pos = cam.eye + f * 3.1f + Vec3{0, -1.2f, 0};
  const WeaponDef* wd = pw_.find("rifle");
  const WeaponModel* wm = wmodel(wd);
  SoldierPose sp;
  const float dt = 1.0f / 60.0f;
  animateSoldier(prevRig_, soldier_, wm, "rifle", dt, pos, cam.yaw + 3.14159f + menuT_ * 0.7f, sp, sout_);
  ModelPal pal[8];
  fillPal(pal, lo_);
  r.drawModel(prevGpu_, sout_.bones, SoldierModel::kJoints, pal, 8, {0, 0, 0}, 0);
  if (wm) {
    float magY, slideZ; bool magHide;
    weaponAnim(0, 0, magY, magHide, slideZ);
    Mat4 Z = Mat4::identity(); Z.m[10] = -1;
    drawWeaponGlb(r, *wm, mul(sout_.weapon, Z), rgbOf(lo_.c1), magY, magHide, slideZ);
  }
}

}  // namespace av
