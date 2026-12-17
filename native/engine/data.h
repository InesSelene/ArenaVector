// Carga de data/weapons.json y data/maps/<id>.json (generados por tools/export-data.mjs).
// Las posiciones de los mapas ya vienen convertidas a mundo nativo (z invertida).
#pragma once
#include <map>
#include <string>
#include <vector>

#include "vmath.h"

namespace av {

/// Un arma de weapons.json. `type`: auto, semi, burst, charge, beam. Con `hasProjectile` dispara proyectiles con daño en área.
struct WeaponDef {
  std::string key, name, shortName, type;
  float dmg = 0, head = 1, rate = 0.1f, reload = 1, spread = 0, adsSpread = 0, adsZoom = 1, range = 100;
  int mag = 0, reserve = 0, pellets = 1;
  int burst = 1;           // disparos por ráfaga (type burst)
  float burstGap = 0.055f; // s entre disparos de la ráfaga
  float charge = 0;        // s de carga antes de disparar (type charge)
  bool hasHeat = false;    // calor en vez de munición (arma de haz)
  float heatPerShot = 0, heatCool = 0, heatOver = 1, heatResume = 0.45f;
  bool hasProjectile = false;
  float projSpeed = 0, projRadius = 0, projLife = 0;
  float rcV = 0, rcH = 0, rcRec = 7, rcBloom = 0;  // retroceso: vertical, lateral, recuperación, floración
  std::string reticle = "dot";
  bool scope = false, shells = false;
  std::string color;  // "#rrggbb" del HUD
  bool start = false;
  /// Color "#rrggbb" como flotantes (gamma).
  Vec3 rgb() const;
};

struct WeaponTable {
  int version = 0;
  std::vector<WeaponDef> list;       // en el orden del juego web
  std::vector<float> recoilPattern;  // RC_PAT
  std::vector<std::string> startKeys;
  const WeaponDef* find(const std::string& key) const;
};

struct MapEnv {
  Vec3 fog{0.7f, 0.7f, 0.7f};
  float density = 0.004f;
  Vec3 clear{0.05f, 0.07f, 0.1f};
  Vec3 hemiSky{1, 1, 1}, hemiGround{0.3f, 0.3f, 0.3f};  // ya multiplicados por la intensidad
  Vec3 sunDir{-0.5f, -1, 0.3f};                         // dirección en que viaja la luz (normalizada, mundo nativo)
  Vec3 sunColor{1, 1, 1};                               // multiplicado por la intensidad
};

struct MapPick { std::string weapon; Vec3 pos; };
struct MapPad { Vec3 pos; Vec3 vel; };

struct MapData {
  std::string id, name, desc;
  float sizeX = 0, sizeZ = 0;
  MapEnv env;
  std::vector<Vec3> spawns;
  std::vector<MapPick> picks;
  std::vector<MapPad> pads;
  std::vector<Vec3> navNodes;
};

bool loadWeapons(WeaponTable& out, std::string& err);
bool loadMapData(const std::string& id, MapData& out, std::string& err);
/// Ids de mapa del manifiesto (data/manifest.json).
bool loadMapIds(std::vector<std::string>& out, std::string& err);

}  // namespace av
