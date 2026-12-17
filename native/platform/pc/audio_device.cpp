// Dispositivo de audio de PC: SDL_OpenAudioDevice (float32, 48 kHz, 2 canales). Sin dispositivo (xvfb, CI) devuelve false y el juego queda mudo.
#include <SDL.h>

#include <cstdio>

#include "audio.h"

namespace av {

static SDL_AudioDeviceID g_dev = 0;

static void SDLCALL pcCallback(void*, Uint8* stream, int len) {
  audio().render(reinterpret_cast<float*>(stream), len / (int)(sizeof(float) * 2));
}

bool audioDeviceStart() {
  if (g_dev) return true;
  if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) { std::fprintf(stderr, "[audio] sin audio: %s\n", SDL_GetError()); return false; }
  SDL_AudioSpec want, have;
  SDL_zero(want); SDL_zero(have);
  want.freq = kAudioRate; want.format = AUDIO_F32SYS; want.channels = 2; want.samples = 512; want.callback = pcCallback;
  g_dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);  // sin cambios permitidos: SDL convierte si el equipo no admite 48 kHz
  if (!g_dev) { std::fprintf(stderr, "[audio] no se pudo abrir el dispositivo: %s\n", SDL_GetError()); SDL_QuitSubSystem(SDL_INIT_AUDIO); return false; }
  SDL_PauseAudioDevice(g_dev, 0);
  return true;
}

void audioDevicePause(bool paused) {
  if (g_dev) SDL_PauseAudioDevice(g_dev, paused ? 1 : 0);
}

void audioDeviceStop() {
  if (!g_dev) return;
  SDL_CloseAudioDevice(g_dev);
  g_dev = 0;
  SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

}  // namespace av
