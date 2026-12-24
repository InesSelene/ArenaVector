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
  float adsK = 1, moveK = 1;  // accesorios: velocidad de apuntado y de movimiento
  bool supp = false, noflash = false;  // accesorios: silenciado, sin fogonazo
  std::string color;  // "#rrggbb" del HUD
  // perfil de sonido del disparo (`snd` de weapons.json; ver audio.h ShotProf)
  std::string sndSfx, sndWave = "square";
  float sndF0 = 1400, sndF1 = 220, sndDur = 0.13f, sndVol = 0.2f;
  bool sndThump = false;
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
  // valores sin multiplicar (los usa el ciclo día/noche, como ambience.js)
  Vec3 hemiDiff{1, 1, 1}, hemiGnd{0.3f, 0.3f, 0.3f}, sunDiff{1, 1, 1};
  float hemiInt = 1, sunInt = 1;
};

/// Material del mapa (`mats` del JSON): colores en gamma como los ve el juego web, textura procedural compartida (data/textures/<tex>.png).
struct MapMat {
  Vec3 base{1, 1, 1}, emit{0, 0, 0};
  float alpha = 1, uScale = 1, vScale = 1, spec = 0;
  bool unlit = false;                 // luz propia: no recibe luz ni cambia de noche
  std::string tex;                    // vacío = sin textura
  float pulse[3] = {0, 0, 0};         // lava: emisivo * (a + b*sin(t_ms/c)); c = 0 sin pulso
};

/// Clima (ambience.js): niebla, gris, atenuación de luz, tinte y partículas.
struct WeatherDef {
  std::string key, fx;                // fx: "", rain, snow, ash
  float fog = 1, gray = 0, k = 1;
  Vec3 tint{1, 1, 1};
  float weight = 0;                   // frecuencia relativa en este mapa
};

struct MapAmb {
  float daySeconds = 300, weatherSeconds = 70;
  std::vector<WeatherDef> weathers;   // los posibles en el mapa (weight > 0), 'clear' incluido
};

struct MapPick { std::string weapon; Vec3 pos; };
struct MapPad { Vec3 pos; Vec3 vel; };

/// Luz de punto del mapa (kit nativo): posición (mundo nativo), radio, color e intensidad.
struct MapLight {
  Vec3 p, c{1, 1, 1};
  float r = 8, i = 1;
};

struct MapData {
  std::string id, name, desc;
  float sizeX = 0, sizeZ = 0;
  MapEnv env;
  std::vector<Vec3> spawns;
  std::vector<MapPick> picks;
  std::vector<MapPad> pads;
  std::vector<Vec3> navNodes;
  std::map<std::string, MapMat> mats;  // por nombre de material del .glb
  std::string skyFile;                 // data/maps/<id>_sky.png (vacío = sin cielo)
  float skyRotY = 0;
  MapAmb amb;
  Vec3 showcase{0, 3.6f, 0};          // dónde posa el soldado del menú (mundo nativo)
  float killY = -1e9f;                 // abismo (lava): por debajo se muere
  std::vector<std::pair<Vec3, Vec3>> links;  // saltos de un solo sentido (LINKS)
  std::vector<MapLight> lights;        // luces de punto (kit nativo, data/native/maps/<id>.json)
  bool nativeOnly = false;             // mapa 100 % nativo: sin .glb, la geometría sale del kit
};

bool loadWeapons(WeaponTable& out, std::string& err);
bool loadMapData(const std::string& id, MapData& out, std::string& err);
/// Igual pero desde una ruta de data/ cualquiera (los mapas 100 % nativos viven en native/maps/<id>.json).
bool loadMapDataPath(const std::string& rel, MapData& out, std::string& err);
/// Ids de mapa del manifiesto (data/manifest.json).
bool loadMapIds(std::vector<std::string>& out, std::string& err);

}  // namespace av
