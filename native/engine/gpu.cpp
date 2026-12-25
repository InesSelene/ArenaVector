#include "gpu.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "gl_api.h"

#ifndef GL_MAX_SAMPLES
#define GL_MAX_SAMPLES 0x8D57
#endif
#ifndef GL_NUM_EXTENSIONS
#define GL_NUM_EXTENSIONS 0x821D
#endif
#ifndef GL_SHADING_LANGUAGE_VERSION
#define GL_SHADING_LANGUAGE_VERSION 0x8B8C
#endif
#ifndef GL_MAX_VERTEX_UNIFORM_VECTORS
#define GL_MAX_VERTEX_UNIFORM_VECTORS 0x8DFB
#define GL_MAX_FRAGMENT_UNIFORM_VECTORS 0x8DFD
#define GL_MAX_VARYING_VECTORS 0x8DFC
#endif
#ifndef GL_HIGH_FLOAT
#define GL_HIGH_FLOAT 0x8DF2
#endif
#ifndef GL_VERTEX_ARRAY_BINDING
#define GL_VERTEX_ARRAY_BINDING 0x85B5
#endif

namespace av {

namespace {
GpuCaps g_caps;

// VAO de OES_vertex_array_object (ES2)
using PfnGenVao = void (*)(GLsizei, GLuint*);
using PfnBindVao = void (*)(GLuint);
using PfnDelVao = void (*)(GLsizei, const GLuint*);
PfnGenVao g_genOes = nullptr;
PfnBindVao g_bindOes = nullptr;
PfnDelVao g_delOes = nullptr;
enum class VaoMode { Native, Oes, Emulated } g_vaoMode = VaoMode::Native;

// VAO emulado: estado de 4 atributos + búfer de índices; id = índice + 1
struct EmuAttr { bool on = false; GLuint buf = 0; GLint size = 0; GLenum type = 0; GLboolean norm = GL_FALSE; GLsizei stride = 0; size_t off = 0; };
struct EmuVao { bool used = false; EmuAttr a[4]; GLuint ibo = 0; };
std::vector<EmuVao> g_emu;
unsigned g_curVao = 0;
bool g_attrOn[4] = {false, false, false, false};

bool hasWord(const std::string& list, const char* name) {
  const size_t n = std::strlen(name);
  for (size_t p = list.find(name); p != std::string::npos; p = list.find(name, p + 1)) {
    const bool l = p == 0 || list[p - 1] == ' ', r = p + n >= list.size() || list[p + n] == ' ';
    if (l && r) return true;
  }
  return false;
}

int geti(GLenum e) {
  GLint v = 0;
  glGetIntegerv(e, &v);
  if (glGetError() != GL_NO_ERROR) return 0;
  return v;
}

const char* str(GLenum e) {
  const GLubyte* s = glGetString(e);
  return s ? (const char*)s : "";
}

int firstNumber(const std::string& s, size_t from, size_t* end = nullptr) {
  size_t i = from;
  while (i < s.size() && !std::isdigit((unsigned char)s[i])) ++i;
  if (i >= s.size()) return 0;
  const int v = std::atoi(s.c_str() + i);
  while (i < s.size() && std::isdigit((unsigned char)s[i])) ++i;
  if (end) *end = i;
  return v;
}
}  // namespace

const char* gpuFamilyName(GpuFamily f) {
  switch (f) {
    case GpuFamily::Adreno: return "Adreno";
    case GpuFamily::Mali: return "Mali";
    case GpuFamily::MaliUtgard: return "Mali (Utgard)";
    case GpuFamily::PowerVR: return "PowerVR";
    case GpuFamily::Xclipse: return "Xclipse";
    case GpuFamily::Desktop: return "PC";
    default: return "desconocida";
  }
}

bool GpuCaps::hasExt(const char* name) const { return hasWord(exts, name); }
const GpuCaps& gpu() { return g_caps; }

void gpuClassify(GpuCaps& c) {
  std::string r = c.renderer;
  for (char& ch : r) ch = (char)std::tolower((unsigned char)ch);
  c.family = GpuFamily::Unknown; c.series = 0; c.gen = 0; c.cores = 0;
  size_t p;
  if ((p = r.find("adreno")) != std::string::npos) {
    c.family = GpuFamily::Adreno;
    c.series = firstNumber(r, p);
  } else if ((p = r.find("mali")) != std::string::npos || (p = r.find("immortalis")) != std::string::npos) {
    size_t q = r.find('-', p);
    if (q == std::string::npos) q = p + 4;
    else ++q;
    if (q < r.size() && (r[q] == 'g' || r[q] == 't')) { c.gen = (char)std::toupper((unsigned char)r[q]); c.family = GpuFamily::Mali; }
    c.series = firstNumber(r, q);
    if (!c.gen) c.family = (c.series >= 400 && c.series < 500) ? GpuFamily::MaliUtgard : GpuFamily::Mali;
    if (r.find("immortalis") != std::string::npos) { c.family = GpuFamily::Mali; c.gen = 'G'; }
    size_t m = r.find(" mc");
    if (m == std::string::npos) m = r.find(" mp");
    if (m != std::string::npos) c.cores = firstNumber(r, m);
  } else if ((p = r.find("powervr")) != std::string::npos) {
    c.family = GpuFamily::PowerVR;
    static const struct { const char* k; char g; } kinds[] = {{"bxm", 'B'}, {"bxe", 'B'}, {"dxt", 'D'}, {"ge", 'E'}, {"gm", 'M'}, {"gx", 'X'}, {"sgx", 'X'}, {"gt", 'X'}};
    for (const auto& k : kinds) {
      const size_t q = r.find(k.k, p + 7);
      if (q != std::string::npos) { c.gen = k.g; c.series = firstNumber(r, q); break; }
    }
  } else if ((p = r.find("xclipse")) != std::string::npos) {
    c.family = GpuFamily::Xclipse;
    c.series = firstNumber(r, p);
  } else if (r.find("llvmpipe") != std::string::npos || r.find("mesa") != std::string::npos || r.find("geforce") != std::string::npos ||
             r.find("radeon") != std::string::npos || r.find("intel") != std::string::npos || r.find("nvidia") != std::string::npos) {
    c.family = GpuFamily::Desktop;
  }
}

void gpuDetect(int es, void* (*getProc)(const char*), bool strict) {
  GpuCaps c;
  while (glGetError() != GL_NO_ERROR) {}
  c.es = es;
  c.vendor = str(GL_VENDOR); c.renderer = str(GL_RENDERER); c.version = str(GL_VERSION); c.glsl = str(GL_SHADING_LANGUAGE_VERSION);
  {  // "OpenGL ES 3.2 V@..." -> 3.2
    const size_t p = c.version.find("ES ");
    if (p != std::string::npos && p + 5 <= c.version.size()) c.esMinor = c.version[p + 5] - '0';
  }
#ifndef ARENA_ANDROID
  if (es == 0) {  // núcleo de escritorio: glGetString(GL_EXTENSIONS) no vale
    const int n = geti(GL_NUM_EXTENSIONS);
    for (int i = 0; i < n; ++i) { const GLubyte* e = glGetStringi(GL_EXTENSIONS, (GLuint)i); if (e) { c.exts += (const char*)e; c.exts += ' '; } }
  } else
#endif
    c.exts = str(GL_EXTENSIONS);
  while (glGetError() != GL_NO_ERROR) {}
  gpuClassify(c);
  c.maxTex = geti(GL_MAX_TEXTURE_SIZE);
  c.maxAttribs = geti(GL_MAX_VERTEX_ATTRIBS);
  c.maxTexUnits = geti(GL_MAX_TEXTURE_IMAGE_UNITS);
  if (es != 0) {
    c.maxVertUniforms = geti(GL_MAX_VERTEX_UNIFORM_VECTORS);
    c.maxFragUniforms = geti(GL_MAX_FRAGMENT_UNIFORM_VECTORS);
    c.maxVaryings = geti(GL_MAX_VARYING_VECTORS);
  } else {
    c.maxVertUniforms = geti(0x8B4A /* GL_MAX_VERTEX_UNIFORM_COMPONENTS */) / 4;
    c.maxFragUniforms = geti(0x8B49 /* GL_MAX_FRAGMENT_UNIFORM_COMPONENTS */) / 4;
    c.maxVaryings = geti(0x8B4B /* GL_MAX_VARYING_FLOATS */) / 4;
  }
  c.aniso = c.hasExt("GL_EXT_texture_filter_anisotropic");
  c.astc = c.hasExt("GL_KHR_texture_compression_astc_ldr");
  if (es == 2) {
    c.simulated = strict;
    c.vao = !strict && c.hasExt("GL_OES_vertex_array_object");
    c.uint32Idx = !strict && c.hasExt("GL_OES_element_index_uint");
    c.derivatives = !strict && c.hasExt("GL_OES_standard_derivatives");
    c.depth24 = !strict && c.hasExt("GL_OES_depth24");
    c.npot = !strict && c.hasExt("GL_OES_texture_npot");
    c.etc2 = false;
    c.shadow = false;  // sin sampler2DShadow: las sombras quedan apagadas (calidad Baja forzada)
    c.msaa = false;
    c.maxSamples = 0;
    GLint range[2] = {0, 0}, prec = 0;
    glGetShaderPrecisionFormat(GL_FRAGMENT_SHADER, GL_HIGH_FLOAT, range, &prec);
    c.highpFrag = !strict && glGetError() == GL_NO_ERROR && prec > 0;
    if (strict) c.aniso = false;
  } else {
    c.etc2 = es == 3;
    c.maxSamples = geti(GL_MAX_SAMPLES);
    c.msaa = c.maxSamples >= 2;
  }
  // VAO: nativo, extensión o emulado
  g_genOes = nullptr; g_bindOes = nullptr; g_delOes = nullptr;
  if (es == 2) {
    if (c.vao && getProc) {
      g_genOes = (PfnGenVao)getProc("glGenVertexArraysOES");
      g_bindOes = (PfnBindVao)getProc("glBindVertexArrayOES");
      g_delOes = (PfnDelVao)getProc("glDeleteVertexArraysOES");
    }
    if (!g_genOes || !g_bindOes || !g_delOes) c.vao = false;
    g_vaoMode = c.vao ? VaoMode::Oes : VaoMode::Emulated;
  } else {
    g_vaoMode = VaoMode::Native;
  }
  g_emu.clear(); g_curVao = 0;
  for (bool& b : g_attrOn) b = false;
  while (glGetError() != GL_NO_ERROR) {}
  g_caps = c;
}

int gpuRecommendQuality(const GpuCaps& c, const DeviceInfo& d) {
  int q = 0;
  const int s = c.series;
  switch (c.family) {
    case GpuFamily::Adreno:
      if (s >= 825) q = 2;                     // 825/830/840: 8s Gen 4, 8 Elite y siguientes
      else if (s >= 800) q = 1;                // 810: 7s Gen 3 (gama media)
      else if (s >= 730) q = 2;                // 730/732/735/740/750: 8 Gen 1-3, 7+ Gen 3
      else if (s >= 700) q = 1;                // 710/720/722/725 (gama media nueva)
      else if (s >= 650) q = 2;                // 865/870/888
      else if (s >= 618) q = 1;                // 720G/730G/750G/765G/778G/845/855
      else q = 0;                              // 3xx, 4xx, 5xx, 605-616
      break;
    case GpuFamily::Mali:
      if (c.gen == 'T') q = 0;
      else if (s >= 700 || (s >= 615 && s < 700 && c.cores >= 6)) q = 2;  // G710/G715/G720/G925, Immortalis, G615 MC6
      else if (s >= 600 || s == 68 || s >= 76) q = 1;                     // G610/G615, G68, G76/G77/G78
      else q = 0;                                                          // G31/G51/G52/G57/G71/G72
      break;
    case GpuFamily::Xclipse: q = s >= 900 ? 2 : 1; break;
    case GpuFamily::PowerVR: q = c.gen == 'D' ? 2 : (c.gen == 'B' ? 1 : 0); break;  // DXT (Tensor G5) = Alta; BXM = Media;  // GE8xxx/GM9xxx/SGX: Baja
    case GpuFamily::Desktop: q = 2; break;
    default: q = 0; break;
  }
  // Ultra (sombras 4096/2048, sin medir aún en teléfonos): solo lo más alto de cada marca y con 8 GB o más
  if (q == 2 && d.ramMB >= 7500 &&
      ((c.family == GpuFamily::Adreno && s >= 830) || (c.family == GpuFamily::Mali && c.gen == 'G' && s >= 920) || (c.family == GpuFamily::Xclipse && s >= 950)))
    q = 3;
  if (c.es == 2) q = 0;
  if (d.lowRam || (d.ramMB > 0 && d.ramMB < 3500)) q = 0;  // 2-3 GB (Android Go)
  else if (d.ramMB > 0 && d.ramMB < 5500 && q > 1) q = 1;   // 4 GB: como mucho Media
  else if (d.ramMB > 0 && d.ramMB < 7500 && q > 2) q = 2;   // 6 GB: como mucho Alta
  return q;
}

std::string gpuLine() {
  const GpuCaps& c = g_caps;
  char b[200];
  std::snprintf(b, sizeof b, "%s  |  %s%s%s", c.renderer.c_str(), c.es == 0 ? "GL " : (c.es == 2 ? "GLES 2.0" : "GLES 3."), c.es == 0 ? c.version.substr(0, 3).c_str() : "",
                c.es == 3 ? std::to_string(c.esMinor).c_str() : (c.simulated ? " (simulado)" : ""));
  return b;
}

std::string gpuReport() {
  const GpuCaps& c = g_caps;
  char b[1024];
  std::snprintf(b, sizeof b,
                "GPU: %s | %s\nGL: %s | GLSL: %s\nAPI usada: %s | familia %s, serie %d%s%c, núcleos %d\n"
                "Capacidades: VAO %s, índices 32 bits %s, derivadas %s, depth24 %s, NPOT %s, highp en fragmento %s, sombras %s, MSAA %s (máx %d), anisotropía %s, ETC2 %s, ASTC %s\n"
                "Límites: textura %d, uniformes vértice %d / fragmento %d, varyings %d, atributos %d, unidades de textura %d\n",
                c.vendor.c_str(), c.renderer.c_str(), c.version.c_str(), c.glsl.c_str(), c.es == 0 ? "GL escritorio" : (c.es == 2 ? "OpenGL ES 2.0 (respaldo)" : "OpenGL ES 3"),
                gpuFamilyName(c.family), c.series, c.gen ? " gen " : "", c.gen ? c.gen : ' ', c.cores, c.vao ? (g_vaoMode == VaoMode::Oes ? "OES" : "sí") : "emulado",
                c.uint32Idx ? "sí" : "no", c.derivatives ? "sí" : "no", c.depth24 ? "sí" : "no", c.npot ? "sí" : "no", c.highpFrag ? "sí" : "no", c.shadow ? "sí" : "no",
                c.msaa ? "sí" : "no", c.maxSamples, c.aniso ? "sí" : "no", c.etc2 ? "sí" : "no", c.astc ? "sí" : "no", c.maxTex, c.maxVertUniforms, c.maxFragUniforms,
                c.maxVaryings, c.maxAttribs, c.maxTexUnits);
  return std::string(b) + "Extensiones: " + c.exts + "\n";
}

// ---------------- VAO ----------------
unsigned vaoNew() {
  GLuint v = 0;
  switch (g_vaoMode) {
    case VaoMode::Native: glGenVertexArrays(1, &v); return v;
    case VaoMode::Oes: g_genOes(1, &v); return v;
    default:
      for (size_t i = 0; i < g_emu.size(); ++i) if (!g_emu[i].used) { g_emu[i] = EmuVao{}; g_emu[i].used = true; return (unsigned)i + 1; }
      g_emu.emplace_back(); g_emu.back().used = true;
      return (unsigned)g_emu.size();
  }
}

void vaoBind(unsigned v) {
  switch (g_vaoMode) {
    case VaoMode::Native: glBindVertexArray(v); return;
    case VaoMode::Oes: g_bindOes(v); return;
    default: break;
  }
  g_curVao = v;
  const EmuVao* e = (v >= 1 && v <= g_emu.size() && g_emu[v - 1].used) ? &g_emu[v - 1] : nullptr;
  for (unsigned i = 0; i < 4; ++i) {
    const bool on = e && e->a[i].on;
    if (on) {
      const EmuAttr& a = e->a[i];
      glBindBuffer(GL_ARRAY_BUFFER, a.buf);
      glVertexAttribPointer(i, a.size, a.type, a.norm, a.stride, (const void*)a.off);
    }
    if (on != g_attrOn[i]) { if (on) glEnableVertexAttribArray(i); else glDisableVertexAttribArray(i); g_attrOn[i] = on; }
  }
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, e ? e->ibo : 0);
}

void vaoFree(unsigned v) {
  if (!v) return;
  switch (g_vaoMode) {
    case VaoMode::Native: { GLuint x = v; glDeleteVertexArrays(1, &x); return; }
    case VaoMode::Oes: { GLuint x = v; g_delOes(1, &x); return; }
    default:
      if (v <= g_emu.size()) g_emu[v - 1] = EmuVao{};
      if (g_curVao == v) g_curVao = 0;
  }
}

void vaoAttrib(unsigned idx, int size, unsigned type, bool normalized, int stride, size_t offset) {
  glEnableVertexAttribArray(idx);
  glVertexAttribPointer(idx, size, type, normalized ? GL_TRUE : GL_FALSE, stride, (const void*)offset);
  if (g_vaoMode != VaoMode::Emulated || idx >= 4) return;
  g_attrOn[idx] = true;
  if (g_curVao < 1 || g_curVao > g_emu.size()) return;
  EmuAttr& a = g_emu[g_curVao - 1].a[idx];
  GLint buf = 0;
  glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buf);
  a.on = true; a.buf = (GLuint)buf; a.size = size; a.type = type; a.norm = normalized ? GL_TRUE : GL_FALSE; a.stride = stride; a.off = offset;
}

void vaoElements(unsigned ibo) {
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
  if (g_vaoMode == VaoMode::Emulated && g_curVao >= 1 && g_curVao <= g_emu.size()) g_emu[g_curVao - 1].ibo = ibo;
}

// ---------------- shaders ----------------
std::string shaderPrelude(bool fragment, bool fast) {
  const GpuCaps& c = g_caps;
  std::string s;
  if (c.es == 0) {
    s = "#version 330 core\n#define AV_SHADOW 1\n#define AV_DERIV 1\n#define AV_FRAG_OUT out vec4 oCol;\n";
  } else if (c.es == 3) {
    s = "#version 300 es\n";
    // precisión media en el fragmento de los pases simples (HUD, efectos, copia, resplandor): más rápido en Mali/PowerVR
    s += fragment && shaderFragMediump(fast) ? "precision mediump float;\n" : "precision highp float;\n";
    s += "precision highp int;\n";
    if (fragment) s += "precision highp sampler2DShadow;\n";  // GLSL ES 3.00 no da precisión por defecto a sampler2DShadow
    s += "#define AV_SHADOW 1\n#define AV_DERIV 1\n#define AV_FRAG_OUT out vec4 oCol;\n";
  } else {
    s = "#version 100\n";
    if (fragment && c.derivatives) s += "#extension GL_OES_standard_derivatives : enable\n#define AV_DERIV 1\n";
    if (fragment) s += shaderFragMediump(fast) ? "precision mediump float;\n" : "precision highp float;\n";
    else s += "precision highp float;\n";
    s += "#define AV_ES2 1\n#define AV_FRAG_OUT\n#define oCol gl_FragColor\n";
  }
  return s;
}

bool shaderFragMediump(bool fast) {
  const GpuCaps& c = g_caps;
  if (c.es == 0) return false;
  if (c.es == 3) return fast;
  return fast || !c.highpFrag;
}

namespace {
/// Nombres de los uniformes declarados en un shader («uniform tipo a, b[4];» -> a, b).
std::vector<std::string> uniformNames(const char* src) {
  std::vector<std::string> out;
  for (const char* q = std::strstr(src, "uniform "); q; q = std::strstr(q + 1, "uniform ")) {
    if (q != src && q[-1] != '\n') continue;
    const char* semi = std::strchr(q, ';');
    if (!semi) break;
    std::string decl(q + 8, semi);
    size_t sp = decl.find(' ');
    if (sp == std::string::npos) continue;
    std::string names = decl.substr(sp + 1), cur;
    for (char ch : names + ",") {
      if (ch == ',') { if (!cur.empty()) { const size_t br = cur.find('['); out.push_back(br == std::string::npos ? cur : cur.substr(0, br)); } cur.clear(); }
      else if (ch != ' ') cur += ch;
    }
  }
  return out;
}
}  // namespace

std::string shaderTranslate(const char* body, bool fragment, const char* fragBody, bool fragMediump) {
  std::string s = body;
  // Un uniforme que está en los dos shaders debe tener la misma precisión (GLSL ES): si el fragmento va en mediump, en el vértice se marca mediump.
  std::vector<std::string> shared;
  if (!fragment && fragBody && fragMediump && g_caps.es != 0) shared = uniformNames(fragBody);
  if (g_caps.es != 2 && shared.empty()) return s;
  std::string o;
  o.reserve(s.size() + 64);
  size_t i = 0;
  while (i < s.size()) {
    size_t e = s.find('\n', i);
    if (e == std::string::npos) e = s.size();
    std::string line = s.substr(i, e - i);
    // layout(location=N) fuera (los atributos se enlazan por nombre antes de enlazar el programa)
    if (line.compare(0, 7, "layout(") == 0) { const size_t r = line.find(')'); if (r != std::string::npos) line = line.substr(r + 1); while (!line.empty() && line[0] == ' ') line.erase(0, 1); }
    if (g_caps.es == 2) {
      if (line.compare(0, 3, "in ") == 0) line = (fragment ? "varying " : "attribute ") + line.substr(3);
      else if (!fragment && line.compare(0, 4, "out ") == 0) line = "varying " + line.substr(4);
    }
    if (!shared.empty() && line.compare(0, 8, "uniform ") == 0 && line.find(';') != std::string::npos && line.find("sampler") == std::string::npos) {
      // «uniform vec3 a, b;» -> una declaración por nombre, mediump si el fragmento también la declara
      const size_t sp = line.find(' ', 8), semi = line.find(';');
      if (sp != std::string::npos && sp < semi) {
        const std::string type = line.substr(8, sp - 8), rest = line.substr(semi + 1);
        std::string names = line.substr(sp + 1, semi - sp - 1), cur, outl;
        for (char ch : names + ",") {
          if (ch == ',') {
            if (!cur.empty()) {
              const size_t br = cur.find('[');
              const std::string base = br == std::string::npos ? cur : cur.substr(0, br);
              const bool sh = std::find(shared.begin(), shared.end(), base) != shared.end();
              outl += "uniform " + std::string(sh ? "mediump " : "") + type + " " + cur + ";";
            }
            cur.clear();
          } else if (ch != ' ') cur += ch;
        }
        line = outl + rest;
      }
    }
    if (g_caps.es != 2) { o += line; o += '\n'; i = e + 1; continue; }
    for (size_t p = line.find("texture("); p != std::string::npos; p = line.find("texture(", p + 9)) {
      if (p > 0 && (std::isalnum((unsigned char)line[p - 1]) || line[p - 1] == '_')) continue;
      line.replace(p, 8, "texture2D(");
    }
    o += line;
    o += '\n';
    i = e + 1;
  }
  return o;
}

}  // namespace av
