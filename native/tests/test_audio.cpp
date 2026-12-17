// Prueba del motor de audio sin dispositivo: decodifica los 20 MP3 de data/sfx y renderiza fuera de línea los sonidos principales.
// Comprueba que no hay silencio, ni NaN, y que el pico no pasa de 1,0 (limitador final).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets.h"
#include "audio.h"
#include "data.h"
#include "settings.h"

using namespace av;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FALLO %s:%d: %s -> ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct Stat { float peak = 0, rms = 0; bool nan = false; };

static Stat renderSecs(Mixer& m, float secs) {
  const int n = (int)(secs * kAudioRate);
  std::vector<float> buf((size_t)n * 2);
  int done = 0;
  while (done < n) {  // en trozos como un dispositivo real
    const int c = std::min(512, n - done);
    m.render(&buf[(size_t)done * 2], c);
    done += c;
  }
  Stat s; double e = 0;
  for (float v : buf) { if (!std::isfinite(v)) s.nan = true; s.peak = std::max(s.peak, std::fabs(v)); e += (double)v * v; }
  s.rms = (float)std::sqrt(e / (double)buf.size());
  return s;
}

int main() {
  assetSetBaseDir(ARENA_DATA_DIR);
  static const char* kNames[] = {"rifle", "pistol", "smg", "carbine", "shotgun", "rail", "launcher", "arc", "suppressed", "boom",
                                 "bounce", "pin", "mag_out", "mag_in", "rack", "shell", "pump", "vent", "charge", "empty"};
  Mixer m;
  const int loaded = m.loadSamples();
  CHECK(loaded == 20, "se decodificaron %d de 20 MP3", loaded);
  for (int i = 0; i < 20; ++i) {
    CHECK(sfxIndex(kNames[i]) == i, "indice de %s", kNames[i]);
    CHECK(m.sampleSeconds(i) > 0.05f, "duracion de %s = %.3f s", kNames[i], (double)m.sampleSeconds(i));
  }

  WeaponTable table;
  std::string err;
  CHECK(loadWeapons(table, err), "cargar armas: %s", err.c_str());
  CHECK(table.list.size() == 8, "8 armas");
  m.setEnabled(true);
  m.setVolume(0.8f);

  // un disparo de cada arma (con muestra) y su respaldo sintetizado (sin muestra: otra instancia sin cargar)
  for (const WeaponDef& w : table.list) {
    const ShotProf p = shotProf(w);
    CHECK(p.sfx >= 0, "%s tiene muestra de disparo", w.key.c_str());
    m.play(Snd::Shot, 1.0f, &p);
    const Stat s = renderSecs(m, 1.2f);
    std::printf("  shot %-8s pico %.3f rms %.4f\n", w.key.c_str(), (double)s.peak, (double)s.rms);
    CHECK(!s.nan && s.peak > 0.02f && s.peak <= 1.0f, "shot %s: pico %.3f rms %.4f", w.key.c_str(), (double)s.peak, (double)s.rms);
    Mixer syn;  // sin muestras cargadas: síntesis pura
    syn.setEnabled(true);
    syn.play(Snd::Shot, 1.0f, &p);
    const Stat t = renderSecs(syn, 1.2f);
    CHECK(!t.nan && t.peak > 0.02f && t.peak <= 1.0f, "shot sintetico %s: pico %.3f", w.key.c_str(), (double)t.peak);
  }
  // supresor
  { const ShotProf p = shotProf(table.list[0], true); m.play(Snd::Shot, 1.0f, &p); const Stat s = renderSecs(m, 0.8f); CHECK(s.peak > 0.02f && s.peak <= 1.0f && !s.nan, "silenciador"); }

  const Snd kinds[] = {Snd::Boom, Snd::Kill, Snd::UiOk, Snd::Hit, Snd::HitS, Snd::HitF, Snd::Wall, Snd::Metal, Snd::Head, Snd::Pick, Snd::Empty, Snd::Pad, Snd::Swap,
                       Snd::ReloadOut, Snd::ReloadIn, Snd::ReloadRack, Snd::Shell, Snd::Pump, Snd::Vent, Snd::Charge, Snd::Hurt, Snd::Beam, Snd::GrPin, Snd::GrBounce,
                       Snd::UiMove, Snd::UiBack, Snd::UiTab};
  for (Snd k : kinds) {
    for (int synth = 0; synth < 2; ++synth) {
      Mixer a; if (!synth) a.loadSamples(); a.setEnabled(true);
      a.play(k, 1.0f);
      const Stat s = renderSecs(a, 1.5f);
      CHECK(!s.nan && s.peak > 0.005f && s.peak <= 1.0f, "sonido %d (%s): pico %.4f", (int)k, synth ? "sintetizado" : "muestra", (double)s.peak);
    }
  }
  // nombres de la web
  Snd k; CHECK(sndFromName("reload_out", k) && k == Snd::ReloadOut, "nombre reload_out"); CHECK(sndFromName("gr_bounce", k) && k == Snd::GrBounce, "nombre gr_bounce");
  CHECK(!sndFromName("nada", k), "nombre inexistente");

  // saturación: muchos disparos y explosiones a la vez no pasan de 1,0 y no se cuelgan (tope de voces)
  { Mixer a; a.loadSamples(); a.setEnabled(true); a.setVolume(1.0f);
    for (int i = 0; i < 60; ++i) { const ShotProf p = shotProf(table.list[(size_t)i % table.list.size()]); a.play(Snd::Shot, 1.4f, &p); a.play(Snd::Boom, 1.5f); }
    a.ring(1.0f);
    const Stat s = renderSecs(a, 2.0f); CHECK(!s.nan && s.peak <= 1.0f && s.peak > 0.1f, "saturacion: pico %.3f", (double)s.peak);
    const Stat s2 = renderSecs(a, 6.0f); CHECK(!s2.nan && s2.peak <= 1.0f, "cola larga tras el zumbido");
    const Stat s3 = renderSecs(a, 1.0f); CHECK(s3.peak < 0.001f, "vuelve al silencio (%.5f)", (double)s3.peak);
  }
  // volumen 0 = silencio; mudo (sin habilitar) = no suena
  { Mixer a; a.loadSamples(); a.setEnabled(true); a.setVolume(0); a.play(Snd::Boom, 1); renderSecs(a, 0.2f); const Stat s = renderSecs(a, 0.5f); CHECK(s.peak < 0.002f, "volumen 0 (%.5f)", (double)s.peak); }
  { Mixer a; a.loadSamples(); a.play(Snd::Boom, 1); const Stat s = renderSecs(a, 0.5f); CHECK(s.peak == 0.0f, "mudo"); }
  // el ring (zumbido) cierra el pasa-bajos: tras un boom cercano el tono de 4200 Hz se oye aunque haya silencio
  { Mixer a; a.setEnabled(true); a.ring(1.0f); const Stat s = renderSecs(a, 1.0f); CHECK(s.peak > 0.005f && s.peak <= 1.0f, "ring: pico %.4f", (double)s.peak); }

  { // el ajuste Volumen se guarda y se lee (clave vol), por defecto 80 y acotado a 0..100
    Settings a; CHECK(a.vol == 80, "vol por defecto %d", a.vol);
    a.vol = 35; const std::string f = std::string(ARENA_DATA_DIR) + "/../build-native/ajustes_test_audio.txt";
    CHECK(saveSettings(f, a), "guardar ajustes");
    Settings b; CHECK(loadSettings(f, b) && b.vol == 35, "leer vol=%d", b.vol);
    b.vol = 250; clampSettings(b); CHECK(b.vol == 100, "clamp alto"); b.vol = -3; clampSettings(b); CHECK(b.vol == 0, "clamp bajo");
    std::remove(f.c_str());
  }
  std::printf(g_fail ? "audio: %d FALLOS\n" : "audio: OK (%d muestras)\n", g_fail ? g_fail : loaded);
  return g_fail ? 1 : 0;
}
