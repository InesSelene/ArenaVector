// Dispositivo de audio de Android.
//  1) AAudio (Android 8+, se carga con dlopen para seguir admitiendo Android 7): float estéreo a 48 kHz, baja latencia, búfer que crece
//     solo si hay cortes (xruns; habitual en MediaTek/Unisoc de gama baja) y reapertura si cambia la salida (auriculares, Bluetooth).
//  2) OpenSL ES (Android 7, o si AAudio falla o no da 48 kHz): cola de 6 buferes de 10 ms, PCM de 16 bits.
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#include <dlfcn.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

#include "audio.h"
#include "diag.h"

namespace av {

namespace {

// ---------------- AAudio (punteros cargados con dlsym; tipos opacos propios para no depender de la API 26 al compilar) ----------------
struct AAStream;
struct AABuilder;
using AADataCb = int32_t (*)(AAStream*, void*, void*, int32_t);
using AAErrCb = void (*)(AAStream*, void*, int32_t);
constexpr int32_t kAA_OK = 0, kAA_DIR_OUT = 0, kAA_FMT_FLOAT = 2, kAA_SHARED = 1, kAA_LOW_LATENCY = 12, kAA_CONTINUE = 0, kAA_USAGE_GAME = 14;

struct AAApi {
  bool ok = false;
  int32_t (*createBuilder)(AABuilder**) = nullptr;
  void (*setDirection)(AABuilder*, int32_t) = nullptr;
  void (*setFormat)(AABuilder*, int32_t) = nullptr;
  void (*setChannels)(AABuilder*, int32_t) = nullptr;
  void (*setRate)(AABuilder*, int32_t) = nullptr;
  void (*setSharing)(AABuilder*, int32_t) = nullptr;
  void (*setPerf)(AABuilder*, int32_t) = nullptr;
  void (*setUsage)(AABuilder*, int32_t) = nullptr;  // API 28 (puede faltar)
  void (*setDataCb)(AABuilder*, AADataCb, void*) = nullptr;
  void (*setErrCb)(AABuilder*, AAErrCb, void*) = nullptr;
  int32_t (*open)(AABuilder*, AAStream**) = nullptr;
  int32_t (*delBuilder)(AABuilder*) = nullptr;
  int32_t (*start)(AAStream*) = nullptr;
  int32_t (*pause)(AAStream*) = nullptr;
  int32_t (*close)(AAStream*) = nullptr;
  int32_t (*getRate)(AAStream*) = nullptr;
  int32_t (*getBurst)(AAStream*) = nullptr;
  int32_t (*getCapacity)(AAStream*) = nullptr;
  int32_t (*setBufSize)(AAStream*, int32_t) = nullptr;
  int32_t (*getXRuns)(AAStream*) = nullptr;
} aa;

void* g_aaLib = nullptr;
AAStream* g_aaStream = nullptr;
std::atomic<int> g_aaXruns{0};
std::atomic<int> g_aaBuf{0};
std::atomic<bool> g_aaRestarting{false};
bool g_paused = false;
std::mutex g_aaMx;  // abrir/cerrar/pausar AAudio desde el hilo del juego o el de reapertura

bool loadAAudio() {
  if (aa.ok) return true;
  if (!g_aaLib) g_aaLib = dlopen("libaaudio.so", RTLD_NOW);
  if (!g_aaLib) return false;
#define L(field, name) aa.field = reinterpret_cast<decltype(aa.field)>(dlsym(g_aaLib, name))
  L(createBuilder, "AAudio_createStreamBuilder"); L(setDirection, "AAudioStreamBuilder_setDirection"); L(setFormat, "AAudioStreamBuilder_setFormat");
  L(setChannels, "AAudioStreamBuilder_setChannelCount"); L(setRate, "AAudioStreamBuilder_setSampleRate"); L(setSharing, "AAudioStreamBuilder_setSharingMode");
  L(setPerf, "AAudioStreamBuilder_setPerformanceMode"); L(setUsage, "AAudioStreamBuilder_setUsage"); L(setDataCb, "AAudioStreamBuilder_setDataCallback");
  L(setErrCb, "AAudioStreamBuilder_setErrorCallback"); L(open, "AAudioStreamBuilder_openStream"); L(delBuilder, "AAudioStreamBuilder_delete");
  L(start, "AAudioStream_requestStart"); L(pause, "AAudioStream_requestPause"); L(close, "AAudioStream_close"); L(getRate, "AAudioStream_getSampleRate");
  L(getBurst, "AAudioStream_getFramesPerBurst"); L(getCapacity, "AAudioStream_getBufferCapacityInFrames"); L(setBufSize, "AAudioStream_setBufferSizeInFrames");
  L(getXRuns, "AAudioStream_getXRunCount");
#undef L
  aa.ok = aa.createBuilder && aa.setDirection && aa.setFormat && aa.setChannels && aa.setRate && aa.setSharing && aa.setPerf && aa.setDataCb && aa.setErrCb &&
          aa.open && aa.delBuilder && aa.start && aa.pause && aa.close && aa.getRate && aa.getBurst && aa.getCapacity && aa.setBufSize && aa.getXRuns;
  return aa.ok;
}

int32_t aaData(AAStream* s, void*, void* data, int32_t frames) {
  audio().render(static_cast<float*>(data), frames);
  // cortes: el búfer crece de ráfaga en ráfaga (hasta la capacidad) para que no se repitan
  const int x = aa.getXRuns(s);
  if (x > g_aaXruns.load(std::memory_order_relaxed)) {
    g_aaXruns.store(x, std::memory_order_relaxed);
    const int cap = aa.getCapacity(s), burst = std::max(1, aa.getBurst(s));
    const int want = std::min(cap, g_aaBuf.load(std::memory_order_relaxed) + burst);
    if (want > 0) g_aaBuf.store(aa.setBufSize(s, want) > 0 ? want : g_aaBuf.load(), std::memory_order_relaxed);
  }
  return kAA_CONTINUE;
}

bool openAAudio();
bool openSL();
void pauseSL();
void closeAAudio() {
  if (g_aaStream) { aa.close(g_aaStream); g_aaStream = nullptr; }
}

void aaError(AAStream*, void*, int32_t err) {
  // salida desconectada (auriculares, Bluetooth) u otro fallo: se reabre desde otro hilo (no se puede cerrar desde este callback)
  if (g_aaRestarting.exchange(true)) return;
  std::thread([err]() {
    diagLog("audio: AAudio error %d, reabriendo la salida", (int)err);
    std::lock_guard<std::mutex> lk(g_aaMx);
    if (!g_aaStream) { g_aaRestarting = false; return; }  // ya se cerró (salida del juego)
    closeAAudio();
    if (openAAudio()) { if (g_paused) aa.pause(g_aaStream); }
    else if (openSL()) { if (g_paused) pauseSL(); }  // la salida nueva no va con AAudio a 48 kHz: antes el juego se quedaba mudo
    g_aaRestarting = false;
  }).detach();
}

bool openAAudio() {
  if (!loadAAudio()) return false;
  AABuilder* b = nullptr;
  if (aa.createBuilder(&b) != kAA_OK || !b) return false;
  aa.setDirection(b, kAA_DIR_OUT);
  aa.setFormat(b, kAA_FMT_FLOAT);
  aa.setChannels(b, 2);
  aa.setRate(b, kAudioRate);
  aa.setSharing(b, kAA_SHARED);
  aa.setPerf(b, kAA_LOW_LATENCY);
  if (aa.setUsage) aa.setUsage(b, kAA_USAGE_GAME);
  aa.setDataCb(b, aaData, nullptr);
  aa.setErrCb(b, aaError, nullptr);
  AAStream* s = nullptr;
  const int32_t r = aa.open(b, &s);
  aa.delBuilder(b);
  if (r != kAA_OK || !s) { diagLog("audio: AAudio no abre (%d)", (int)r); return false; }
  if (aa.getRate(s) != kAudioRate) {  // el mezclador va a 48 kHz: si el sistema no lo convierte, mejor OpenSL ES (que sí remuestrea)
    diagLog("audio: AAudio dio %d Hz en vez de %d", (int)aa.getRate(s), kAudioRate);
    aa.close(s);
    return false;
  }
  const int burst = std::max(32, aa.getBurst(s));
  g_aaBuf = burst * 2;
  aa.setBufSize(s, burst * 2);
  g_aaXruns = aa.getXRuns(s);
  if (aa.start(s) != kAA_OK) { aa.close(s); return false; }
  g_aaStream = s;
  diagLog("audio: AAudio 48 kHz estéreo float, ráfaga %d, búfer %d, capacidad %d", burst, burst * 2, (int)aa.getCapacity(s));
  return true;
}

// ---------------- OpenSL ES ----------------
constexpr int kFrames = 480;  // 10 ms por buffer
constexpr int kBufs = 6;      // 60 ms en cola: margen para equipos lentos
SLObjectItf g_engineObj = nullptr, g_mixObj = nullptr, g_playerObj = nullptr;
SLPlayItf g_play = nullptr;
SLAndroidSimpleBufferQueueItf g_queue = nullptr;
int16_t g_pcm[kBufs][kFrames * 2];
float g_tmp[kFrames * 2];
int g_next = 0;

void fillAndEnqueue(SLAndroidSimpleBufferQueueItf q) {
  int16_t* dst = g_pcm[g_next];
  g_next = (g_next + 1) % kBufs;
  audio().render(g_tmp, kFrames);
  for (int i = 0; i < kFrames * 2; ++i) dst[i] = (int16_t)std::max(-32767.0f, std::min(32767.0f, g_tmp[i] * 32767.0f));
  (*q)->Enqueue(q, dst, (SLuint32)(kFrames * 2 * sizeof(int16_t)));
}

void queueCallback(SLAndroidSimpleBufferQueueItf q, void*) { fillAndEnqueue(q); }

void destroySL() {
  if (g_playerObj) { (*g_playerObj)->Destroy(g_playerObj); g_playerObj = nullptr; g_play = nullptr; g_queue = nullptr; }
  if (g_mixObj) { (*g_mixObj)->Destroy(g_mixObj); g_mixObj = nullptr; }
  if (g_engineObj) { (*g_engineObj)->Destroy(g_engineObj); g_engineObj = nullptr; }
}

bool openSL() {
  if (g_engineObj) return true;
  SLEngineItf engine = nullptr;
  if (slCreateEngine(&g_engineObj, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) { destroySL(); return false; }
  if ((*g_engineObj)->Realize(g_engineObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) { destroySL(); return false; }
  if ((*g_engineObj)->GetInterface(g_engineObj, SL_IID_ENGINE, &engine) != SL_RESULT_SUCCESS) { destroySL(); return false; }
  if ((*engine)->CreateOutputMix(engine, &g_mixObj, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) { destroySL(); return false; }
  if ((*g_mixObj)->Realize(g_mixObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) { destroySL(); return false; }

  SLDataLocator_AndroidSimpleBufferQueue locQ = {SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, (SLuint32)kBufs};
  SLDataFormat_PCM fmt = {SL_DATAFORMAT_PCM, 2, SL_SAMPLINGRATE_48, SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
                          SL_SPEAKER_FRONT_LEFT | SL_SPEAKER_FRONT_RIGHT, SL_BYTEORDER_LITTLEENDIAN};
  SLDataSource src = {&locQ, &fmt};
  SLDataLocator_OutputMix locOut = {SL_DATALOCATOR_OUTPUTMIX, g_mixObj};
  SLDataSink snk = {&locOut, nullptr};
  const SLInterfaceID ids[1] = {SL_IID_ANDROIDSIMPLEBUFFERQUEUE};
  const SLboolean req[1] = {SL_BOOLEAN_TRUE};
  if ((*engine)->CreateAudioPlayer(engine, &g_playerObj, &src, &snk, 1, ids, req) != SL_RESULT_SUCCESS) { destroySL(); return false; }
  if ((*g_playerObj)->Realize(g_playerObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) { destroySL(); return false; }
  if ((*g_playerObj)->GetInterface(g_playerObj, SL_IID_PLAY, &g_play) != SL_RESULT_SUCCESS) { destroySL(); return false; }
  if ((*g_playerObj)->GetInterface(g_playerObj, SL_IID_ANDROIDSIMPLEBUFFERQUEUE, &g_queue) != SL_RESULT_SUCCESS) { destroySL(); return false; }
  if ((*g_queue)->RegisterCallback(g_queue, queueCallback, nullptr) != SL_RESULT_SUCCESS) { destroySL(); return false; }
  g_next = 0;
  for (int i = 0; i < kBufs; ++i) fillAndEnqueue(g_queue);  // cola llena antes de empezar (el callback sigue al consumirse cada buffer)
  if ((*g_play)->SetPlayState(g_play, SL_PLAYSTATE_PLAYING) != SL_RESULT_SUCCESS) { destroySL(); return false; }
  diagLog("audio: OpenSL ES 48 kHz estéreo, %d x %d muestras", kBufs, kFrames);
  return true;
}

void pauseSL() { if (g_play) (*g_play)->SetPlayState(g_play, SL_PLAYSTATE_PAUSED); }
}  // namespace

bool audioDeviceStart() {
  if (g_aaStream || g_engineObj) return true;
  if (openAAudio()) return true;
  return openSL();
}

void audioDevicePause(bool paused) {
  std::lock_guard<std::mutex> lk(g_aaMx);
  g_paused = paused;
  if (g_aaStream) { if (paused) aa.pause(g_aaStream); else aa.start(g_aaStream); }
  if (g_play) (*g_play)->SetPlayState(g_play, paused ? SL_PLAYSTATE_PAUSED : SL_PLAYSTATE_PLAYING);
}

void audioDeviceStop() {
  {
    std::lock_guard<std::mutex> lk(g_aaMx);
    closeAAudio();
  }
  destroySL();
}

}  // namespace av
