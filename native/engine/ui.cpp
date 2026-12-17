#include "ui.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "assets.h"
#include "nlohmann/json.hpp"

namespace av::ui {

namespace {

constexpr float kPi = 3.14159265f;

Renderer* g_r = nullptr;
float g_clip[4] = {0, 0, 1e9f, 1e9f};   // x0, y0, x1, y1
bool g_clipOn = false;
float g_alpha = 1, g_dx = 0, g_dy = 0;  // opacidad global y desplazamiento (transiciones de pantalla)

/* ---------- fuentes ---------- */
struct Glyph { float u0 = 0, v0 = 0, u1 = 0, v1 = 0, w = 0, h = 0, xoff = 0, yoff = 0, adv = 0; bool has = false; };
struct FontData {
  float asc = 0, desc = 0, cap = 0, xh = 0;
  std::vector<std::pair<int, Glyph>> g;   // ordenado por código
  short ascii[128];
  std::vector<std::pair<uint32_t, float>> kern;
  bool ok = false;
};
FontData g_font[FontCount];
float g_base = 36;
bool g_fontsOk = false;

struct IconUv { char name[20] = ""; float u0 = 0, v0 = 0, u1 = 0, v1 = 0, aspect = 1; };
std::vector<IconUv> g_icons;

const Glyph* glyphOf(const FontData& f, int cp) {
  if (cp < 128) { const short i = f.ascii[cp]; return i >= 0 ? &f.g[(size_t)i].second : nullptr; }
  auto it = std::lower_bound(f.g.begin(), f.g.end(), cp, [](const std::pair<int, Glyph>& a, int c) { return a.first < c; });
  return it != f.g.end() && it->first == cp ? &it->second : nullptr;
}
float kernOf(const FontData& f, int a, int b) {
  if (f.kern.empty()) return 0;
  const uint32_t key = ((uint32_t)a << 16) | (uint32_t)b;
  auto it = std::lower_bound(f.kern.begin(), f.kern.end(), key, [](const std::pair<uint32_t, float>& e, uint32_t k) { return e.first < k; });
  return it != f.kern.end() && it->first == key ? it->second : 0.0f;
}
/// Siguiente código de un texto UTF-8 (avanza p).
int nextCp(const char*& p) {
  const unsigned char c = (unsigned char)*p++;
  if (c < 0x80) return c;
  if ((c & 0xE0) == 0xC0 && *p) { const int r = ((c & 0x1F) << 6) | ((unsigned char)*p & 0x3F); ++p; return r; }
  if ((c & 0xF0) == 0xE0 && p[0] && p[1]) { const int r = ((c & 0x0F) << 12) | (((unsigned char)p[0] & 0x3F) << 6) | ((unsigned char)p[1] & 0x3F); p += 2; return r; }
  if ((c & 0xF8) == 0xF0 && p[0] && p[1] && p[2]) { p += 3; return '?'; }
  return '?';
}

/* ---------- lote de vértices ---------- */
struct V { float x, y, u, v, r, g, b, a; };
V g_buf[2048];
int g_n = 0;
inline void flush() { if (g_n && g_r) g_r->hudRaw(&g_buf[0].x, g_n); g_n = 0; }
/// Vuelca el lote al salir de cada primitiva pública: así el orden de dibujo se conserva aunque se mezcle con llamadas directas a Renderer::hud*.
struct Flusher { ~Flusher() { flush(); } };
inline void put(float x, float y, Color c, float u = -1, float v = 0) {
  if (g_n >= 2048) flush();
  g_buf[g_n++] = V{x + g_dx, y + g_dy, u, v, c.r, c.g, c.b, c.a * g_alpha};
}
inline void tri3(float x0, float y0, Color c0, float x1, float y1, Color c1, float x2, float y2, Color c2) {
  if (g_n + 3 > 2048) flush();
  put(x0, y0, c0); put(x1, y1, c1); put(x2, y2, c2);
}

/// Recorta un cuadro con UV (devuelve false si queda fuera).
bool clipQuad(float& x0, float& y0, float& x1, float& y1, float& u0, float& v0, float& u1, float& v1) {
  if (!g_clipOn) return true;
  const float W = x1 - x0, H = y1 - y0;
  if (x1 <= g_clip[0] || x0 >= g_clip[2] || y1 <= g_clip[1] || y0 >= g_clip[3]) return false;
  if (W <= 0 || H <= 0) return false;
  if (x0 < g_clip[0]) { u0 += (u1 - u0) * (g_clip[0] - x0) / W; x0 = g_clip[0]; }
  if (x1 > g_clip[2]) { u1 -= (u1 - u0) * (x1 - g_clip[2]) / (x1 - x0); x1 = g_clip[2]; }
  if (y0 < g_clip[1]) { v0 += (v1 - v0) * (g_clip[1] - y0) / H; y0 = g_clip[1]; }
  if (y1 > g_clip[3]) { v1 -= (v1 - v0) * (y1 - g_clip[3]) / (y1 - y0); y1 = g_clip[3]; }
  return true;
}
void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, Color ct, Color cb) {
  if (!clipQuad(x0, y0, x1, y1, u0, v0, u1, v1)) return;
  if (g_n + 6 > 2048) flush();
  put(x0, y0, ct, u0, v0); put(x1, y0, ct, u1, v0); put(x0, y1, cb, u0, v1);
  put(x1, y0, ct, u1, v0); put(x1, y1, cb, u1, v1); put(x0, y1, cb, u0, v1);
}

bool outsideClip(const Shape& s) {
  if (!g_clipOn) return false;
  return s.x + s.w <= g_clip[0] || s.x >= g_clip[2] || s.y + s.h <= g_clip[1] || s.y >= g_clip[3];
}

/* ---------- contornos ---------- */
constexpr int kMaxPts = 96;
struct Outline { float x[kMaxPts], y[kMaxPts], nx[kMaxPts], ny[kMaxPts], miter[kMaxPts]; int n = 0; };

void buildOutline(const Shape& s, Outline& o) {
  o.n = 0;
  const float mr = std::min(s.w, s.h) * 0.5f;
  const float r = std::min(s.r, mr);
  const int segs = r <= 0 ? 0 : std::clamp((int)(r / 3.0f) + 2, 3, 8);
  auto add = [&](float x, float y) { if (o.n < kMaxPts) { o.x[o.n] = x; o.y[o.n] = y; ++o.n; } };
  const float X0 = s.x, Y0 = s.y, X1 = s.x + s.w, Y1 = s.y + s.h;
  // esquinas en sentido horario: sup. izq., sup. der., inf. der., inf. izq.
  const float cxs[4] = {X0, X1, X1, X0}, cys[4] = {Y0, Y0, Y1, Y1};
  const float dxIn[4] = {1, -1, -1, 1}, dyIn[4] = {1, 1, -1, -1};
  for (int c = 0; c < 4; ++c) {
    const float cut = s.cut[c], cv = s.cutV[c] > 0 ? s.cutV[c] : cut;
    if (cut > 0) {
      // dos puntos: sobre el lado anterior y sobre el siguiente
      switch (c) {
        case 0: add(X0, Y0 + cv); add(X0 + cut, Y0); break;
        case 1: add(X1 - cut, Y0); add(X1, Y0 + cv); break;
        case 2: add(X1, Y1 - cv); add(X1 - cut, Y1); break;
        default: add(X0 + cut, Y1); add(X0, Y1 - cv); break;
      }
    } else if (segs > 0) {
      const float ccx = cxs[c] + dxIn[c] * r, ccy = cys[c] + dyIn[c] * r;
      const float a0 = c * kPi * 0.5f + kPi;   // sup. izq. empieza en 180°
      for (int i = 0; i <= segs; ++i) { const float a = a0 + (float)i / (float)segs * kPi * 0.5f; add(ccx + std::cos(a) * r, ccy + std::sin(a) * r); }
    } else add(cxs[c], cys[c]);
  }
  if (s.skew != 0) {
    const float yc = s.y + s.h * 0.5f;
    for (int i = 0; i < o.n; ++i) o.x[i] -= s.skew * (o.y[i] - yc);
  }
  // normales salientes (horario en pantalla) con corrección de inglete
  for (int i = 0; i < o.n; ++i) {
    const int p = (i + o.n - 1) % o.n, q = (i + 1) % o.n;
    float d1x = o.x[i] - o.x[p], d1y = o.y[i] - o.y[p], d2x = o.x[q] - o.x[i], d2y = o.y[q] - o.y[i];
    float l1 = std::sqrt(d1x * d1x + d1y * d1y), l2 = std::sqrt(d2x * d2x + d2y * d2y);
    if (l1 < 1e-5f) { d1x = d2x; d1y = d2y; l1 = l2; }
    if (l2 < 1e-5f) { d2x = d1x; d2y = d1y; l2 = l1; }
    float n1x = l1 > 0 ? d1y / l1 : 0, n1y = l1 > 0 ? -d1x / l1 : 0, n2x = l2 > 0 ? d2y / l2 : 0, n2y = l2 > 0 ? -d2x / l2 : 0;
    float mx = n1x + n2x, my = n1y + n2y;
    const float ml = std::sqrt(mx * mx + my * my);
    if (ml < 1e-5f) { mx = n1x; my = n1y; } else { mx /= ml; my /= ml; }
    const float dp = std::max(0.35f, mx * n1x + my * n1y);
    o.nx[i] = mx; o.ny[i] = my; o.miter[i] = 1.0f / dp;
  }
}

Color gradY(const Shape& s, float y, Color top, Color bot) {
  const float t = s.h > 0 ? std::clamp((y - s.y) / s.h, 0.0f, 1.0f) : 0;
  return mix(top, bot, t);
}

}  // namespace

/* ======================= API ======================= */

bool init(Renderer& r) {
  g_r = &r;
  g_fontsOk = false;
  g_icons.clear();
  std::string txt;
  if (assetReadText("ui/fonts.json", txt)) {
    const nlohmann::json j = nlohmann::json::parse(txt, nullptr, false);
    if (!j.is_discarded() && j.contains("fonts")) {
      g_base = j.value("size", 36.0f);
      const float W = j.value("width", 1024.0f), H = j.value("height", 1024.0f);
      static const char* const names[FontCount] = {"reg", "semi", "bold", "boldi", "regi"};
      bool all = true;
      for (int fi = 0; fi < FontCount; ++fi) {
        FontData& f = g_font[fi];
        f = FontData{};
        std::fill(f.ascii, f.ascii + 128, (short)-1);
        if (!j["fonts"].contains(names[fi])) { all = false; continue; }
        const nlohmann::json& jf = j["fonts"][names[fi]];
        f.asc = jf.value("ascent", 0.0f); f.desc = jf.value("descent", 0.0f); f.cap = jf.value("cap", 0.0f); f.xh = jf.value("xh", 0.0f);
        for (const auto& a : jf["glyphs"]) {
          Glyph g;
          const int cp = a[0].get<int>(), x = a[1].get<int>(), y = a[2].get<int>(), w = a[3].get<int>(), h = a[4].get<int>();
          g.w = (float)w; g.h = (float)h; g.xoff = a[5].get<float>(); g.yoff = a[6].get<float>(); g.adv = a[7].get<float>();
          g.u0 = (float)x / W; g.v0 = (float)y / H; g.u1 = (float)(x + w) / W; g.v1 = (float)(y + h) / H; g.has = w > 0 && h > 0;
          f.g.emplace_back(cp, g);
        }
        std::sort(f.g.begin(), f.g.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (size_t i = 0; i < f.g.size(); ++i) if (f.g[i].first < 128) f.ascii[f.g[i].first] = (short)i;
        for (const auto& k : jf["kern"]) f.kern.emplace_back(((uint32_t)k[0].get<int>() << 16) | (uint32_t)k[1].get<int>(), k[2].get<float>());
        std::sort(f.kern.begin(), f.kern.end());
        f.ok = true;
      }
      g_fontsOk = all && r.loadHudFont("ui/fonts.png");
    }
  }
  txt.clear();
  if (assetReadText("ui/icons.json", txt)) {
    const nlohmann::json j = nlohmann::json::parse(txt, nullptr, false);
    if (!j.is_discarded() && j.contains("icons")) {
      const float W = j.value("width", 512.0f), H = j.value("height", 384.0f);
      for (auto it = j["icons"].begin(); it != j["icons"].end(); ++it) {
        IconUv e;
        std::snprintf(e.name, sizeof e.name, "%s", it.key().c_str());
        const float iw = it.value().value("w", 128.0f), ih = it.value().value("h", 128.0f);
        // medio texel hacia dentro: el filtrado lineal no mezcla el icono vecino
        e.u0 = it.value().value("u0", 0.0f) + 0.5f / W; e.v0 = it.value().value("v0", 0.0f) + 0.5f / H;
        e.u1 = it.value().value("u1", 0.0f) - 0.5f / W; e.v1 = it.value().value("v1", 0.0f) - 0.5f / H;
        e.aspect = iw / ih;
        g_icons.push_back(e);
      }
      r.loadHudAtlas("ui/icons.png");
    }
  }
  return g_fontsOk && !g_icons.empty();
}

void begin(Renderer& r) { flush(); g_r = &r; g_clipOn = false; g_alpha = 1; g_dx = g_dy = 0; }
void setAlpha(float a) { flush(); g_alpha = a; }
void setOffset(float dx, float dy) { flush(); g_dx = dx; g_dy = dy; }
bool fontsReady() { return g_fontsOk; }

void clip(float x, float y, float w, float h) { g_clip[0] = x; g_clip[1] = y; g_clip[2] = x + w; g_clip[3] = y + h; g_clipOn = true; }
void unclip() { g_clipOn = false; }

float textWidth(Font f, float px, const char* s, float spacing) {
  const FontData& fd = g_font[f];
  if (!fd.ok || !s) return 0;
  const float k = px / g_base;
  float w = 0;
  int prev = 0;
  int n = 0;
  for (const char* p = s; *p;) {
    const int cp = nextCp(p);
    const Glyph* g = glyphOf(fd, cp);
    if (!g) g = glyphOf(fd, '?');
    if (!g) continue;
    if (prev) w += kernOf(fd, prev, cp) * k;
    w += g->adv * k;
    prev = cp;
    ++n;
  }
  return w + spacing * (float)(n > 1 ? n - 1 : 0);
}

float capHeight(Font f, float px) { return g_font[f].cap * px / g_base; }

float baseline(Font f, float px, float top, float lineH) {
  const FontData& fd = g_font[f];
  const float k = px / g_base, a = fd.asc * k, d = -fd.desc * k;
  return top + (lineH - (a + d)) * 0.5f + a;
}

float text(Font f, float px, float x, float baseline, const char* s, Color c, float spacing, float shadow) {
  Flusher f_;
  const FontData& fd = g_font[f];
  if (!fd.ok || !s || !g_r) return 0;
  const float k = px / g_base;
  const int passes = shadow > 0 ? 2 : 1;
  float total = 0;
  for (int pass = 0; pass < passes; ++pass) {
    const bool sh = shadow > 0 && pass == 0;
    const Color cc = sh ? Color{0, 0, 0, c.a * 0.7f * std::min(1.0f, shadow)} : c;
    const float ox = sh ? px * 0.04f : 0, oy = sh ? px * 0.07f : 0;
    float pen = x;
    int prev = 0;
    for (const char* p = s; *p;) {
      const int cp = nextCp(p);
      const Glyph* g = glyphOf(fd, cp);
      if (!g) g = glyphOf(fd, '?');
      if (!g) continue;
      if (prev) pen += kernOf(fd, prev, cp) * k;
      if (g->has) {
        const float x0 = pen + g->xoff * k + ox, y0 = baseline + g->yoff * k + oy;
        quad(x0, y0, x0 + g->w * k, y0 + g->h * k, g->u0, g->v0 + 4.0f, g->u1, g->v1 + 4.0f, cc, cc);
      }
      pen += g->adv * k + spacing;
      prev = cp;
    }
    total = pen - x - spacing;
  }
  return total;
}

float textUp(Font f, float px, float bx, float by, const char* s, Color c, float spacing) {
  Flusher f_;
  const FontData& fd = g_font[f];
  if (!fd.ok || !s || !g_r) return 0;
  const float k = px / g_base;
  float pen = 0;
  int prev = 0;
  for (const char* p = s; *p;) {
    const int cp = nextCp(p);
    const Glyph* g = glyphOf(fd, cp);
    if (!g) g = glyphOf(fd, '?');
    if (!g) continue;
    if (prev) pen += kernOf(fd, prev, cp) * k;
    if (g->has) {  // el texto lee de abajo arriba (girado -90 grados): x del glifo -> -y de pantalla, y del glifo -> x de pantalla
      const float gx0 = pen + g->xoff * k, gx1 = gx0 + g->w * k, gy0 = g->yoff * k, gy1 = gy0 + g->h * k;
      const float u0 = g->u0, u1 = g->u1, v0 = g->v0 + 4.0f, v1 = g->v1 + 4.0f;
      put(bx + gy0, by - gx0, c, u0, v0); put(bx + gy0, by - gx1, c, u1, v0); put(bx + gy1, by - gx0, c, u0, v1);
      put(bx + gy0, by - gx1, c, u1, v0); put(bx + gy1, by - gx1, c, u1, v1); put(bx + gy1, by - gx0, c, u0, v1);
    }
    pen += g->adv * k + spacing;
    prev = cp;
  }
  return pen - spacing;
}

float textIn(Font f, float px, float x, float w, float cy, const char* s, Color c, Align al, float spacing, bool fit, float shadow) {
  float tw = textWidth(f, px, s, spacing);
  if (fit && tw > w && tw > 0) { const float k = w / tw; px *= k; spacing *= k; tw = w; }
  const float base = cy + capHeight(f, px) * 0.5f;
  const float tx = al == Center ? x + (w - tw) * 0.5f : (al == Right ? x + w - tw : x);
  text(f, px, tx, base, s, c, spacing, shadow);
  return tw;
}

const char* upper(const char* s) {
  static char ring[8][160];
  static int idx = 0;
  char* o = ring[idx++ & 7];
  size_t n = 0;
  for (const char* p = s; *p && n + 3 < 160;) {
    const unsigned char c = (unsigned char)*p;
    if (c < 0x80) { o[n++] = (char)std::toupper(c); ++p; }
    else if (c == 0xC3 && p[1]) {
      unsigned char d = (unsigned char)p[1];
      if (d >= 0xA0 && d <= 0xBE && d != 0xB7) d = (unsigned char)(d - 0x20);   // á é í ó ú ü ñ...
      o[n++] = (char)c; o[n++] = (char)d; p += 2;
    } else { o[n++] = *p++; }
  }
  o[n] = 0;
  return o;
}

/* ---------- formas ---------- */

void fill(const Shape& s, Color top, Color bottom) {
  Flusher f_;
  if (!g_r || s.w <= 0 || s.h <= 0 || outsideClip(s)) return;
  static Outline o;
  buildOutline(s, o);
  float cx = s.x + s.w * 0.5f, cy = s.y + s.h * 0.5f;
  const Color cc = gradY(s, cy, top, bottom);
  for (int i = 0; i < o.n; ++i) {
    const int j = (i + 1) % o.n;
    tri3(cx, cy, cc, o.x[i], o.y[i], gradY(s, o.y[i], top, bottom), o.x[j], o.y[j], gradY(s, o.y[j], top, bottom));
  }
}

void fillH(const Shape& s, Color left, Color right) {
  Flusher f_;
  if (!g_r || s.w <= 0 || s.h <= 0 || outsideClip(s)) return;
  static Outline o;
  buildOutline(s, o);
  const float cx = s.x + s.w * 0.5f, cy = s.y + s.h * 0.5f;
  auto cf = [&](float x) { return mix(left, right, s.w > 0 ? std::clamp((x - s.x) / s.w, 0.0f, 1.0f) : 0); };
  for (int i = 0; i < o.n; ++i) {
    const int j = (i + 1) % o.n;
    tri3(cx, cy, cf(cx), o.x[i], o.y[i], cf(o.x[i]), o.x[j], o.y[j], cf(o.x[j]));
  }
}

namespace {
void strip(const Outline& o, float d0, Color c0, float d1, Color c1) {
  // banda entre el contorno desplazado d0 y d1 a lo largo de las normales (positivo = hacia fuera)
  for (int i = 0; i < o.n; ++i) {
    const int j = (i + 1) % o.n;
    const float ax = o.x[i] + o.nx[i] * d0 * o.miter[i], ay = o.y[i] + o.ny[i] * d0 * o.miter[i];
    const float bx = o.x[i] + o.nx[i] * d1 * o.miter[i], by = o.y[i] + o.ny[i] * d1 * o.miter[i];
    const float cx = o.x[j] + o.nx[j] * d0 * o.miter[j], cy = o.y[j] + o.ny[j] * d0 * o.miter[j];
    const float dx = o.x[j] + o.nx[j] * d1 * o.miter[j], dy = o.y[j] + o.ny[j] * d1 * o.miter[j];
    tri3(ax, ay, c0, bx, by, c1, cx, cy, c0);
    tri3(cx, cy, c0, bx, by, c1, dx, dy, c1);
  }
}
}  // namespace

void stroke(const Shape& s, float w, Color c) {
  Flusher f_;
  if (!g_r || s.w <= 0 || s.h <= 0 || w <= 0 || outsideClip(s)) return;
  static Outline o;
  buildOutline(s, o);
  strip(o, 0, c, -w, c);
}

void glow(const Shape& s, float spread, Color c) {
  Flusher f_;
  if (!g_r || s.w <= 0 || s.h <= 0 || spread <= 0 || outsideClip(s)) return;
  static Outline o;
  buildOutline(s, o);
  Color c1 = c; c1.a = 0;
  strip(o, 0, c, spread, c1);
}

void glowIn(const Shape& s, float spread, Color c) {
  Flusher f_;
  if (!g_r || s.w <= 0 || s.h <= 0 || spread <= 0 || outsideClip(s)) return;
  static Outline o;
  buildOutline(s, o);
  Color c1 = c; c1.a = 0;
  strip(o, 0, c, -std::min(spread, std::min(s.w, s.h) * 0.5f), c1);
}

void rect(float x, float y, float w, float h, Color c) { Flusher f_;  quad(x, y, x + w, y + h, -1, 0, -1, 0, c, c); }
void rectV(float x, float y, float w, float h, Color top, Color bottom) { Flusher f_;  quad(x, y, x + w, y + h, -1, 0, -1, 0, top, bottom); }

void tri(float x0, float y0, float x1, float y1, float x2, float y2, Color c) { Flusher f_;  tri3(x0, y0, c, x1, y1, c, x2, y2, c); }

void poly(const float* pts, int n, Color c) {
  Flusher f_;
  for (int i = 1; i + 1 < n; ++i) tri3(pts[0], pts[1], c, pts[i * 2], pts[i * 2 + 1], c, pts[i * 2 + 2], pts[i * 2 + 3], c);
}

void line(float x0, float y0, float x1, float y1, float width, Color c) {
  Flusher f_;
  const float dx = x1 - x0, dy = y1 - y0, l = std::sqrt(dx * dx + dy * dy);
  if (l < 1e-4f) return;
  const float nx = -dy / l * width * 0.5f, ny = dx / l * width * 0.5f;
  tri3(x0 + nx, y0 + ny, c, x0 - nx, y0 - ny, c, x1 + nx, y1 + ny, c);
  tri3(x1 + nx, y1 + ny, c, x0 - nx, y0 - ny, c, x1 - nx, y1 - ny, c);
}

void disc(float cx, float cy, float r, Color c0, Color c1, float stop, float oy) {
  Flusher f_;
  if (!g_r || r <= 0) return;
  const int segs = std::clamp((int)(r * 0.7f) + 12, 16, 48);
  const float ccx = cx, ccy = cy + oy * r;
  const float rs = r * std::clamp(stop, 0.05f, 1.0f);
  // anillo interior con degradado (centro -> rs) y anillo liso exterior (rs -> r)
  for (int i = 0; i < segs; ++i) {
    const float a = (float)i / (float)segs * 2 * kPi, b = (float)(i + 1) / (float)segs * 2 * kPi;
    const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
    tri3(ccx, ccy, c0, cx + ca * rs, cy + sa * rs, c1, cx + cb * rs, cy + sb * rs, c1);
    if (rs < r - 0.01f) {
      tri3(cx + ca * rs, cy + sa * rs, c1, cx + ca * r, cy + sa * r, c1, cx + cb * r, cy + sb * r, c1);
      tri3(cx + ca * rs, cy + sa * rs, c1, cx + cb * r, cy + sb * r, c1, cx + cb * rs, cy + sb * rs, c1);
    }
  }
}

void ring(float cx, float cy, float r0, float r1, Color c0, Color c1, float a0, float a1) {
  Flusher f_;
  if (!g_r || r1 <= r0) return;
  const float R = std::max(r0, r1);
  const int full = std::clamp((int)(R * 0.7f) + 12, 16, 56);
  const int segs = std::max(2, (int)(full * std::fabs(a1 - a0) / (2 * kPi)));
  for (int i = 0; i < segs; ++i) {
    const float a = a0 + (a1 - a0) * (float)i / (float)segs, b = a0 + (a1 - a0) * (float)(i + 1) / (float)segs;
    const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
    tri3(cx + ca * r0, cy + sa * r0, c0, cx + ca * r1, cy + sa * r1, c1, cx + cb * r1, cy + sb * r1, c1);
    tri3(cx + ca * r0, cy + sa * r0, c0, cx + cb * r1, cy + sb * r1, c1, cx + cb * r0, cy + sb * r0, c0);
  }
}

/* ---------- iconos ---------- */

bool icon(const char* name, float x, float y, float w, float h, Color c) {
  Flusher f_;
  for (const IconUv& e : g_icons) {
    if (std::strcmp(e.name, name) != 0) continue;
    // ajusta sin deformar y centra dentro del cuadro
    float iw = w, ih = w / e.aspect;
    if (ih > h) { ih = h; iw = h * e.aspect; }
    const float ix = x + (w - iw) * 0.5f, iy = y + (h - ih) * 0.5f;
    quad(ix, iy, ix + iw, iy + ih, e.u0, e.v0, e.u1, e.v1, c, c);
    return true;
  }
  return false;
}

bool iconCentered(const char* name, float cx, float cy, float size, Color c) { return icon(name, cx - size * 0.5f, cy - size * 0.5f, size, size, c); }

/* ---------- componentes ---------- */

void steelPanel(float x, float y, float w, float h, float s) {
  const Shape sh = box(x, y, w, h, 3 * s);
  fill(sh, col::steelTop, col::steelBot);
  stroke(sh, std::max(1.0f, s), col::line);
  rect(x + 3 * s, y, w - 6 * s, 2 * s, col::acc);
}

void glassPanel(const Shape& sh, float s, float accentLeft, float accentRight) {
  glow(sh, 6 * s, alpha(col::neon, 0.22f));
  fill(sh, col::glassTop, col::glassBot);
  glowIn(sh, 8 * s, alpha(col::neon, 0.12f));
  stroke(sh, 1.5f * s, col::neon2);
  if (accentLeft > 0) rect(sh.x, sh.y + sh.cut[0], accentLeft, sh.h - sh.cut[0] - sh.cut[3], col::neon);
  if (accentRight > 0) rect(sh.x + sh.w - accentRight, sh.y + sh.cut[1], accentRight, sh.h - sh.cut[1] - sh.cut[2], col::neon);
}

void roundButton(float cx, float cy, float r, bool lit, Color ringc, float s) {
  // .tb: borde 2 px cian, fondo radial, resplandor exterior e interior
  ring(cx, cy, r, r + 8 * s, alpha(ringc, lit ? 0.5f : 0.3f), alpha(ringc, 0), 0, 6.2831853f);
  if (lit) disc(cx, cy, r, hex(0x3fe0ff, 0.55f), hex(0x0a2846, 0.8f), 1, 0);
  else disc(cx, cy, r, hex(0x1e466e, 0.78f), hex(0x06101e, 0.8f), 0.7f, -0.2f);
  ring(cx, cy, r - 9 * s, r, alpha(ringc, 0), alpha(ringc, 0.3f));
  ring(cx, cy, r - 2 * s, r, alpha(ringc, 0.85f), alpha(ringc, 0.85f));
}

}  // namespace av::ui
