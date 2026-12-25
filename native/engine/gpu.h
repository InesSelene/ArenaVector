// Detección de la GPU y compatibilidad entre OpenGL ES 3.0, OpenGL ES 2.0 (respaldo para equipos viejos de 32 bits: Mali-400/450,
// Adreno 3xx con drivers rotos...) y GL 3.3 de escritorio. Familias: Adreno (Snapdragon), Mali / Immortalis (MediaTek, Exynos, Unisoc),
// PowerVR (MediaTek y Unisoc baratos), Xclipse (Exynos 2200+). Recomienda la calidad por GPU y RAM.
#pragma once
#include <cstddef>
#include <string>

#include "diag.h"

namespace av {

enum class GpuFamily { Unknown, Adreno, Mali, MaliUtgard, PowerVR, Xclipse, Desktop };
const char* gpuFamilyName(GpuFamily f);

struct GpuCaps {
  int es = 0;          // 3 = OpenGL ES 3.x, 2 = OpenGL ES 2.0, 0 = GL de escritorio (PC)
  int esMinor = 0;
  std::string vendor, renderer, version, glsl, exts;
  GpuFamily family = GpuFamily::Unknown;
  int series = 0;      // Adreno 610 -> 610; Mali-G57 -> 57; PowerVR GE8320 -> 8320; Xclipse 920 -> 920
  char gen = 0;        // Mali: 'G' o 'T'; PowerVR: 'E' (GE), 'M' (GM), 'X' (GX/SGX), 'B' (BXM), 'D' (DXT)
  int cores = 0;       // Mali "MC2"/"MP2" -> 2 (si el driver lo dice)
  // capacidades (en ES 3 y escritorio todas son ciertas salvo las de extensiones)
  bool vao = true, uint32Idx = true, derivatives = true, depth24 = true, npot = true, highpFrag = true, shadow = true, msaa = true;
  bool aniso = false, etc2 = false, astc = false;
  int maxTex = 0, maxVertUniforms = 0, maxFragUniforms = 0, maxVaryings = 0, maxAttribs = 0, maxSamples = 0, maxTexUnits = 0;
  bool simulated = false;  // --gpu-strict: ES2 mínimo simulado (pruebas en PC)
  bool hasExt(const char* name) const;
};

/// Capacidades del contexto actual (tras gpuDetect).
const GpuCaps& gpu();
/// Detecta con el contexto activo. `es`: 3 o 2 para ES, 0 para escritorio. `getProc` carga punteros de extensiones (VAO de OES).
/// `strict`: ignora las extensiones de ES2 (simula un Mali-400 en PC para probar los respaldos).
void gpuDetect(int es, void* (*getProc)(const char*), bool strict = false);
/// Familia y serie a partir del texto de GL_RENDERER (también se usa en las pruebas).
void gpuClassify(GpuCaps& c);
/// Calidad recomendada 0 Baja, 1 Media, 2 Alta (pensada para partidas de 12 soldados).
int gpuRecommendQuality(const GpuCaps& c, const DeviceInfo& d);
/// Informe largo (diagnostico.txt) y una línea corta (Ajustes).
std::string gpuReport();
std::string gpuLine();

// --- VAO: nativo en ES3/escritorio, OES_vertex_array_object en ES2 si existe, si no emulado (se reaplican los atributos al enlazar) ---
unsigned vaoNew();
void vaoBind(unsigned v);
void vaoFree(unsigned v);
/// Activa el atributo `idx` con el VBO enlazado en GL_ARRAY_BUFFER (lo recuerda el VAO actual).
void vaoAttrib(unsigned idx, int size, unsigned type, bool normalized, int stride, size_t offset);
/// Enlaza el búfer de índices del VAO actual.
void vaoElements(unsigned ibo);

/// Cabecera de shader según el contexto: `#version` y precisión (`fast`: precisión media en el fragmento si la GPU la aprovecha).
std::string shaderPrelude(bool fragment, bool fast);
/// Convierte un shader escrito en GLSL ES 3.00 al dialecto del contexto (ES 1.00 en ES2: attribute/varying/texture2D/gl_FragColor).
/// En el vértice, `fragBody` y `fragMediump` sirven para igualar la precisión de los uniformes que comparten los dos shaders.
std::string shaderTranslate(const char* body, bool fragment, const char* fragBody = nullptr, bool fragMediump = false);
/// ¿El fragmento de este programa va en precisión media? (ES2 sin highp en fragmento, o pase `fast`).
bool shaderFragMediump(bool fast);

}  // namespace av
