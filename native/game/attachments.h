// Accesorios de armas (port de client/src/game/attachments.js): catálogo por ranura, qué admite cada arma, modificadores de estadísticas.
// Los datos vienen de data/attachments.json (generado desde el código web); aquí solo está la lógica de aplicarlos.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "data.h"

namespace av {

constexpr int kAttSlots = 6;  // optic, muzzle, barrel, mag, grip, stock (orden de data/attachments.json)

/// Modificadores de un accesorio: multiplicadores (1 = sin efecto) salvo zoom (absoluto, 0 = no cambia) y los indicadores.
struct AttachMod {
  float dmg = 1, range = 1, spread = 1, adsSpread = 1, rv = 1, rh = 1, rate = 1, magK = 1, reload = 1, adsK = 1, moveK = 1;
  float zoom = 0;
  bool scope = false, supp = false, noflash = false;
};
struct AttachOpt { std::string id, name, desc; AttachMod mod; };

/// Configuración de un arma: id de opción elegida por ranura ("" = la de fábrica).
struct AttachCfg {
  std::string opt[kAttSlots];
  bool operator==(const AttachCfg& o) const { for (int i = 0; i < kAttSlots; ++i) if (opt[i] != o.opt[i]) return false; return true; }
};

struct AttachData {
  std::string slot[kAttSlots], slotName[kAttSlots];
  std::vector<AttachOpt> catalog[kAttSlots];
  std::map<std::string, std::vector<std::string>> allowed[kAttSlots];  // [ranura][arma] -> opciones admitidas
  std::map<std::string, std::string> defOptic;                         // mira de fábrica por arma
  bool loaded = false;

  const AttachOpt* find(int slot, const std::string& id) const;
  /// Ranuras que admite el arma, en orden.
  int slotsOf(const std::string& weapon, int* out) const;
  const std::vector<std::string>* optionsOf(const std::string& weapon, int slot) const;
  /// Configuración de fábrica (todo en su valor por defecto) y corrección de una configuración arbitraria.
  AttachCfg defaultCfg(const std::string& weapon) const;
  AttachCfg sanitize(const std::string& weapon, const AttachCfg& c) const;
  bool isFactory(const std::string& weapon, int slot, const std::string& id) const;
  /// Copia de `base` con las estadísticas modificadas (no toca `base`).
  WeaponDef apply(const WeaponDef& base, const AttachCfg& c) const;
};

bool loadAttachData(AttachData& out, std::string& err);

/// Barras 0..100 para el armero: Daño, Alcance, Precisión, Control, Cadencia, Movilidad.
constexpr int kStatCount = 6;
extern const char* const kStatNames[kStatCount];
void statBars(const WeaponDef& w, float out[kStatCount]);

}  // namespace av
