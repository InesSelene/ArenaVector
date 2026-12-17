// Modelos .glb con piel rígida (soldado) y armas con piezas animables. Solo CPU: la subida a la GPU la hace Renderer::createModel.
// Las coordenadas se conservan en el sistema de Babylon (izquierdo, z+ delante) como vienen en data/*.glb: el juego dibuja con
// una matriz que ya incluye el espejo en z (ver game/soldier_rig.h) y los triángulos se invierten al cargar para compensarlo.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "vmath.h"

namespace av {

/// Vértice de modelo (20 bytes): joint = hueso (0..15), slot = entrada de la paleta (0..7).
struct ModelVert { float x, y, z; int8_t nx, ny, nz; uint8_t joint; uint8_t slot, p0, p1, p2; };
/// Color de paleta: rgb en gamma y emit 0..1 (1 = sin sombreado, p. ej. franjas luminosas).
struct ModelPal { float r = 0.5f, g = 0.5f, b = 0.5f, emit = 0; };

/// Arma en primera persona/tercera persona. Huesos: 0 = fijo, 1 = cargador (mag), 2 = cerrojo (bolt), 3 = corredera (slide).
struct WeaponModel {
  enum { Fixed = 0, Mag = 1, Bolt = 2, Slide = 3 };
  std::string key;
  std::vector<ModelVert> v;
  std::vector<uint32_t> idx;
  ModelPal pal[8];
  int palN = 0, teamSlot = -1;          // teamSlot: material «tcPrev» (se sustituye por el color del equipo)
  Vec3 muzzle, grip, fore, charge, eye; // puntos con nombre (espacio del arma, +z = cañón); eye = ojo de la mira (optic_eye)
  std::string palName[8];               // nombre de cada material de la paleta (para casar las piezas de accesorios)
  Vec3 magRest;                         // posición de reposo del cargador
  bool hasMag = false, hasBolt = false, hasSlide = false;
  Vec3 bmin, bmax;                      // caja envolvente (espacio del modelo)
  int gpu = -1;                         // identificador en el Renderer
};

/// Piezas de accesorios (data/weapons/attachments.json + data/weapons/<arma>/att_*.glb). Orden de ranuras: optic, muzzle, barrel, mag, grip, stock.
struct WeaponAtt {
  static constexpr int kSlots = 6;
  struct Opt {
    std::string file;                                // pieza añadida (ya colocada en el espacio del arma); vacío = solo oculta
    std::vector<std::pair<uint32_t, uint32_t>> hide; // triángulos de fábrica que oculta: [inicio, cuenta] en el orden del .glb de fábrica
    Vec3 dMuzzle, dGrip, dFore, dCharge, dEye, dMag; // desplazamiento de los puntos con nombre
    bool follow = false;                             // dispositivo de boca: sigue al cañón elegido
    int tris = 0;                                    // triángulos esperados del arma completa con solo esta opción
  };
  struct Pair { int sa = 0, sb = 0; std::string ia, ib; Opt o; };
  struct Weapon {
    int factoryTris = 0;
    std::string defaults[kSlots];
    std::map<std::string, Opt> slot[kSlots];
    std::vector<Pair> pairs;
  };
  std::map<std::string, Weapon> weapons;
  std::map<std::string, WeaponModel> parts;           // piezas cargadas (clave = fichero relativo a data/weapons/)
  bool loaded = false;
  static int slotIndex(const std::string& name);
};

struct SoldierModel {
  static constexpr int kJoints = 16, kSlots = 7;
  struct Joint { std::string name; int parent = -1; Vec3 t, world; };
  struct Range { uint32_t first = 0, count = 0; uint8_t slot = 0; };
  struct Piece { std::string name; int lod = 0; std::vector<Range> r; };
  Joint joint[kJoints];
  int jointCount = 0;
  std::vector<ModelVert> v;
  std::vector<uint32_t> idx;
  std::vector<Piece> pieces;
  int gpu = -1;
  int jointIndex(const char* name) const;
  const Piece* find(const std::string& name, int lod) const;
  /// Índices de las piezas de un atuendo, concatenados en `out`.
  void gather(const char* const* names, int n, int lod, std::vector<uint32_t>& out) const;
};

/// Carga data/weapons/<key>.glb.
bool loadWeaponModel(const std::string& key, WeaponModel& out, std::string& err);
/// Carga un .glb estático cualquiera (data/<rel>) con la misma convención que las armas (taller del Armero: data/ui/workshop.glb).
bool loadGlbModel(const std::string& rel, const std::string& key, WeaponModel& out, std::string& err);
/// Carga data/weapons/attachments.json.
bool loadWeaponAtt(WeaponAtt& out, std::string& err);
/// Arma `base` (de fábrica) con las opciones `ids[6]` ("" o la de fábrica = nada). Carga las piezas que falten. `out.gpu` queda en -1.
bool composeWeapon(WeaponAtt& att, const WeaponModel& base, const std::string* ids, WeaponModel& out, std::string& err);
/// Carga data/soldier.glb (esqueleto de 16 huesos, piezas por variante y LOD 0..1).
bool loadSoldierModel(SoldierModel& out, std::string& err);

}  // namespace av
