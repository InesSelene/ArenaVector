// Lectura de ficheros de datos (data/...) independiente de la plataforma.
// PC: sistema de ficheros bajo un directorio base. Android: AAssetManager (se instala otro lector con assetSetReader).
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace av {

using AssetReader = std::function<bool(const std::string& rel, std::vector<uint8_t>& out)>;

/// Sustituye el lector de ficheros (Android).
void assetSetReader(AssetReader r);
/// Lector por defecto: lee `<dir>/<rel>`.
void assetSetBaseDir(const std::string& dir);
/// Lee un fichero relativo a la carpeta de datos (p. ej. "maps/kepler.glb"). Devuelve false si no existe.
bool assetRead(const std::string& rel, std::vector<uint8_t>& out);
/// Lee un fichero como texto.
bool assetReadText(const std::string& rel, std::string& out);

}  // namespace av
