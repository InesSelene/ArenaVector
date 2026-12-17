// Dispositivo de audio de Android: OpenSL ES (libOpenSLES, API 9+; vale en armeabi-v7a y arm64-v8a).
// Cola de buferes simple con callback: PCM de 16 bits, 48 kHz, estéreo. El mezclador genera float y aquí se convierte.
#include <SLES/OpenSLES.h>
#include <SLES/OpenSLES_Android.h>
#include <android/log.h>

#include <algorithm>
#include <cstdint>

#include "audio.h"

#define ALOG(...) __android_log_print(ANDROID_LOG_INFO, "arena", __VA_ARGS__)

namespace av {

namespace {
constexpr int kFrames = 480;   // 10 ms por buffer
constexpr int kBufs = 4;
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

void destroy() {
  if (g_playerObj) { (*g_playerObj)->Destroy(g_playerObj); g_playerObj = nullptr; g_play = nullptr; g_queue = nullptr; }
  if (g_mixObj) { (*g_mixObj)->Destroy(g_mixObj); g_mixObj = nullptr; }
  if (g_engineObj) { (*g_engineObj)->Destroy(g_engineObj); g_engineObj = nullptr; }
}
}  // namespace

bool audioDeviceStart() {
  if (g_engineObj) return true;
  SLEngineItf engine = nullptr;
  if (slCreateEngine(&g_engineObj, 0, nullptr, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) { destroy(); return false; }
  if ((*g_engineObj)->Realize(g_engineObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) { destroy(); return false; }
  if ((*g_engineObj)->GetInterface(g_engineObj, SL_IID_ENGINE, &engine) != SL_RESULT_SUCCESS) { destroy(); return false; }
  if ((*engine)->CreateOutputMix(engine, &g_mixObj, 0, nullptr, nullptr) != SL_RESULT_SUCCESS) { destroy(); return false; }
  if ((*g_mixObj)->Realize(g_mixObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) { destroy(); return false; }

  SLDataLocator_AndroidSimpleBufferQueue locQ = {SL_DATALOCATOR_ANDROIDSIMPLEBUFFERQUEUE, (SLuint32)kBufs};
  SLDataFormat_PCM fmt = {SL_DATAFORMAT_PCM, 2, SL_SAMPLINGRATE_48, SL_PCMSAMPLEFORMAT_FIXED_16, SL_PCMSAMPLEFORMAT_FIXED_16,
                          SL_SPEAKER_FRONT_LEFT | SL_SPEAKER_FRONT_RIGHT, SL_BYTEORDER_LITTLEENDIAN};
  SLDataSource src = {&locQ, &fmt};
  SLDataLocator_OutputMix locOut = {SL_DATALOCATOR_OUTPUTMIX, g_mixObj};
  SLDataSink snk = {&locOut, nullptr};
  const SLInterfaceID ids[1] = {SL_IID_ANDROIDSIMPLEBUFFERQUEUE};
  const SLboolean req[1] = {SL_BOOLEAN_TRUE};
  if ((*engine)->CreateAudioPlayer(engine, &g_playerObj, &src, &snk, 1, ids, req) != SL_RESULT_SUCCESS) { destroy(); return false; }
  if ((*g_playerObj)->Realize(g_playerObj, SL_BOOLEAN_FALSE) != SL_RESULT_SUCCESS) { destroy(); return false; }
  if ((*g_playerObj)->GetInterface(g_playerObj, SL_IID_PLAY, &g_play) != SL_RESULT_SUCCESS) { destroy(); return false; }
  if ((*g_playerObj)->GetInterface(g_playerObj, SL_IID_ANDROIDSIMPLEBUFFERQUEUE, &g_queue) != SL_RESULT_SUCCESS) { destroy(); return false; }
  if ((*g_queue)->RegisterCallback(g_queue, queueCallback, nullptr) != SL_RESULT_SUCCESS) { destroy(); return false; }
  g_next = 0;
  for (int i = 0; i < kBufs; ++i) fillAndEnqueue(g_queue);  // cola llena antes de empezar (el callback sigue al consumirse cada buffer)
  if ((*g_play)->SetPlayState(g_play, SL_PLAYSTATE_PLAYING) != SL_RESULT_SUCCESS) { destroy(); return false; }
  ALOG("audio: OpenSL ES 48 kHz estereo, %d x %d muestras", kBufs, kFrames);
  return true;
}

void audioDevicePause(bool paused) {
  if (g_play) (*g_play)->SetPlayState(g_play, paused ? SL_PLAYSTATE_PAUSED : SL_PLAYSTATE_PLAYING);
}

void audioDeviceStop() { destroy(); }

}  // namespace av
