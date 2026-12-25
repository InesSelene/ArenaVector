// Compatibilidad: clasificación de GPU por el texto de GL_RENDERER, calidad recomendada por GPU + RAM y fabricante del SoC por las propiedades.
#include <cstdio>
#include <cstring>

#include "diag.h"
#include "gpu.h"

using namespace av;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FALLO %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static GpuCaps classify(const char* r, int es = 3) {
  GpuCaps c; c.renderer = r; c.es = es;
  gpuClassify(c);
  return c;
}

static int rec(const char* r, int ramMB, int es = 3) {
  DeviceInfo d; d.ramMB = ramMB;
  return gpuRecommendQuality(classify(r, es), d);
}

int main() {
  GpuCaps c = classify("Adreno (TM) 610");
  CHECK(c.family == GpuFamily::Adreno && c.series == 610);
  c = classify("Mali-G52 MC2");
  CHECK(c.family == GpuFamily::Mali && c.gen == 'G' && c.series == 52 && c.cores == 2);
  c = classify("Mali-400 MP");
  CHECK(c.family == GpuFamily::MaliUtgard && c.series == 400);
  c = classify("Mali-T720");
  CHECK(c.family == GpuFamily::Mali && c.gen == 'T' && c.series == 720);
  c = classify("Immortalis-G715");
  CHECK(c.family == GpuFamily::Mali && c.series == 715);
  c = classify("PowerVR Rogue GE8320");
  CHECK(c.family == GpuFamily::PowerVR && c.gen == 'E' && c.series == 8320);
  c = classify("PowerVR B-Series BXM-8-256");
  CHECK(c.family == GpuFamily::PowerVR && c.gen == 'B');
  c = classify("Samsung Xclipse 920");
  CHECK(c.family == GpuFamily::Xclipse && c.series == 920);

  // Moto G20 (Unisoc T700, Mali-G52 MC2, 4 GB) -> Baja; Helio G85 (Mali-G52 MC2) -> Baja
  CHECK(rec("Mali-G52 MC2", 3800) == 0);
  CHECK(rec("PowerVR Rogue GE8322", 2900) == 0);  // Unisoc SC9863A / Helio A22
  CHECK(rec("Mali-400 MP", 1000, 2) == 0);
  CHECK(rec("Adreno (TM) 618", 6000) == 1);       // Snapdragon 720G
  CHECK(rec("Adreno (TM) 660", 8000) == 2);       // Snapdragon 888
  CHECK(rec("Adreno (TM) 660", 4000) == 1);       // con 4 GB, como mucho Media
  CHECK(rec("Adreno (TM) 660", 2800) == 0);       // con 3 GB o menos, Baja
  CHECK(rec("Mali-G710 MC10", 8000) == 2);        // Dimensity 9000
  CHECK(rec("Mali-G68 MC4", 6000) == 1);          // Dimensity 900 / Exynos 1280
  CHECK(rec("Samsung Xclipse 940", 8000) == 2);   // Exynos 2400
  CHECK(rec("Adreno (TM) 660", 8000, 2) == 0);
  CHECK(rec("Adreno (TM) 830", 11121) == 3);      // Snapdragon 8 Elite (Xiaomi 2510DPC44G)
  CHECK(rec("Adreno (TM) 840", 12000) == 3);      // 8 Elite Gen 5
  CHECK(rec("Adreno (TM) 825", 8000) == 2);
  CHECK(rec("Adreno (TM) 830", 6000) == 2);       // Ultra pide 8 GB
  CHECK(rec("Adreno (TM) 830", 4000) == 1);       // 8s Gen 4
  CHECK(rec("Adreno (TM) 810", 8000) == 1);       // 7s Gen 3
  CHECK(rec("Adreno (TM) 750", 12000) == 2);      // 8 Gen 3
  CHECK(rec("Adreno (TM) 710", 6000) == 1);       // 7 Gen 1
  CHECK(rec("Mali-G925-Immortalis MC12", 12000) == 3);  // Dimensity 9400
  CHECK(rec("Mali-G720 MC7", 8000) == 2);         // Dimensity 8300
  CHECK(rec("Mali-G615 MC2", 8000) == 1);         // Dimensity 7300
  CHECK(rec("Mali-G57 MC2", 6000) == 0);          // Dimensity 6100+
  CHECK(rec("Samsung Xclipse 950", 12000) == 3);  // Exynos 2500
  CHECK(rec("Samsung Xclipse 540", 8000) == 1);   // Exynos 1480
  CHECK(rec("PowerVR D-Series DXT-48-1536", 12000) == 2);  // Tensor G5    // contexto GLES2: siempre Baja

  CHECK(socVendorOf("mt6768", "mt6768", "") == "MediaTek");
  CHECK(socVendorOf("ums9230", "ums9230_1h10", "") == "Unisoc");
  CHECK(socVendorOf("", "", "Spreadtrum") == "Unisoc");
  CHECK(socVendorOf("exynos850", "exynos850", "") == "Exynos");
  CHECK(socVendorOf("s5e8825", "", "") == "Exynos");
  CHECK(socVendorOf("bengal", "qcom", "") == "Snapdragon");
  CHECK(socVendorOf("holi", "", "QTI") == "Snapdragon");

  if (fails) { std::printf("%d fallos\n", fails); return 1; }
  std::printf("gpu: OK\n");
  return 0;
}
