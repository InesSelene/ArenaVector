// Ajustes del jugador (calidad, sensibilidad, límite de FPS, mapa elegido) guardados en un archivo de texto pequeño «clave=valor».
// La ruta la decide la plataforma (SDL_GetPrefPath en PC, internalDataPath en Android); aquí no se toca el sistema de archivos salvo por esa ruta.
#pragma once
#include <string>

namespace av {

struct Settings {
  int quality = 1;        // 0 baja, 1 media, 2 alta
  bool qAuto = true;      // calidad elegida por el juego según la GPU y la RAM (se apaga al tocar BAJA/MEDIA/ALTA)
  float sens = 1.0f;      // multiplicador de la sensibilidad base (0.4 .. 2.5)
  int vol = 80;           // volumen maestro 0..100 (web: 0,8)
  int fpsCap = 60;        // 30, 60 o 0 (= máximo, sin sincronía vertical)
  std::string map = "kepler";  // id del mapa o "random"
  std::string loJson, armJson; // personalización del soldado y accesorios de armas (JSON de una línea; los interpreta Game)
  std::string loP, loS;         // armas elegidas en el Armero (clave de arma; vacío = las de fábrica)
  std::string name = "Soldado"; // nombre en las partidas de red
  std::string hud;              // controles táctiles movidos por el jugador (ver touchConfigToString)
  std::string lastIp;           // última IP escrita en UNIRSE POR IP
  bool operator==(const Settings& o) const { return quality == o.quality && qAuto == o.qAuto && sens == o.sens && vol == o.vol && fpsCap == o.fpsCap && map == o.map && loJson == o.loJson && loP == o.loP && loS == o.loS && armJson == o.armJson && name == o.name && lastIp == o.lastIp && hud == o.hud; }
};

/// Lee `path` sobre `s` (los valores ausentes o inválidos se dejan como están). false si no existe el archivo.
bool loadSettings(const std::string& path, Settings& s);
/// Escribe `s` en `path`. false si no se pudo.
bool saveSettings(const std::string& path, const Settings& s);
/// Ajusta a valores válidos (rangos y valores permitidos).
void clampSettings(Settings& s);

}  // namespace av
