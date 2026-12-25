// Diagnóstico para reportes de testers: datos del equipo (SoC, RAM, Android, ABI), de la GPU, rendimiento (FPS) y un registro
// de eventos que se guarda en `diagnostico.txt` (y `diagnostico_anterior.txt` con la sesión previa). Sin OpenGL.
#pragma once
#include <string>

namespace av {

/// Datos del teléfono que rellena la plataforma (Android: propiedades del sistema y /proc; PC: lo mínimo).
struct DeviceInfo {
  std::string manufacturer, model, board, soc, socVendor, hardware;  // board = ro.board.platform (p. ej. "ums9230", "mt6768")
  std::string android, abiApp, abiList;                              // versión de Android, ABI con la que corre la app y las del equipo
  int sdk = 0, cores = 0, ramMB = 0;
  bool lowRam = false;  // ro.config.low_ram (Android Go)
};

/// Fabricante del SoC a partir de ro.board.platform / ro.hardware / ro.soc.manufacturer ("MediaTek", "Unisoc", "Exynos", "Snapdragon"...).
std::string socVendorOf(const std::string& board, const std::string& hardware, const std::string& socMfr);

void diagSetDevice(const DeviceInfo& d);
const DeviceInfo& diagDevice();

/// Abre el archivo del registro (rota el anterior). Sin llamarlo, el registro solo va a logcat/stderr y a la memoria.
void diagOpen(const std::string& dir);
/// Ruta del archivo abierto ("" si no hay).
const std::string& diagPath();
/// Añade una línea con hora relativa (también a logcat/stderr). printf.
void diagLog(const char* fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
/// Bloque de texto sin hora (informes largos: lista de extensiones...). Solo archivo.
void diagRaw(const std::string& text);
/// Fotograma: tiempo del cuadro en segundos. Cada 30 s escribe FPS medio, 1 % más lento y peor cuadro.
void diagFrame(float dt, float resScale = 1.0f);  // resScale: resolución dinámica en uso
/// Descriptor del archivo para el manejador de señales (escritura segura con write()). -1 si no hay.
int diagFd();
/// Mensaje si la sesión anterior terminó por un error (señal), o "".
const std::string& diagPrevCrash();

/// Resumen de una o dos líneas para mostrar en Ajustes (lo rellena el render con setGpuLine).
void diagSetGpuLine(const std::string& s);
std::string diagSummary();

}  // namespace av
