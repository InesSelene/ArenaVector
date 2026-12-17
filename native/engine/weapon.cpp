#include "weapon.h"

#include <algorithm>
#include <cmath>

namespace av {

static const std::vector<float> kDefaultPat = {0, 0.5f, 0.9f, 0.6f, 0.1f, -0.5f, -0.9f, -0.6f, -0.2f, 0.35f};

void WeaponState::init(const WeaponTable& t) {
  pat_ = t.recoilPattern.empty() ? &kDefaultPat : &t.recoilPattern;
  slots_[0] = slots_[1] = WeaponSlot{};
  for (int i = 0; i < 2 && i < (int)t.startKeys.size(); ++i) {
    const WeaponDef* d = t.find(t.startKeys[i]);
    if (d) equip(i, d, d->mag, d->reserve);
  }
  cur_ = 0; fireT_ = burstT_ = reloadT_ = chargeT_ = ads_ = 0; swapT_ = 1; burstLeft_ = 0; overheated_ = false;
  rcP_ = rcY_ = bloom_ = kick_ = 0;
}

void WeaponState::equip(int slot, const WeaponDef* d, int ammo, int reserve) {
  slots_[slot] = WeaponSlot{d, ammo, reserve, 0};
  if (slot == cur_) { cancelAction(); ads_ = 0; swapT_ = 0; fireT_ = kSwapTime; }
}

void WeaponState::cancelAction() {
  reloadT_ = 0; chargeT_ = 0; burstLeft_ = 0; overheated_ = false;
}

void WeaponState::swapWeapon() {
  if (!slots_[1 - cur_].def) return;
  cancelAction();
  cur_ = 1 - cur_;
  ads_ = 0; swapT_ = 0; fireT_ = kSwapTime;
}

bool WeaponState::addAmmo(const WeaponDef* d, int amount) {
  for (auto& s : slots_) {
    if (s.def != d) continue;
    if (d->hasHeat) return false;
    int cap = ammoCap(*d);
    if (s.reserve >= cap) return false;
    s.reserve = std::min(cap, s.reserve + amount);
    return true;
  }
  return false;
}

bool WeaponState::startReload(WeaponEvents* ev) {
  WeaponSlot& s = slots_[cur_];
  if (!s.def || reloadT_ > 0 || chargeT_ > 0) return false;
  const WeaponDef& w = *s.def;
  if (w.hasHeat) { if (s.heat < 0.15f) return false; }
  else if (s.ammo >= w.mag || s.reserve <= 0) return false;
  reloadT_ = reloadDur_ = w.reload * (s.ammo > 0 ? 0.9f : 1.0f);
  ads_ = std::min(ads_, 0.3f);
  burstLeft_ = 0;
  if (ev) ev->reloadStarted = true;
  return true;
}

float WeaponState::spread(float speed, bool grounded) const {
  const WeaponSlot& s = slots_[cur_];
  if (!s.def) return 0;
  const WeaponDef& w = *s.def;
  float base = w.spread + (w.adsSpread - w.spread) * ads_;
  return base + bloom_ * (1 - ads_ * 0.5f) + (speed / 7.2f) * 0.008f * (1 - ads_) + (grounded ? 0.0f : 0.014f);
}

Vec3 WeaponState::jitter(const Vec3& d, float sp) {
  if (sp <= 0) return d;
  Vec3 r{d.x + (rng.uni() - 0.5f) * sp * 2, d.y + (rng.uni() - 0.5f) * sp * 2, d.z + (rng.uni() - 0.5f) * sp * 2};
  return normalize(r);
}

void WeaponState::kickView(const WeaponDef& w) {
  const float f = 1 - ads_ * 0.35f;
  const std::vector<float>& pat = pat_ ? *pat_ : kDefaultPat;
  const size_t i = (size_t)(shotIdx_++) % pat.size();
  shotIdxT_ = 0.38f;
  rcP_ = std::min(0.22f, rcP_ + w.rcV * f * (0.85f + rng.uni() * 0.3f));
  rcY_ = clampf(rcY_ + w.rcH * f * (pat[i] + (rng.uni() - 0.5f) * 0.4f), -0.12f, 0.12f);
  bloom_ = std::min(0.05f, bloom_ + w.rcBloom);
}

void WeaponState::emptyClick(WeaponEvents& ev) {
  if (fireT_ > 0) return;
  fireT_ = 0.25f;
  ev.emptyClick = true;
  if (slots_[cur_].reserve > 0) startReload(&ev);
}

void WeaponState::afterShot(bool inBurst, WeaponEvents& ev) {
  WeaponSlot& s = slots_[cur_];
  const WeaponDef& w = *s.def;
  ++ev.shots; ++totalShots_;
  if (w.type == "charge") --s.ammo;
  if (!inBurst) fireT_ += w.rate;
  if (w.hasHeat) {
    s.heat += w.heatPerShot * (w.rate / 0.05f);
    if (s.heat >= w.heatOver) { s.heat = 1; overheated_ = true; ev.overheated = true; }
  }
  kick_ = std::min(1.0f, kick_ + (w.pellets > 1 || w.dmg > 50 ? 0.9f : (w.type == "beam" ? 0.02f : 0.2f)));
  kickView(w);
}

bool WeaponState::tickFire(float dt, bool trig, bool edge, bool busy, WeaponEvents& ev) {
  WeaponSlot& s = slots_[cur_];
  const WeaponDef& W = *s.def;
  const bool empty = !W.hasHeat && s.ammo <= 0;
  if (W.type == "charge") {  // el riel se carga mientras se mantiene pulsado
    if (trig && !busy && fireT_ <= 0 && !empty && !needRelease_) {
      if (chargeT_ == 0) ev.chargeStarted = true;
      chargeT_ += dt;
      if (chargeT_ >= W.charge) { chargeT_ = 0; afterShot(false, ev); needRelease_ = true; }
    } else { chargeT_ = 0; if (trig && empty && edge && !busy) emptyClick(ev); }
    return false;
  }
  if (burstLeft_ > 0 && burstT_ <= 0 && !busy) {
    if (s.ammo > 0) { --s.ammo; burstT_ += W.burstGap; --burstLeft_; afterShot(true, ev); return true; }
    burstLeft_ = 0;
    return false;
  }
  if (!trig || busy || fireT_ > 0) { if (trig && empty && edge && !busy) emptyClick(ev); return false; }
  if (W.type == "auto" || W.type == "beam" || edge) {
    if (W.hasHeat) { if (overheated_) return false; }
    else if (empty) { if (edge || W.type == "auto") emptyClick(ev); return false; }
    if (!W.hasHeat) --s.ammo;
    if (W.type == "burst") { burstLeft_ = W.burst - 1; burstT_ = std::max(burstT_, 0.0f) + W.burstGap; }
    afterShot(false, ev);
    return W.type == "auto" || W.type == "beam";
  }
  return false;
}

void WeaponState::step(float dt, const WeaponInput& in, WeaponEvents& ev) {
  ev = WeaponEvents{};
  if (!slots_[cur_].def) return;
  if (in.swap) { swapWeapon(); ev.swapped = true; }
  if (in.reload) startReload(&ev);
  WeaponSlot& s = slots_[cur_];
  const WeaponDef& W = *s.def;

  swapT_ = std::min(1.0f, swapT_ + dt / kSwapTime);
  // apuntar: no durante la recarga ni al sacar el arma
  const bool wantAds = in.ads && reloadT_ <= 0 && swapT_ >= 0.6f;
  ads_ += ((wantAds ? 1.0f : 0.0f) - ads_) * std::min(1.0f, dt * 11.0f * W.adsK);
  if (std::fabs(ads_ - (wantAds ? 1.0f : 0.0f)) < 0.01f) ads_ = wantAds ? 1.0f : 0.0f;

  // retroceso: recuperación (más lenta mientras dura una ráfaga) y floración
  kick_ = std::max(0.0f, kick_ - dt * 4);
  {
    const float rec = W.rcRec * (shotIdxT_ > 0.2f ? 0.15f : 1.0f), k = std::exp(-rec * dt);
    rcP_ *= k; rcY_ *= k;
    if (rcP_ < 1e-5f) rcP_ = 0;
    bloom_ *= std::exp(-dt * 2.2f);
    shotIdxT_ -= dt;
    if (shotIdxT_ <= 0) shotIdx_ = 0;
  }

  fireT_ = std::max(-0.06f, fireT_ - dt);
  burstT_ = std::max(-0.06f, burstT_ - dt);
  if (reloadT_ > 0) {
    reloadT_ -= dt;
    if (reloadT_ <= 0) {
      reloadT_ = 0;
      if (W.hasHeat) { s.heat = 0; overheated_ = false; }
      else { int take = std::min(W.mag - s.ammo, s.reserve); s.ammo += take; s.reserve -= take; }
      ev.reloadDone = true;
    }
  }

  // gatillo y flanco (con memoria de 0.12 s para que un toque durante la cadencia no se pierda)
  bool trig = in.fire || in.firePressed;
  if (in.firePressed || (in.fire && !prevFire_)) edgeBuf_ = 0.12f; else edgeBuf_ = std::max(0.0f, edgeBuf_ - dt);
  prevFire_ = in.fire;
  if (!trig) needRelease_ = false;
  bool edge = edgeBuf_ > 0 && trig;

  const bool busy = reloadT_ > 0 || swapT_ < 0.8f;
  if (!W.hasHeat && s.ammo <= 0 && s.reserve > 0 && reloadT_ <= 0 && fireT_ <= 0 && burstLeft_ == 0 && chargeT_ == 0 && swapT_ >= 1) startReload(&ev);
  for (int n = 0; n < 3; ++n) {
    bool fired = tickFire(dt, trig, edge, busy, ev);
    if (!fired) break;
    edge = false;
  }
  if (ev.shots) edgeBuf_ = 0;
  // calor: se enfría salvo que se esté disparando
  if (W.hasHeat && !(trig && !overheated_)) {
    s.heat = std::max(0.0f, s.heat - W.heatCool * dt);
    if (overheated_ && s.heat < W.heatResume) overheated_ = false;
  }
}

}  // namespace av
