// Arma en pantalla y modelos de arma procedurales (cajas y prismas teñidos con el color del arma), datos en una tabla por arma.
// NOTA: son modelos provisionales. Los .glb reales de armas (hilo de armas) sustituirán esta tabla; la interfaz (drawWeaponModel / drawViewmodel) se mantiene.
#pragma once
#include "data.h"
#include "model.h"
#include "renderer.h"
#include "vmath.h"
#include "weapon.h"

namespace av {

/// Matriz T * Rz * Ry * Rx * S (S uniforme).
Mat4 makeTRS(const Vec3& t, float rx, float ry, float rz, float s = 1.0f);

/// Dibuja el modelo del arma en el espacio de `base` (+z del modelo = hacia delante; se invierte al dibujar).
/// magOffset 0..1 anima el cargador (recarga). hands: añade manos con guantes.
/// hideBehindZ: no dibuja piezas cuyo centro queda por detrás de esa z del modelo (al apuntar, la culata taparía la vista).
void drawWeaponModel(Renderer& r, const WeaponDef& def, const Mat4& base, float magOffset, bool hands, float emitBoost = 0.0f, float hideBehindZ = -1000.0f);

struct ViewmodelParams {
  const WeaponDef* def = nullptr;
  float ads = 0, swapT = 1, reloadP = 0, kick = 0, speed = 0, time = 0, flash = 0, flashRot = 0;
  bool grounded = true;
  float melee = 0;  // 1..0 durante el golpe de cuchillo
  float heat = 0;  // 0..1 (arma de haz: brillo)
  const WeaponModel* wm = nullptr;  // modelo .glb del arma (si falta se usa el procedural)
};

/// Dibuja un arma .glb. `base` = modelo (espacio de Babylon, +z = cañón) -> mundo SIN el espejo en z (se añade aquí).
/// magY: desplazamiento del cargador (m del modelo), magHide: lo oculta, slideZ: retroceso de corredera/cerrojo, team: color de la pieza «tcPrev».
void drawWeaponGlb(Renderer& r, const WeaponModel& w, const Mat4& base, const Vec3& team, float magY, bool magHide, float slideZ, float emitBoost = 0.0f, const Vec3& tint = {0, 0, 0}, float tintAmt = 0);
/// Animación del cargador/cerrojo durante la recarga (t 0..1) y el retroceso (kick 0..1).
void weaponAnim(float reloadT, float kick, float& magY, bool& magHide, float& slideZ);

/// Pasada del arma: llamar tras `Renderer::beginViewmodel`. `camToWorld` = transformación cámara -> mundo.
/// Devuelve la posición del cañón en el mundo (origen de los trazadores).
Vec3 drawViewmodel(Renderer& r, const Mat4& camToWorld, const ViewmodelParams& p);
/// Los fusiles con mira telescópica ocultan el modelo al apuntar del todo (se dibuja la mira en el HUD).
inline bool hidesWhenScoped(const WeaponDef& d, float ads) { return d.scope && ads > 0.9f; }

/// Cámara -> mundo a partir de ojo, yaw y pitch.
Mat4 camToWorldMatrix(const Vec3& eye, float yaw, float pitch);

}  // namespace av
