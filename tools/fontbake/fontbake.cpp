// Hornea las fuentes de la interfaz nativa en un atlas de campos de distancia (SDF) con stb_truetype.
// Uso: fontbake <salida.png> <salida.json> nombre=fuente.ttf [nombre=fuente.ttf ...]
// El atlas es de un solo canal (0..255, borde en 128); el JSON lleva por fuente: ascent/descent/altura de mayúscula, glifos y kerning (en píxeles del tamaño base).
// Se ejecuta a mano al cambiar fuentes o juego de caracteres (cmake --build build-native --target fontbake); el resultado se versiona en data/ui/.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static const int kSize = 36;   // tamaño base (em en píxeles) del SDF
static const int kPad = 6;     // relleno alrededor de cada glifo (alcance del campo)
static const int kAtlasW = 1024;

static std::vector<int> charset() {
  std::vector<int> v;
  for (int c = 32; c < 127; ++c) v.push_back(c);
  // español y signos de la interfaz: ¿¡ áéíóúü ñ ÁÉÍÓÚÜ Ñ · × ‹ › … – — « » ° • € ¡ ✓ ← → ▲ ▼
  const int extra[] = {0xA1, 0xBF, 0xE1, 0xE9, 0xED, 0xF3, 0xFA, 0xFC, 0xF1, 0xC1, 0xC9, 0xCD, 0xD3, 0xDA, 0xDC, 0xD1, 0xB7, 0xD7, 0x2039, 0x203A, 0x2026, 0x2013, 0x2014, 0xAB, 0xBB, 0xB0, 0x2022, 0x20AC, 0x2212, 0x2190, 0x2192};
  for (int c : extra) v.push_back(c);
  return v;
}

struct Glyph { int cp, x, y, w, h; float xoff, yoff, adv; };

int main(int argc, char** argv) {
  if (argc < 4) { std::fprintf(stderr, "uso: fontbake out.png out.json nombre=ttf...\n"); return 1; }
  struct Job { std::string name; std::vector<unsigned char> ttf; stbtt_fontinfo f; };
  std::vector<Job> jobs;
  for (int i = 3; i < argc; ++i) {
    std::string a = argv[i];
    const size_t eq = a.find('=');
    Job j; j.name = a.substr(0, eq);
    std::ifstream in(a.substr(eq + 1), std::ios::binary);
    if (!in) { std::fprintf(stderr, "no se abre %s\n", a.c_str()); return 1; }
    j.ttf.assign(std::istreambuf_iterator<char>(in), {});
    jobs.push_back(std::move(j));
  }
  for (Job& j : jobs) if (!stbtt_InitFont(&j.f, j.ttf.data(), 0)) { std::fprintf(stderr, "fuente inválida %s\n", j.name.c_str()); return 1; }
  const std::vector<int> cps = charset();
  // empaquetado por estantes
  std::vector<unsigned char> atlas((size_t)kAtlasW * 4096, 0);
  int px = 1, py = 1, rowH = 0, usedH = 0;
  std::string json = "{\"size\":" + std::to_string(kSize) + ",\"pad\":" + std::to_string(kPad) + ",\"fonts\":{";
  for (size_t fi = 0; fi < jobs.size(); ++fi) {
    Job& j = jobs[fi];
    const float sc = stbtt_ScaleForMappingEmToPixels(&j.f, (float)kSize);
    int asc, desc, gap; stbtt_GetFontVMetrics(&j.f, &asc, &desc, &gap);
    int x0, y0, x1, y1;
    stbtt_GetCodepointBitmapBox(&j.f, 'H', sc, sc, &x0, &y0, &x1, &y1);
    const float cap = (float)(-y0);
    int xh0, yh0, xh1, yh1; stbtt_GetCodepointBitmapBox(&j.f, 'x', sc, sc, &xh0, &yh0, &xh1, &yh1);
    std::vector<Glyph> gl;
    for (int cp : cps) {
      const int gi = stbtt_FindGlyphIndex(&j.f, cp);
      if (!gi && cp != ' ') continue;
      int adv, lsb; stbtt_GetGlyphHMetrics(&j.f, gi, &adv, &lsb);
      Glyph g{cp, 0, 0, 0, 0, 0, 0, adv * sc};
      int w = 0, h = 0, xo = 0, yo = 0;
      unsigned char* bm = stbtt_GetGlyphSDF(&j.f, sc, gi, kPad, 128, 128.0f / (float)kPad, &w, &h, &xo, &yo);
      if (bm && w > 0 && h > 0) {
        if (px + w + 1 > kAtlasW) { px = 1; py += rowH + 1; rowH = 0; }
        for (int r = 0; r < h; ++r) std::copy(bm + (size_t)r * w, bm + (size_t)(r + 1) * w, &atlas[(size_t)(py + r) * kAtlasW + px]);
        g.x = px; g.y = py; g.w = w; g.h = h; g.xoff = (float)xo; g.yoff = (float)yo;
        px += w + 1; rowH = std::max(rowH, h);
        usedH = std::max(usedH, py + h + 1);
      }
      if (bm) stbtt_FreeSDF(bm, nullptr);
      gl.push_back(g);
    }
    // kerning entre los caracteres horneados
    std::string kern;
    int nk = 0;
    for (int a : cps) for (int b : cps) {
      const int ga = stbtt_FindGlyphIndex(&j.f, a), gb = stbtt_FindGlyphIndex(&j.f, b);
      if (!ga || !gb) continue;
      const int k = stbtt_GetGlyphKernAdvance(&j.f, ga, gb);
      if (k && std::fabs((float)k * sc) >= 0.3f) { kern += (nk++ ? "," : "") + std::string("[") + std::to_string(a) + "," + std::to_string(b) + "," + std::to_string(std::lround(k * sc * 100) / 100.0) + "]"; }
    }
    char head[256];
    std::snprintf(head, sizeof head, "%s\"%s\":{\"ascent\":%.2f,\"descent\":%.2f,\"cap\":%.2f,\"xh\":%.2f,\"glyphs\":[", fi ? "," : "", j.name.c_str(), asc * sc, desc * sc, cap, (float)(-yh0));
    json += head;
    for (size_t i = 0; i < gl.size(); ++i) {
      char b[160];
      std::snprintf(b, sizeof b, "%s[%d,%d,%d,%d,%d,%.1f,%.1f,%.2f]", i ? "," : "", gl[i].cp, gl[i].x, gl[i].y, gl[i].w, gl[i].h, gl[i].xoff, gl[i].yoff, gl[i].adv);
      json += b;
    }
    json += "],\"kern\":[" + kern + "]}";
    std::fprintf(stderr, "%s: %zu glifos, %d pares de kerning\n", j.name.c_str(), gl.size(), nk);
  }
  int H = 1; while (H < usedH) H <<= 1;
  json += "},\"width\":" + std::to_string(kAtlasW) + ",\"height\":" + std::to_string(H) + "}\n";
  stbi_write_png_compression_level = 9;
  if (!stbi_write_png(argv[1], kAtlasW, H, 1, atlas.data(), kAtlasW)) return 1;
  std::ofstream(argv[2]) << json;
  std::fprintf(stderr, "atlas %dx%d\n", kAtlasW, H);
  return 0;
}
