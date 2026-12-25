#include "diag.h"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>

#ifdef ARENA_ANDROID
#include <android/log.h>
#endif

namespace av {

namespace {
DeviceInfo g_dev;
std::string g_path, g_prevCrash, g_gpuLine;
int g_fd = -1;
std::mutex g_mx;
const auto g_t0 = std::chrono::steady_clock::now();
// FPS: ventana de 30 s con un histograma de tiempos de cuadro (ms) para el 1 % más lento sin guardar cada cuadro
float g_acc = 0, g_worst = 0;
int g_frames = 0;
int g_hist[101] = {0};  // 0..99 ms y >= 100

void writeAll(const char* s, size_t n) {
  while (g_fd >= 0 && n > 0) {
    const ssize_t w = ::write(g_fd, s, n);
    if (w <= 0) break;
    s += w; n -= (size_t)w;
  }
}

bool startsWith(const std::string& s, const char* p) { return s.compare(0, std::strlen(p), p) == 0; }
}  // namespace

std::string socVendorOf(const std::string& boardIn, const std::string& hwIn, const std::string& socMfr) {
  auto low = [](std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; };
  const std::string m = low(socMfr), b = low(boardIn), h = low(hwIn);
  if (m.find("mediatek") != std::string::npos || m == "mtk") return "MediaTek";
  if (m.find("unisoc") != std::string::npos || m.find("spreadtrum") != std::string::npos || m == "sprd") return "Unisoc";
  if (m.find("qualcomm") != std::string::npos || m == "qti") return "Snapdragon";
  if (m.find("samsung") != std::string::npos) return "Exynos";
  if (m.find("google") != std::string::npos) return "Tensor";
  for (const std::string* s : {&b, &h}) {
    const std::string& x = *s;
    if (x.empty()) continue;
    if (startsWith(x, "mt") || x.find("mediatek") != std::string::npos) return "MediaTek";
    if (startsWith(x, "ums") || startsWith(x, "sp9") || startsWith(x, "sc9") || startsWith(x, "sc7") || startsWith(x, "t6") || startsWith(x, "t7") ||
        x.find("unisoc") != std::string::npos || x.find("sprd") != std::string::npos)
      return "Unisoc";
    if (startsWith(x, "exynos") || startsWith(x, "universal") || startsWith(x, "s5e") || startsWith(x, "erd")) return "Exynos";
    if (startsWith(x, "gs") || startsWith(x, "zuma")) return "Tensor";
    if (startsWith(x, "kirin") || startsWith(x, "hi6") || startsWith(x, "hi3")) return "Kirin";
    static const char* qc[] = {"msm", "sdm", "sm", "apq", "qcom", "lito", "kona", "lahaina", "taro", "kalama", "pineapple", "bengal", "holi",
                               "trinket", "atoll", "khaje", "parrot", "crow", "blair", "monaco", "sun", "cliffs", "volcano", "pitti"};
    for (const char* p : qc) if (startsWith(x, p)) return "Snapdragon";
  }
  return "";
}

void diagSetDevice(const DeviceInfo& d) { g_dev = d; }
const DeviceInfo& diagDevice() { return g_dev; }
const std::string& diagPath() { return g_path; }
int diagFd() { return g_fd; }
const std::string& diagPrevCrash() { return g_prevCrash; }
void diagSetGpuLine(const std::string& s) { g_gpuLine = s; }

void diagOpen(const std::string& dir) {
  if (dir.empty()) return;
  const std::string cur = dir + "/diagnostico.txt", prev = dir + "/diagnostico_anterior.txt";
  // ¿terminó mal la sesión anterior? El manejador de señales deja «!!! CERRADO POR» en el archivo.
  if (std::FILE* f = std::fopen(cur.c_str(), "rb")) {
    static char line[512];
    while (std::fgets(line, sizeof line, f)) {
      if (std::strstr(line, "!!! CERRADO POR")) {
        g_prevCrash = line;
        while (!g_prevCrash.empty() && (g_prevCrash.back() == '\n' || g_prevCrash.back() == '\r')) g_prevCrash.pop_back();
      }
    }
    std::fclose(f);
    std::rename(cur.c_str(), prev.c_str());
  }
  g_fd = ::open(cur.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644);
  if (g_fd >= 0) g_path = cur;
  if (!g_prevCrash.empty()) diagLog("la sesión anterior se cerró por un error: %s", g_prevCrash.c_str());
}

void diagLog(const char* fmt, ...) {
  char msg[1024];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(msg, sizeof msg, fmt, ap);
  va_end(ap);
#ifdef ARENA_ANDROID
  __android_log_print(ANDROID_LOG_INFO, "arenavector", "%s", msg);
#else
  std::fprintf(stderr, "[diag] %s\n", msg);
#endif
  const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_t0).count();
  char line[1100];
  const int n = std::snprintf(line, sizeof line, "[%7.1f] %s\n", t, msg);
  std::lock_guard<std::mutex> lk(g_mx);
  if (n > 0) writeAll(line, std::min((size_t)n, sizeof line - 1));
}

void diagRaw(const std::string& text) {
  std::lock_guard<std::mutex> lk(g_mx);
  writeAll(text.data(), text.size());
  if (text.empty() || text.back() != '\n') writeAll("\n", 1);
}

void diagFrame(float dt, float resScale) {
  if (!(dt > 0) || dt > 2.0f) return;  // pausas y cargas no cuentan
  g_acc += dt; ++g_frames;
  g_worst = std::max(g_worst, dt);
  g_hist[std::min(100, (int)(dt * 1000.0f))]++;
  if (g_acc < 30.0f) return;
  // 1 % más lento: el umbral por encima del cual queda el 1 % de los cuadros
  int need = std::max(1, g_frames / 100), ms = 100;
  for (int i = 100, c = 0; i >= 0; --i) { c += g_hist[i]; if (c >= need) { ms = i; break; } }
  diagLog("rendimiento: %.1f FPS de media, 1%% más lento %d ms (%.0f FPS), peor cuadro %.0f ms, resolución %.0f %%", (double)g_frames / (double)g_acc, ms,
          ms > 0 ? 1000.0 / ms : 999.0, (double)g_worst * 1000.0, (double)resScale * 100.0);
  g_acc = 0; g_frames = 0; g_worst = 0;
  std::memset(g_hist, 0, sizeof g_hist);
}

std::string diagSummary() {
  const DeviceInfo& d = g_dev;
  std::string s;
  if (!d.model.empty()) {
    s = d.manufacturer + " " + d.model;
    const std::string chip = d.soc.empty() ? d.board : d.soc;
    if (!d.socVendor.empty() || !chip.empty()) s += "  |  " + d.socVendor + (chip.empty() ? "" : " " + chip);
    char b[64];
    std::snprintf(b, sizeof b, "  |  %d MB", d.ramMB);
    s += b;
    if (!d.android.empty()) s += "  |  Android " + d.android;
    if (!d.abiApp.empty()) s += "  |  " + d.abiApp;
  }
  if (!g_gpuLine.empty()) s += (s.empty() ? "" : "\n") + g_gpuLine;
  return s;
}

}  // namespace av
