// Motor de audio: port de client/src/engine/Audio.js (WebAudio) a un mezclador propio en float.
// 48 kHz, salida estéreo (la cadena es mono y se duplica, como en la web). Sin hilos propios ni dispositivo: el mezclador solo
// sabe llenar buferes con render(); el dispositivo (SDL en PC, OpenSL ES en Android) lo llama desde su hilo de audio.
//  - El juego llama a play()/ring()/setVolume() desde su hilo: las órdenes entran en una cola corta protegida por mutex.
//  - render() las expande a voces (tabla fija, sin asignar memoria) y mezcla: muestras MP3, tonos y ruido con envolventes
//    exponenciales, filtros biquad, eco compartido, pasa-bajos maestro (zumbido de oídos), compresor y limitador final.
#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace av {

constexpr int kAudioRate = 48000;

/// Sonidos de la web (`kind` de audio.play).
enum class Snd : uint8_t {
  Shot, Boom, Hit, HitS, HitF, Wall, Metal, Head, Kill, Pick, Empty, Pad, Swap, ReloadOut, ReloadIn, ReloadRack, Shell, Pump,
  Vent, Charge, Hurt, Beam, GrPin, GrBounce, UiMove, UiOk, UiBack, UiTab, Count
};
/// Nombre de la web ("reload_out", "gr_pin"...) -> Snd. Devuelve false si no existe.
bool sndFromName(const std::string& name, Snd& out);

/// Perfil de disparo de un arma (`snd` de weapons.json): muestra, barrido del ruido, tono, duración, volumen y capa grave.
struct ShotProf {
  int sfx = -1;               // índice de la muestra (-1 = ninguna); ver sfxIndex()
  float f0 = 1400, f1 = 220;  // [paso de banda Hz, tono Hz]
  float dur = 0.13f, vol = 0.2f;
  bool thump = false;
  int wave = 1;               // 0 sine, 1 square, 2 sawtooth, 3 triangle
  int punchKey = 0;           // arma para la capa grave (índice de punchTable; ver punchIndex())
};

/// Índice de una muestra por nombre (rifle, boom, pin...), -1 si no existe.
int sfxIndex(const std::string& name);
/// Índice del perfil de capa grave por nombre de muestra ("rifle", "suppressed"...), 0 = respaldo.
int punchIndex(const std::string& sfx);
int waveIndex(const std::string& name);

struct WeaponDef;
/// Perfil de disparo de un arma (su `snd`), o el del silenciador (SUPP de la web) si `supp`.
ShotProf shotProf(const WeaponDef& w, bool supp = false);

class Mixer {
 public:
  Mixer();
  /// Lee y decodifica data/sfx/*.mp3 (minimp3) a 48 kHz mono. Devuelve cuántas se cargaron. Llamar antes de arrancar el dispositivo.
  int loadSamples();
  int sampleCount() const { return nLoaded_; }
  float sampleSeconds(int idx) const;

  /// Activa/desactiva la entrada de órdenes (sin dispositivo = mudo: play() no hace nada).
  void setEnabled(bool on) { enabled_.store(on); }
  bool enabled() const { return enabled_.load(); }
  /// Volumen maestro 0..1 (web: 0.8). Se aplica en caliente.
  void setVolume(float v);
  float volume() const { return vol_.load(); }

  /// Equivale a audio.play(kind, vol, prof) de la web. `extra`: duración del 'charge' (s). `prof`: perfil de disparo ('shot').
  void play(Snd kind, float vol = 1.0f, const ShotProf* prof = nullptr, float extra = 0.0f);
  /// Zumbido de oídos tras una explosión muy cercana (k 0..1).
  void ring(float k);

  /// Genera `frames` pares estéreo intercalados. Se llama desde el hilo de audio (o a mano en las pruebas).
  void render(float* out, int frames);
  /// Silencia y descarta todo (pausa de la aplicación).
  void flush();

 private:
  struct Impl;
  Impl* p_;
  std::atomic<bool> enabled_{false};
  std::atomic<float> vol_{0.8f};
  int nLoaded_ = 0;
 public:
  ~Mixer();
  Mixer(const Mixer&) = delete;
  Mixer& operator=(const Mixer&) = delete;
};

/// Mezclador global del juego (lo usa Game y lo renderiza el dispositivo).
Mixer& audio();

// --- Dispositivo (lo define cada plataforma: platform/pc/audio_device.cpp, platform/android/audio_device.cpp) ---
/// Abre el dispositivo y arranca el hilo de audio llamando a audio().render(). false = sin audio (modo mudo).
bool audioDeviceStart();
void audioDevicePause(bool paused);
void audioDeviceStop();

}  // namespace av
