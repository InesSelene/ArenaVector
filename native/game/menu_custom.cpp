// Pantallas PERSONALIZAR (soldado que gira + piezas y colores) y ARMERO (arma que gira + accesorios y barras de estadísticas).
// Port de client/src/game/customize.js y armory.js con los botones grandes del resto de menús. Los datos salen de data/customize.json y data/attachments.json.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "game.h"
#include "hud.h"
#include "ui.h"
#include "nlohmann/json.hpp"
#include "soldier_rig.h"
#include "viewmodel.h"

namespace av {

namespace {
enum Id { CardChange = 470, CardCustom = 472, PickBase = 480, EquipHere = 495, CatBase = 100, OptBase = 200, SwC1 = 300, SwC2 = 320, SwV = 340, SwE = 380, Rand = 360, Reset = 361, Done = 362, FinBase = 365, WpnBase = 400, SlotBase = 420, ArmOpt = 440, ArmReset = 460, ArmBack = 461 };
constexpr int kCats = 8;
const char* const kCatNames[kCats] = {"CASCO", "PECHO", "HOMBRO IZQ.", "HOMBRO DER.", "RODILLAS", "MOCHILA", "EMBLEMA", "COLORES"};
char g_lbl[48][48];   // textos de botones de esta pantalla (copias: los búferes de ui::upper rotan)
char g_dsc[12][128];
char g_ico[12][24];
int g_lblN = 0, g_dscN = 0, g_icoN = 0;

/// Copia en mayúsculas (UTF-8 con acentos) a un búfer estable.
const char* ascii(const std::string& s) {
  char* o = g_lbl[g_lblN++ % 48];
  std::snprintf(o, 48, "%s", ui::upper(s.c_str()));
  return o;
}
const char* keep(const std::string& s) { char* o = g_dsc[g_dscN++ % 12]; std::snprintf(o, 128, "%s", s.c_str()); return o; }
const char* iconOf(const std::string& key) { char* o = g_ico[g_icoN++ % 12]; std::snprintf(o, 24, "w_%s", key.c_str()); return o; }
const char* const kStatEs[kStatCount] = {"DAÑO", "ALCANCE", "PRECISIÓN", "CONTROL", "CADENCIA", "MOVILIDAD"};
const char* typeEs(const std::string& t) { return t == "auto" ? "Automática" : t == "burst" ? "Ráfaga" : t == "beam" ? "Rayo continuo" : t == "charge" ? "Carga" : "Semiautomática"; }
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
  pw_.version = weapons_.version; pw_.recoilPattern = weapons_.recoilPattern; pw_.startKeys = {loadoutKey(0), loadoutKey(1)};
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

std::string Game::loadoutKey(int slot) const {
  const std::string& chosen = slot == 0 ? set_.loP : set_.loS;
  if (!chosen.empty() && weapons_.find(chosen)) return chosen;
  return (size_t)slot < weapons_.startKeys.size() ? weapons_.startKeys[(size_t)slot] : std::string("rifle");
}

/// weapon = "home" / "pick": vistas de inicio y de elección; una clave de arma abre la mesa de trabajo con esa arma.
void Game::openArmory(const std::string& weapon, int slot) {
  armView_ = 2;
  if (weapon == "home") armView_ = 0;
  else if (weapon == "pick") armView_ = 1;
  for (size_t i = 0; i < pw_.list.size(); ++i) if (pw_.list[i].key == weapon) armWeapon_ = (int)i;
  armSlot_ = slot;
  screen_ = Screen::Armory;
}

/* ---------- botones ---------- */

void Game::layoutCustom() {
  const float W = (float)renderer_.width(), H = (float)renderer_.height(), k = uiDesignH(W, H) / 720.0f, a = uiDesignH(W, H) / 400.0f;
  g_lblN = g_dscN = g_icoN = 0;
  uiN_ = 0;
  auto add = [&](float x, float y, float w, float h, const char* label, int id, int kind, bool sel = false, unsigned rgb = 0, const char* sub = "", const char* ic = "") {
    if (uiN_ >= 48) return;
    UiBtn b; b.x = x; b.y = y; b.w = w; b.h = h; b.label = label; b.id = id; b.sel = sel; b.kind = kind; b.swatch = kind == KSwatch; b.rgb = rgb; b.sub = sub; b.icon = ic;
    ui_[uiN_++] = b;
  };
  if (screen_ == Screen::Customize) {
    const float px = W - 742 * k, pw = 704 * k, cx0 = px + 18 * k, cw = pw - 36 * k;
    // pestañas en una sola fila con desplazamiento (como `.tabs{flex-direction:row;overflow-x:auto}` de la web móvil): la elegida se mantiene a la vista
    {
      float tx[kCats + 1]; tx[0] = 0;
      for (int i = 0; i < kCats; ++i) tx[i + 1] = tx[i] + ui::textWidth(ui::Reg, 19 * k, ui::upper(kCatNames[i]), 3.4f * k) + 34 * k;
      const float maxS = std::max(0.0f, tx[kCats] - pw), want = std::max(0.0f, std::min(maxS, (tx[custCat_] + tx[custCat_ + 1]) * 0.5f - pw * 0.5f));
      tabMax_ = maxS;
      tabStrip_[0] = px; tabStrip_[1] = 70 * k; tabStrip_[2] = px + pw; tabStrip_[3] = 116 * k;
      if (!tabManual_) tabScroll_ += (want - tabScroll_) * 0.25f;  // tras arrastrar con el dedo se queda donde lo dejó hasta elegir otra pestaña
      tabScroll_ = std::max(0.0f, std::min(maxS, tabScroll_));
      for (int i = 0; i < kCats; ++i) {
        const float x = px + tx[i] - tabScroll_, w = tx[i + 1] - tx[i];
        if (x + w < px + 2 || x > px + pw - 2) continue;
        add(std::max(x, px), 70 * k, std::min(x + w, px + pw) - std::max(x, px), 46 * k, kCatNames[i], CatBase + i, KTab, i == custCat_);
      }
    }
    const float top = 132 * k;
    auto list = [&](const std::vector<std::string>& names, int cur) {
      const float bw = (cw - 2 * 11 * k) / 3.0f;
      for (size_t i = 0; i < names.size(); ++i) add(cx0 + (float)(i % 3) * (bw + 11 * k), top + (float)(i / 3) * 97 * k, bw, 86 * k, ascii(names[i]), OptBase + (int)i, KBtn, (int)i == cur);
    };
    switch (custCat_) {
      case 0: list(cdata_.helmets, lo_.helmet); break;
      case 1: list(cdata_.chests, lo_.chest); break;
      case 2: list(cdata_.shoulders, lo_.shoulderL); break;
      case 3: list(cdata_.shoulders, lo_.shoulder); break;
      case 4: list(cdata_.knees, lo_.knee); break;
      case 5: list(cdata_.packs, lo_.pack); break;
      case 6: {  // emblema: casillas con el dibujo (icono emb_<i> del atlas, en el color del emblema) y debajo la fila de colores del emblema
        static const char* const kEmb[10] = {"emb_0", "emb_1", "emb_2", "emb_3", "emb_4", "emb_5", "emb_6", "emb_7", "emb_8", "emb_9"};
        const float gap = 8 * k, bw = (cw - 4 * gap) / 5.0f, bh = 84 * k, sz = 40 * k, g = 12 * k;
        const size_t n = std::min<size_t>(cdata_.emblems.size(), 10);
        for (size_t i = 0; i < n; ++i) add(cx0 + (float)(i % 5) * (bw + gap), top + (float)(i / 5) * (bh + gap), bw, bh, ascii(cdata_.emblems[i]), OptBase + (int)i, KBtn, (int)i == lo_.emblem, lo_.ec, "", kEmb[i]);
        const float y0 = top + 2 * (bh + gap) + 30 * k;
        for (size_t i = 0; i < cdata_.visors.size(); ++i) add(cx0 + 4 * k + (float)((int)i % 9) * (sz + g), y0 + (float)((int)i / 9) * (sz + g), sz, sz, "", SwE + (int)i, KSwatch, cdata_.visors[i].rgb == lo_.ec, cdata_.visors[i].rgb);
        break;
      }
      default: {
        const float sz = 40 * k, g = 12 * k;
        auto grid = [&](const std::vector<NamedColor>& pal, unsigned cur, int base, float y0) {
          for (size_t i = 0; i < pal.size(); ++i) add(cx0 + 4 * k + (float)((int)i % 9) * (sz + g), y0 + (float)((int)i / 9) * (sz + g), sz, sz, "", base + (int)i, KSwatch, pal[i].rgb == cur, pal[i].rgb);
        };
        const int rows1 = ((int)cdata_.colors.size() + 8) / 9;
        const float gh = 30 * k + (float)rows1 * (sz + g) + 8 * k;
        grid(cdata_.colors, lo_.c1, SwC1, top + 28 * k);
        grid(cdata_.colors, lo_.c2, SwC2, top + gh + 28 * k);
        grid(cdata_.visors, lo_.visor, SwV, top + 2 * gh + 28 * k);
        {  // acabado de la armadura (mate / satinado / metálico): ya lo usaba el sombreado, faltaba elegirlo
          const size_t nf = std::min<size_t>(cdata_.finishes.size(), 3);
          const float fw = (cw - 2 * 11 * k) / 3.0f;
          for (size_t i = 0; i < nf; ++i) add(cx0 + (float)i * (fw + 11 * k), top + 2 * gh + 108 * k, fw, 50 * k, ascii(cdata_.finishes[i]), FinBase + (int)i, KBtn, (int)i == lo_.fin);
        }
        break;
      }
    }
    const float bw3 = pw / 3;
    add(px, 606 * k, bw3, 90 * k, "ALEATORIO", Rand, KText);
    add(px + bw3, 606 * k, bw3, 90 * k, "RESTABLECER", Reset, KText);
    add(px + 2 * bw3, 606 * k, bw3, 90 * k, "LISTO", Done, KText, true);
    ui_[uiN_ - 3].id = Rand; ui_[uiN_ - 2].id = Reset; ui_[uiN_ - 1].id = Done;
  } else {  // Armero (unidades de 400 px de alto, como la web en el móvil): barra superior + vistas inicio / elegir / mesa
    if (armWeapon_ >= (int)pw_.list.size()) armWeapon_ = 0;
    add(8 * a, 2 * a, 70 * a, 34 * a, "", ArmBack, KHit);
    const float bx0 = 14 * a, gap = 8 * a;
    if (armView_ == 0) {
      const float cw = (W - 2 * bx0 - 2 * gap) / 3.0f, cy = 46 * a, ch = H - cy - 12 * a;
      for (int c = 0; c < 2; ++c) {
        const float x = bx0 + (float)c * (cw + gap);
        add(x, cy, cw, ch - 44 * a, "", CardChange + c, KHit);
        add(x + 6 * a, cy + ch - 40 * a, (cw - 18 * a) / 2, 34 * a, "CAMBIAR", CardChange + c, KGhost);
        add(x + 12 * a + (cw - 18 * a) / 2, cy + ch - 40 * a, (cw - 18 * a) / 2, 34 * a, "PERSONALIZAR", CardCustom + c, KGhost, true);
      }
    } else if (armView_ == 1) {
      const int n = (int)std::min<size_t>(pw_.list.size(), 8);
      const float gw = (W - 2 * bx0 - 3 * gap) / 4.0f, gh = 96 * a, gy = 78 * a;
      const std::string cur = loadoutKey(armTarget_);
      for (int i = 0; i < n; ++i) add(bx0 + (float)(i % 4) * (gw + gap), gy + (float)(i / 4) * (gh + gap), gw, gh, ascii(pw_.list[(size_t)i].name), PickBase + i, KHit, pw_.list[(size_t)i].key == cur);
    } else {
    add(W - 14 * a - 196 * a, 2 * a, 196 * a, 34 * a, armTarget_ == 0 ? "EQUIPAR COMO PRINCIPAL" : "EQUIPAR COMO SECUNDARIA", EquipHere, KHit);
    const int nw = (int)std::min<size_t>(pw_.list.size(), 8);
    const float lx = 14 * a, lw = 165 * a, rh = 30 * a, rp = 31 * a, ry = 46 * a;
    static const char* const kOrd[8] = {"FUSIL", "PISTOLA", "SUBFUSIL", "CARABINA", "ESCOPETA", "RIEL", "NOVA", "ARCO"};
    int ord[8], no2 = 0;
    for (const char* nm : kOrd) for (int i = 0; i < nw; ++i) if (std::strcmp(ui::upper(pw_.list[(size_t)i].shortName.c_str()), nm) == 0 && no2 < 8) ord[no2++] = i;
    for (int i = 0; i < nw && no2 < nw; ++i) { bool have = false; for (int q = 0; q < no2; ++q) have |= ord[q] == i; if (!have) ord[no2++] = i; }
    for (int q = 0; q < no2; ++q) { const int i = ord[q]; add(lx, ry + (float)q * rp, lw, rh, ascii(pw_.list[(size_t)i].shortName), WpnBase + i, KWeapon, i == armWeapon_, 0, "", iconOf(pw_.list[(size_t)i].key)); }
    const std::string& key = pw_.list[(size_t)armWeapon_].key;
    int slots[kAttSlots];
    const int ns = adata_.slotsOf(key, slots);
    if (ns > 0 && std::find(slots, slots + ns, armSlot_) == slots + ns) armSlot_ = slots[0];
    const float pw = 268 * a, px = W - 14 * a - pw, sx = px + 8 * a, sw = pw - 16 * a;
    const AttachCfg cfg = armoryCfg(key);
    const int perRow = ns > 4 ? 3 : 4;
    const float tw = (sw - (float)(perRow - 1) * 4 * a) / (float)perRow, th = 22 * a;
    for (int i = 0; i < ns; ++i) add(sx + (float)(i % perRow) * (tw + 4 * a), 142 * a + (float)(i / perRow) * (th + 3 * a), tw, th, ascii(adata_.slotName[slots[i]]), SlotBase + slots[i], KTab, slots[i] == armSlot_, 0, "", "slot");
    const auto* opts = adata_.optionsOf(key, armSlot_);
    const float oy0 = (ns > 4 ? 142 + 2 * 25 : 142 + 25) * a + 18 * a, avail = 364 * a - oy0;
    const int no = opts ? (int)std::min<size_t>(opts->size(), 8) : 0;
    const float pitch = no ? std::min(38.0f * a, avail / (float)no) : 0;
    for (int i = 0; i < no; ++i) {
      const AttachOpt* o = adata_.find(armSlot_, (*opts)[(size_t)i]);
      add(sx, oy0 + (float)i * pitch, sw, pitch - 3 * a, ascii(o ? o->name : (*opts)[(size_t)i]), ArmOpt + i, KOpt, cfg.opt[armSlot_] == (*opts)[(size_t)i], 0, keep(o ? o->desc : ""));
    }
    add(px + pw - 8 * a - 88 * a, 372 * a, 88 * a, 24 * a, "RESTAURAR", ArmReset, KGhost);
    }
  }
}

bool Game::customAction(int id) {
  if (screen_ == Screen::Customize) {
    Loadout l = lo_;
    if (id >= CatBase && id < CatBase + kCats) { custCat_ = id - CatBase; tabManual_ = false; return true; }
    if (id >= OptBase && id < OptBase + 12) {
      const int i = id - OptBase;
      switch (custCat_) { case 0: l.helmet = i; break; case 1: l.chest = i; break; case 2: l.shoulderL = i; break; case 3: l.shoulder = i; break; case 4: l.knee = i; break; case 5: l.pack = i; break; case 6: l.emblem = i; break; default: break; }
      setLoadout(l);
      return true;
    }
    if (id >= SwC1 && id < SwC1 + 20 && (size_t)(id - SwC1) < cdata_.colors.size()) { l.c1 = cdata_.colors[(size_t)(id - SwC1)].rgb; setLoadout(l); return true; }
    if (id >= SwC2 && id < SwC2 + 20 && (size_t)(id - SwC2) < cdata_.colors.size()) { l.c2 = cdata_.colors[(size_t)(id - SwC2)].rgb; setLoadout(l); return true; }
    if (id >= SwV && id < SwV + 20 && (size_t)(id - SwV) < cdata_.visors.size()) { l.visor = l.ec = cdata_.visors[(size_t)(id - SwV)].rgb; setLoadout(l); return true; }
    if (id >= SwE && id < SwE + 20 && (size_t)(id - SwE) < cdata_.visors.size()) { l.ec = cdata_.visors[(size_t)(id - SwE)].rgb; setLoadout(l); return true; }
    if (id >= FinBase && id < FinBase + 3 && (size_t)(id - FinBase) < cdata_.finishes.size()) { l.fin = id - FinBase; setLoadout(l); return true; }
    if (id == Rand) { l = randomLoadout(cdata_, brng_); setLoadout(l); return true; }
    if (id == Reset) { setLoadout(cdata_.defaults); return true; }
    if (id == Done) { screen_ = Screen::Menu; return true; }
    return false;
  }
  if (screen_ == Screen::Armory) {
    if (id == ArmBack) { handleBack(); return true; }
    if (armView_ == 0 && (id == CardChange || id == CardChange + 1)) { armTarget_ = id - CardChange; armView_ = 1; return true; }
    if (armView_ == 0 && (id == CardCustom || id == CardCustom + 1)) {
      armTarget_ = id - CardCustom;
      const std::string k = loadoutKey(armTarget_);
      for (size_t i = 0; i < pw_.list.size(); ++i) if (pw_.list[i].key == k) armWeapon_ = (int)i;
      armView_ = 2; return true;
    }
    if (armView_ == 1 && id >= PickBase && id < PickBase + 8 && (size_t)(id - PickBase) < pw_.list.size()) {  // como setSlot de armory.js: si ya estaba en la otra ranura se intercambian
      const std::string k = pw_.list[(size_t)(id - PickBase)].key, o0 = loadoutKey(0), o1 = loadoutKey(1);
      std::string& mine = armTarget_ == 0 ? set_.loP : set_.loS; std::string& other = armTarget_ == 0 ? set_.loS : set_.loP;
      const std::string& oldMine = armTarget_ == 0 ? o0 : o1; const std::string& oldOther = armTarget_ == 0 ? o1 : o0;
      mine = k; other = oldOther == k ? oldMine : oldOther;
      if (!prefFile_.empty()) saveSettings(prefFile_, set_);
      armView_ = 0; return true;
    }
    if (id == EquipHere) {
      std::string& mine = armTarget_ == 0 ? set_.loP : set_.loS; std::string& other = armTarget_ == 0 ? set_.loS : set_.loP;
      const std::string k = pw_.list[(size_t)armWeapon_].key, om = loadoutKey(armTarget_), oo = loadoutKey(1 - armTarget_);
      mine = k; other = oo == k ? om : oo;
      if (!prefFile_.empty()) saveSettings(prefFile_, set_);
      armView_ = 0; return true;
    }
    if (id >= WpnBase && id < WpnBase + 8) { armWeapon_ = id - WpnBase; return true; }
    if (id >= SlotBase && id < SlotBase + kAttSlots) { armSlot_ = id - SlotBase; return true; }
    const std::string& key = pw_.list[(size_t)armWeapon_].key;
    if (id >= ArmOpt && id < ArmOpt + 10) {
      const auto* opts = adata_.optionsOf(key, armSlot_);
      if (opts && (size_t)(id - ArmOpt) < opts->size()) { AttachCfg c = armoryCfg(key); c.opt[armSlot_] = (*opts)[(size_t)(id - ArmOpt)]; setArmoryCfg(key, c); }
      return true;
    }
    if (id == ArmReset) { setArmoryCfg(key, adata_.defaultCfg(key)); return true; }
  }
  return false;
}

/* ---------- dibujo ---------- */

void Game::drawCustom() {
  Renderer& r = renderer_;
  const float W = (float)r.width(), H = (float)r.height(), k = uiDesignH(W, H) / 720.0f, a = uiDesignH(W, H) / 400.0f;
  using namespace ui;
  if (screen_ == Screen::Customize) {
    const float px = W - 742 * k, pw = 704 * k, py = 15 * k, ph = 690 * k;
    fill(box(px, py, pw, ph), hex(0x0b1117, 0.82f), hex(0x0b1117, 0.9f));
    stroke(box(px, py, pw, ph), std::max(1.0f, 1.3f * k), col::line);
    const float hy = 38 * k, dx = px + 40 * k, d = 20 * k;
    const float pts[8] = {dx, hy - d, dx + d, hy, dx, hy + d, dx - d, hy};
    for (int i = 0; i < 4; ++i) line(pts[i * 2], pts[i * 2 + 1], pts[((i + 1) % 4) * 2], pts[((i + 1) % 4) * 2 + 1], 2.2f * k, col::ink);
    disc(dx, hy, 4.5f * k, col::ink, col::ink);
    const float tw = textWidth(Semi, 36 * k, "ARMADURA", 6.5f * k);
    textIn(Semi, 36 * k, px + 78 * k, 400 * k, hy, "ARMADURA", col::ink, Left, 6.5f * k, false);
    textIn(Reg, 22 * k, px + 78 * k + tw + 28 * k, 300 * k, hy + 6 * k, upper(kCatNames[custCat_]), col::dim, Left, 4 * k, false);
    rect(px, 69 * k, pw, std::max(1.0f, 1.5f * k), alpha(col::ink, 0.3f));
    rect(px, 116 * k, pw, std::max(1.0f, k), alpha(col::ink, 0.22f));
    rect(px, 604 * k, pw, std::max(1.0f, k), alpha(col::ink, 0.22f));
    if (!spinDrag_ && std::fabs(custSpin_) < 0.01f)  // pista hasta que se gira por primera vez
      textIn(Semi, 17 * k, 0, px, 690 * k, "\xE2\x80\xB9  ARRASTRA PARA GIRAR  \xE2\x80\xBA", alpha(col::ink, 0.55f + 0.25f * std::sin(menuT_ * 2.0f)), Center, 3 * k, false);
    if (custCat_ == 7) {
      const float sz = 40 * k, g = 12 * k, top = 132 * k, gh = 30 * k + (float)(((int)cdata_.colors.size() + 8) / 9) * (sz + g) + 8 * k;
      textIn(Semi, 18 * k, px + 22 * k, 300 * k, top + 6 * k, "COLOR PRIMARIO", col::dim, Left, 3 * k, false);
      textIn(Semi, 18 * k, px + 22 * k, 300 * k, top + gh + 6 * k, "COLOR SECUNDARIO", col::dim, Left, 3 * k, false);
      textIn(Semi, 18 * k, px + 22 * k, 300 * k, top + 2 * gh + 6 * k, "COLOR DEL VISOR", col::dim, Left, 3 * k, false);
      if (!cdata_.finishes.empty()) textIn(Semi, 18 * k, px + 22 * k, 300 * k, top + 2 * gh + 90 * k, "ACABADO", col::dim, Left, 3 * k, false);
    }
    return;
  }
  // ----- Armero -----
  const float bar = 38 * a, hair = std::max(1.0f, 0.8f * a);
  if (armView_ != 2) rectV(0, 0, W, H, hex(0x1d2733), hex(0x090c10));  // inicio y elección: fondo liso de la web (radial #1d2733 -> #090c10)
  rectV(0, 0, W, bar, hex(0x060504, 0.86f), hex(0x060504, 0.6f));
  rect(0, bar - hair, W, hair, alpha(col::white, 0.13f));
  textIn(Semi, 10.5f * a, 14 * a, 90 * a, bar * 0.5f, "\xE2\x80\xB9 ATR\xC3\x81S", col::ink2, Left, 1.2f * a, false);
  rect(86 * a, bar * 0.5f - 7 * a, hair, 14 * a, alpha(col::white, 0.13f));
  const float tw0 = textWidth(Semi, 11 * a, "EQUIPAMIENTO", 1.8f * a);
  textIn(Semi, 11 * a, 94 * a, 200 * a, bar * 0.5f, "EQUIPAMIENTO", col::ink2, Left, 1.8f * a, false);
  textIn(Reg, 8.6f * a, 94 * a + tw0 + 8 * a, 260 * a, bar * 0.5f, armView_ == 0 ? "ELIGE QU\xC3\x89 LLEVAS A LA PARTIDA" : armView_ == 2 ? "ACCESORIOS Y ESTAD\xC3\x8DSTICAS" : "", col::mut, Left, 1.2f * a, false);
  auto chipsOf = [&](const WeaponDef& d, float x, float y, float maxX) {
    const AttachCfg c = armoryCfg(d.key), df = adata_.defaultCfg(d.key);
    int slots2[kAttSlots]; const int n2 = adata_.slotsOf(d.key, slots2);
    int shown = 0, mods = 0;
    for (int i = 0; i < n2; ++i) {
      const int sl = slots2[i];
      const bool mod = sl == 0 ? c.opt[sl] != df.opt[sl] : (c.opt[sl] != "none" && c.opt[sl] != "std" && !c.opt[sl].empty());
      if (!mod) continue;
      ++mods;
      const AttachOpt* o = adata_.find(sl, c.opt[sl]);
      if (!o || shown >= 3) continue;
      const char* t = ui::upper(o->name.c_str());
      const float w = textWidth(Semi, 7.4f * a, t, 0.5f * a) + 12 * a;
      if (x + w > maxX) continue;
      fill(box(x, y, w, 14 * a), alpha(col::hl, 0.12f)); stroke(box(x, y, w, 14 * a), hair, alpha(col::hl, 0.5f));
      textIn(Semi, 7.4f * a, x, w, y + 7 * a, t, hex(0xf0c98c), Center, 0.5f * a, true);
      x += w + 4 * a; ++shown;
    }
    if (!mods) {
      const float w = textWidth(Semi, 7.4f * a, "SIN ACCESORIOS", 0.5f * a) + 12 * a;
      stroke(box(x, y, w, 14 * a), hair, alpha(col::white, 0.13f));
      textIn(Semi, 7.4f * a, x, w, y + 7 * a, "SIN ACCESORIOS", col::mut, Center, 0.5f * a, true);
    }
  };
  if (armView_ == 0) {
    const float bx0 = 14 * a, gap = 8 * a, cw = (W - 2 * bx0 - 2 * gap) / 3.0f, cy = 46 * a, ch = H - cy - 12 * a;
    for (int c = 0; c < 3; ++c) {
      const float x = bx0 + (float)c * (cw + gap);
      fill(box(x, cy, cw, ch), hex(0x28323e, 0.75f), hex(0x10141a, 0.85f));
      stroke(box(x, cy, cw, ch), hair, alpha(col::white, 0.13f));
      fill(box(x, cy, cw, 2.2f * a), c == 2 ? hex(0x6f8f6a) : col::hl);
      const Color lc = c == 2 ? hex(0x9dc196) : col::hl;
      textIn(Bold, 8.6f * a, x + 10 * a, cw, cy + 14 * a, c == 0 ? "PRINCIPAL" : c == 1 ? "SECUNDARIA" : "GRANADA", lc, Left, 1.8f * a, false);
      if (c < 2) {
        const WeaponDef* d = pw_.find(loadoutKey(c));
        if (!d) continue;
        icon(iconOf(d->key), x + cw * 0.06f, cy + 24 * a, cw * 0.88f, ch - 24 * a - 124 * a, alpha(col::ink2, 0.95f));
        textIn(Bold, 16 * a, x + 10 * a, cw - 20 * a, cy + ch - 94 * a, ascii(d->name), col::ink2, Left, 1.1f * a, true);
        textIn(Reg, 8 * a, x + 10 * a, cw - 20 * a, cy + ch - 79 * a, typeEs(d->type), col::mut, Left, 0.4f * a, true);
        chipsOf(*d, x + 10 * a, cy + ch - 68 * a, x + cw - 10 * a);
      } else {
        icon("grenade", x + cw * 0.3f, cy + 24 * a, cw * 0.4f, ch - 24 * a - 124 * a, hex(0xcfd8c9));
        textIn(Bold, 14 * a, x + 10 * a, cw - 20 * a, cy + ch - 94 * a, "GRANADA DE FRAGMENTACI\xC3\x93N", col::ink2, Left, 0.8f * a, true);
        textIn(Reg, 8 * a, x + 10 * a, cw - 20 * a, cy + ch - 79 * a, "Explosi\xC3\xB3n en \xC3\xA1rea tras 2,5 s. Cuenta con 2.", col::mut, Left, 0.2f * a, true);
        const float w = textWidth(Semi, 7.4f * a, "TIPO \xC3\x9ANICO", 0.5f * a) + 12 * a;
        stroke(box(x + 10 * a, cy + ch - 68 * a, w, 14 * a), hair, alpha(col::white, 0.13f));
        textIn(Semi, 7.4f * a, x + 10 * a, w, cy + ch - 61 * a, "TIPO \xC3\x9ANICO", col::mut, Center, 0.5f * a, true);
      }
    }
    return;
  }
  if (armView_ == 1) {
    textIn(Bold, 14 * a, 14 * a, W, 58 * a, armTarget_ == 0 ? "ELEGIR ARMA PRINCIPAL" : "ELEGIR ARMA SECUNDARIA", col::ink2, Left, 1.6f * a, false);
    const int n = (int)std::min<size_t>(pw_.list.size(), 8);
    const float bx0 = 14 * a, gap = 8 * a, gw = (W - 2 * bx0 - 3 * gap) / 4.0f, gh = 96 * a, gy = 78 * a;
    const std::string cur = loadoutKey(armTarget_);
    for (int i = 0; i < n; ++i) {
      const WeaponDef& d = pw_.list[(size_t)i];
      const float x = bx0 + (float)(i % 4) * (gw + gap), y = gy + (float)(i / 4) * (gh + gap);
      const bool on = d.key == cur;
      fill(box(x, y, gw, gh), alpha(col::white, on ? 0.14f : 0.05f));
      stroke(box(x, y, gw, gh), hair, alpha(col::white, 0.13f));
      if (on) fill(box(x, y, 2.4f * a, gh), col::hl);
      icon(iconOf(d.key), x + 10 * a, y + 6 * a, 70 * a, 24 * a, alpha(col::ink2, 0.95f));
      textIn(Bold, 11 * a, x + 10 * a, gw - 16 * a, y + 41 * a, ascii(d.name), col::ink2, Left, 0.8f * a, true);
      textIn(Reg, 7.4f * a, x + 10 * a, gw - 16 * a, y + 52 * a, typeEs(d.type), col::mut, Left, 0.2f * a, true);
      float b0[kStatCount]; statBars(adata_.apply(weapons_.list[(size_t)i], armoryCfg(d.key)), b0);
      static const char* const kN[3] = {"DA\xC3\x91O", "ALCANCE", "CADENCIA"}; static const int kI[3] = {0, 1, 4};
      for (int q = 0; q < 3; ++q) {
        const float by = y + 61 * a + (float)q * 11 * a;
        textIn(Semi, 6.4f * a, x + 10 * a, 50 * a, by + 3 * a, kN[q], col::mut, Left, 0.6f * a, false);
        fill(box(x + 58 * a, by + 1 * a, gw - 70 * a, 3.4f * a), alpha(col::white, 0.1f));
        fill(box(x + 58 * a, by + 1 * a, (gw - 70 * a) * b0[kI[q]] / 100.0f, 3.4f * a), hex(0xd9d3c7));
      }
    }
    return;
  }
  // mesa de trabajo: botón de equipar (naranja con esquina cortada) y tarjeta de accesorios
  {
    const float ex = W - 14 * a - 196 * a, ey = 2 * a, ew = 196 * a, eh = 34 * a, c = 6 * a;
    fill(box(ex, ey, ew, eh), col::hl);
    textIn(Bold, 9.6f * a, ex, ew, ey + eh * 0.5f, armTarget_ == 0 ? "EQUIPAR COMO PRINCIPAL" : "EQUIPAR COMO SECUNDARIA", col::dark, Center, 1.2f * a, true);
    (void)c;
  }
  const float pw = 268 * a, px = W - 14 * a - pw, py = 43 * a, ph = H - py - 6 * a;
  fill(box(px, py, pw, ph), hex(0x0e1218, 0.9f), hex(0x0a0d12, 0.94f));
  stroke(box(px, py, pw, ph), std::max(1.0f, 0.9f * a), alpha(col::white, 0.16f));
  const WeaponDef& w = pw_.list[(size_t)armWeapon_];
  textIn(Semi, 17 * a, px + 8 * a, 150 * a, 60 * a, ascii(w.shortName), col::ink2, Left, 2.2f * a, true);
  textIn(Reg, 9.5f * a, px + pw - 150 * a - 8 * a, 150 * a, 64 * a, typeEs(w.type), col::mut, Right, 0.8f * a, true);
  float base[kStatCount], cur[kStatCount];
  statBars(adata_.apply(weapons_.list[(size_t)armWeapon_], adata_.defaultCfg(w.key)), base);
  statBars(w, cur);
  const float cwid = (pw - 16 * a - 10 * a) * 0.5f;
  for (int i = 0; i < kStatCount; ++i) {
    const float bx = px + 8 * a + (float)(i % 2) * (cwid + 10 * a), by = (81.0f + (float)(i / 2) * 19.4f) * a;
    textIn(Reg, 8.6f * a, bx, cwid, by, kStatEs[i], col::ink2, Left, 1.3f * a, false);
    const float lo = std::min(base[i], cur[i]) / 100.0f, hi = std::max(base[i], cur[i]) / 100.0f, bh = 3.4f * a, yy = by + 9 * a;
    fill(box(bx, yy, cwid, bh), alpha(col::white, 0.11f));
    fill(box(bx, yy, cwid * lo, bh), alpha(col::ink2, 0.9f));
    const int dlt = (int)std::lround(cur[i] - base[i]);
    if (dlt != 0) {
      const bool up = dlt > 0;
      fill(box(bx + cwid * lo, yy, cwid * (hi - lo), bh), up ? col::good : col::bad);
      char b[24]; std::snprintf(b, sizeof b, "%s%d", up ? "+" : "\xE2\x88\x92", std::min(std::abs(dlt), 999));
      textIn(Semi, 8.6f * a, bx, cwid, by, b, up ? col::good : col::bad, Right, 0, false);
    }
  }
  rect(px + 6 * a, 137 * a, pw - 12 * a, std::max(1.0f, 0.7f * a), alpha(col::white, 0.14f));
  const AttachCfg cfg = armoryCfg(w.key);
  const AttachOpt* o = adata_.find(armSlot_, cfg.opt[armSlot_]);
  int slots[kAttSlots];
  const int ns = adata_.slotsOf(w.key, slots);
  const float sy = (ns > 4 ? 142 + 2 * 25 : 142 + 25) * a + 8 * a;
  textIn(Semi, 11.5f * a, px + 8 * a, 140 * a, sy, ascii(adata_.slotName[armSlot_]), col::ink2, Left, 2.2f * a, false);
  if (o) textIn(Reg, 9.6f * a, px + pw - 8 * a - 120 * a, 120 * a, sy, o->name.c_str(), col::hl, Right, 0.3f * a, true);
  textIn(Semi, 15.5f * a, 179 * a, W - 179 * a - 282 * a, 385 * a, ascii(w.name), col::ink2, Center, 3.3f * a, true);
}

void Game::drawPreview3D(const CameraView& cam) {
  Renderer& r = renderer_;
  if (screen_ == Screen::Armory && armView_ != 2) return;
  const Vec3 f = forwardFromAngles(cam.yaw, 0);
  if (screen_ == Screen::Armory) {
    const WeaponDef& d = pw_.list[(size_t)armWeapon_];
    const WeaponModel* wm = wmodelPlayer(&d);
    if (shop_.gpu >= 0) {
      Mat4 Z = Mat4::identity(); Z.m[10] = -1;
      Mat4 bones[4] = {Z, Z, Z, Z};
      ModelPal pal[8];
      // colores de la web (armoryScene.js) ya iluminados: sala, madera, tapete, verde, cartón, latón, acero, bombilla (orden de materiales del .glb)
      static const float kShop[8][3] = {{0.16f, 0.20f, 0.26f}, {0.50f, 0.34f, 0.22f}, {0.30f, 0.34f, 0.20f}, {0.62f, 0.50f, 0.30f}, {0.32f, 0.45f, 0.62f}, {0.42f, 0.47f, 0.54f}, {0.95f, 0.62f, 0.20f}, {1, 1, 1}};
      for (int i = 0; i < 8; ++i) { pal[i] = shop_.pal[i]; if (pal[i].emit < 0.5f) { pal[i].r = kShop[i][0]; pal[i].g = kShop[i][1]; pal[i].b = kShop[i][2]; } }
      r.drawModel(shop_.gpu, bones, 4, pal, 8, {0, 0, 0}, 0);
    }
    if (!wm) return;
    const float len = std::max(0.3f, wm->bmax.z - wm->bmin.z), sc = clampf(2.1f / len, 1.6f, 3.2f);
    const float yaw = -1.5708f + std::sin(menuT_ * 0.5f) * 0.35f;
    const Vec3 c{(wm->bmin.x + wm->bmax.x) * 0.5f, wm->bmin.y, (wm->bmin.z + wm->bmax.z) * 0.5f};
    Mat4 base = mul(makeTRS({0, 0.004f, -0.05f}, 0, yaw, 0, 1.0f), makeTRS({-c.x * sc, -c.y * sc, c.z * sc}, 0, 0, 0, sc));
    drawWeaponGlb(r, *wm, base, rgbOf(lo_.c1), 0, false, 0);
    return;
  }
  if (!soldierOk_ || prevGpu_ < 0) return;
  rebuildBotModels();
  const Vec3 rgt = normalize(cross(f, Vec3{0, 1, 0}));
  const bool orbit = sceneOrbit();
  const float side = -1.25f;
  // menú principal: el soldado posa en el `showcase` del mapa y mira a +z de Babylon (la cámara es la que gira, como en la web)
  const Vec3 pos = orbit ? map_.showcase : cam.eye + f * 3.0f + rgt * side + Vec3{0, -1.15f, 0};
  const WeaponDef* wd = pw_.find("rifle");
  const WeaponModel* wm = wmodelPlayer(wd);
  SoldierPose sp;
  const float dt = 1.0f / 60.0f;
  animateSoldier(prevRig_, soldier_, wm, "rifle", dt, pos, orbit ? 0.0f : cam.yaw + 3.14159f + menuT_ * 0.7f, sp, sout_);
  ModelPal pal[8];
  fillPal(pal, lo_);
  r.setEmblem(lo_.emblem);
  setSoldierLook(r, lo_);
  r.drawModel(prevGpu_, sout_.bones, SoldierModel::kJoints, pal, 8, {0, 0, 0}, 0);
  r.resetModelLook();
  r.setEmblem(-1);
  if (wm) {
    float magY, slideZ; bool magHide;
    weaponAnim(0, 0, magY, magHide, slideZ);
    Mat4 Z = Mat4::identity(); Z.m[10] = -1;
    drawWeaponGlb(r, *wm, mul(sout_.weapon, Z), rgbOf(lo_.c1), magY, magHide, slideZ);
  }
}

}  // namespace av
