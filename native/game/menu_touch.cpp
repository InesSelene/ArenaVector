// Editor de los controles táctiles: se arrastra cada botón a su sitio y se cambia su tamaño, la opacidad, el FUEGO izquierdo y cómo funciona MIRA.
#include "menu_touch.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "game.h"
#include "hud.h"
#include "touch_input.h"
#include "ui.h"

namespace av {

namespace {
enum Id { SizeDown = kOpenHudEdit + 1, SizeUp, OpacityDown, OpacityUp, LeftFire, AdsMode, Reset, Done };
constexpr float kPanelW = 372, kPanelH = 164;
}  // namespace

void Game::openHudEdit(int selected) {
  if (screen_ != Screen::HudEdit) hudBack_ = screen_ == Screen::Paused ? Screen::Paused : Screen::Settings;
  screen_ = Screen::HudEdit;
  edSel_ = touchEditable(selected) ? selected : -1;
  edDrag_ = false;
}

void Game::setTouchConfig(const std::string& text) { set_.hud = text; touchCfg_ = touchConfigFromString(text); }

void Game::saveTouchConfig() {
  set_.hud = touchConfigToString(touchCfg_);
  if (!prefFile_.empty()) saveSettings(prefFile_, set_);
}

void Game::layoutHudEdit() {
  const float W = (float)renderer_.width(), H = (float)renderer_.height();
  layoutTouchHud(ed_, W, H, insets_, touchCfg_);
  uiN_ = 0;
  if (edDrag_ && edMoved_) return;  // mientras se arrastra se quita el panel: se ve toda la pantalla
  const float s = ed_.unit, x0 = W * 0.5f - kPanelW * 0.5f * s, y0 = std::max(8 * s, insets_.t);
  auto add = [&](float x, float y, float w, const char* label, int id, bool sel, int kind) {
    UiBtn b; b.x = x0 + x * s; b.y = y0 + y * s; b.w = w * s; b.h = 28 * s; b.label = label; b.id = id; b.sel = sel; b.kind = kind;
    ui_[uiN_++] = b;
  };
  static char size[16], op[16];
  if (edSel_ >= 0) std::snprintf(size, sizeof size, "%d%%", (int)std::lround(touchCfg_.item[edSel_].scale * 100));
  else {
    float sum = 0; int n = 0;
    for (int i = 0; i < kTouchItems; ++i) if (touchEditable(i)) { sum += touchCfg_.item[i].scale; ++n; }
    std::snprintf(size, sizeof size, "%d%%", (int)std::lround(sum / (float)n * 100));
  }
  std::snprintf(op, sizeof op, "%d%%", (int)std::lround(touchCfg_.opacity * 100));
  add(12, 50, 40, "−", SizeDown, false, KChip); add(52, 50, 84, size, 0, false, KText); add(136, 50, 40, "+", SizeUp, false, KChip);
  add(196, 50, 40, "−", OpacityDown, false, KChip); add(236, 50, 84, op, 0, false, KText); add(320, 50, 40, "+", OpacityUp, false, KChip);
  add(12, 90, 164, touchCfg_.leftFire ? "FUEGO IZQUIERDO: SÍ" : "FUEGO IZQUIERDO: NO", LeftFire, touchCfg_.leftFire, KChip);
  add(196, 90, 164, touchCfg_.adsHold ? "MIRA: MANTENER" : "MIRA: TOCAR", AdsMode, touchCfg_.adsHold, KChip);
  add(12, 126, 164, "RESTABLECER", Reset, false, KChip); add(196, 126, 164, "LISTO", Done, true, KChip);
}

void Game::hudEditInput(const InputState& in) {
  const float W = (float)renderer_.width(), H = (float)renderer_.height();
  if (in.uiTap && !edDrag_) {
    for (int i = 0; i < uiN_; ++i) if (ui_[i].id && in.uiX >= ui_[i].x && in.uiX <= ui_[i].x + ui_[i].w && in.uiY >= ui_[i].y && in.uiY <= ui_[i].y + ui_[i].h) return;  // lo atiende uiAction
    TouchHud t = ed_;
    t.btn[BtnPause].visible = t.btn[BtnBoard].visible = false;
    t.btn[BtnPickup].visible = true;
    int hit = touchHitButton(t, in.uiX, in.uiY);
    const float dx = in.uiX - t.hintX, dy = in.uiY - t.hintY;
    if (hit < 0 && dx * dx + dy * dy < t.hintR * t.hintR) hit = kTouchJoy;
    edSel_ = hit;
    if (hit < 0) return;
    const float cx = hit == kTouchJoy ? t.hintX : t.btn[hit].x, cy = hit == kTouchJoy ? t.hintY : t.btn[hit].y;
    edDrag_ = true; edMoved_ = false; edX0_ = in.uiX; edY0_ = in.uiY; edDX_ = cx - in.uiX; edDY_ = cy - in.uiY;
  }
  if (!edDrag_) return;
  if (std::fabs(in.uiX - edX0_) + std::fabs(in.uiY - edY0_) > 6 * ed_.unit) edMoved_ = true;
  if (edMoved_) {
    touchMoveItem(touchCfg_, edSel_, in.uiX + edDX_, in.uiY + edDY_, W, H, insets_);
    layoutTouchHud(ed_, W, H, insets_, touchCfg_);  // limita a la zona segura; se guarda el sitio donde se ve
    touchMoveItem(touchCfg_, edSel_, edSel_ == kTouchJoy ? ed_.hintX : ed_.btn[edSel_].x, edSel_ == kTouchJoy ? ed_.hintY : ed_.btn[edSel_].y, W, H, insets_);
  }
  if (!in.uiHeld || in.uiRelease) { if (edMoved_) saveTouchConfig(); edDrag_ = false; }
}

bool Game::hudEditAction(int id) {
  if (id == kOpenHudEdit) { openHudEdit(); return true; }
  if (screen_ != Screen::HudEdit) return false;
  auto resize = [&](float d) {
    for (int i = 0; i < kTouchItems; ++i)
      if (touchEditable(i) && (edSel_ < 0 || i == edSel_)) touchCfg_.item[i].scale = std::max(0.7f, std::min(1.5f, std::round((touchCfg_.item[i].scale + d) * 20) / 20));
  };
  switch (id) {
    case SizeDown: resize(-0.05f); break;
    case SizeUp: resize(0.05f); break;
    case OpacityDown: touchCfg_.opacity = std::max(0.3f, touchCfg_.opacity - 0.1f); break;
    case OpacityUp: touchCfg_.opacity = std::min(1.0f, touchCfg_.opacity + 0.1f); break;
    case LeftFire: touchCfg_.leftFire = !touchCfg_.leftFire; if (!touchCfg_.leftFire && edSel_ == BtnFireL) edSel_ = -1; break;
    case AdsMode: touchCfg_.adsHold = !touchCfg_.adsHold; break;
    case Reset: touchCfg_ = TouchConfig{}; edSel_ = -1; break;
    case Done: handleBack(); return true;
    default: return false;
  }
  saveTouchConfig();
  return true;
}

void Game::drawHudEdit() {
  using namespace ui;
  const float W = (float)renderer_.width(), H = (float)renderer_.height(), s = ed_.unit;
  setAlpha(1); setOffset(0, 0);
  rect(0, 0, W, H, hex(0x04080d, 0.5f));
  const bool panel = !(edDrag_ && edMoved_);
  const float x0 = W * 0.5f - kPanelW * 0.5f * s, y0 = std::max(8 * s, insets_.t);
  if (panel) {
    fill(box(x0, y0, kPanelW * s, kPanelH * s, 5 * s), hex(0x0a1420, 0.93f));
    stroke(box(x0, y0, kPanelW * s, kPanelH * s, 5 * s), std::max(1.0f, s), hex(0x3fe0ff, 0.45f));
    textIn(Semi, 12 * s, x0 + 12 * s, (kPanelW - 24) * s, y0 + 15 * s, "Arrastra un control para moverlo. Tócalo para elegirlo.", col::ink, Center, 0, true);
    char b[48];
    std::snprintf(b, sizeof b, "TAMAÑO: %s", edSel_ < 0 ? "TODOS" : touchItemName(edSel_));
    textIn(Semi, 11 * s, x0 + 12 * s, 164 * s, y0 + 39 * s, b, col::acc, Center, 0.8f * s, true);
    textIn(Semi, 11 * s, x0 + 196 * s, 164 * s, y0 + 39 * s, "OPACIDAD", col::acc, Center, 0.8f * s, true);
  }
  drawTouchControls(renderer_, ed_, edSel_);
  if (!panel) return;
  for (int i = 0; i < uiN_; ++i) {
    const UiBtn& b = ui_[i];
    const bool lit = b.sel || (b.id && b.id == pressId_ && menuT_ - pressT_ < 0.18f), step = b.w < 50 * s;
    if (b.kind == KText) { textIn(Semi, 15 * s, b.x, b.w, b.y + b.h * 0.5f, b.label, col::ink, Center); continue; }
    fill(box(b.x, b.y, b.w, b.h, 3 * s), lit ? hex(0x1f6f8c, 0.95f) : hex(0x16283a, 0.95f));
    stroke(box(b.x, b.y, b.w, b.h, 3 * s), std::max(1.0f, s), hex(0x3fe0ff, lit ? 0.9f : 0.35f));
    textIn(Semi, (step ? 18 : 11.5f) * s, b.x + 4 * s, b.w - 8 * s, b.y + b.h * 0.5f, b.label, col::white, Center, step ? 0 : 0.6f * s, true);
  }
}

}  // namespace av
