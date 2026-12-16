// Plataforma PC (SDL2): ventana + contexto GL 3.3 core, teclado y ratón.
// Uso: arena_pc [--map id] [--data dir] [--quality baja|media|alta] [--size WxH]
//      arena_pc --shot out.png [--frames N] [--map id] [--pos x,y,z --yaw g --pitch g]   (captura sin interacción y sale)
#include <SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "assets.h"
#include "game.h"
#include "gl_api.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

using namespace av;

static void usage() {
  std::fprintf(stderr, "Uso: arena_pc [--map id] [--data dir] [--quality baja|media|alta] [--size WxH] [--shot out.png [--frames N] [--pos x,y,z] [--yaw g] [--pitch g]]\n");
}

int main(int argc, char** argv) {
  std::string mapId = "kepler", dataDir = ARENA_DATA_DIR, shotPath, posArg;
  int frames = 30, W = 1280, H = 720;
  float yawArg = 0, pitchArg = 0;
  bool haveYaw = false, havePitch = false;
  Quality q = Quality::Alta;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--map") mapId = next();
    else if (a == "--data") dataDir = next();
    else if (a == "--shot") shotPath = next();
    else if (a == "--frames") frames = std::atoi(next());
    else if (a == "--pos") posArg = next();
    else if (a == "--yaw") { yawArg = (float)std::atof(next()); haveYaw = true; }
    else if (a == "--pitch") { pitchArg = (float)std::atof(next()); havePitch = true; }
    else if (a == "--size") std::sscanf(next(), "%dx%d", &W, &H);
    else if (a == "--quality") { std::string v = next(); q = v == "baja" ? Quality::Baja : (v == "media" ? Quality::Media : Quality::Alta); }
    else { usage(); return a == "--help" ? 0 : 2; }
  }
  const bool shot = !shotPath.empty();
  assetSetBaseDir(dataDir);

  Game game;
  std::string err;
  if (!game.loadData(mapId, err)) { std::fprintf(stderr, "Error al cargar datos: %s\n", err.c_str()); return 1; }

  if (SDL_Init(SDL_INIT_VIDEO) != 0) { std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_Window* win = SDL_CreateWindow("Arena Vector (nativo)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
  if (!win) { std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError()); return 1; }
  SDL_GLContext ctx = SDL_GL_CreateContext(win);
  if (!ctx) { std::fprintf(stderr, "SDL_GL_CreateContext: %s\n", SDL_GetError()); return 1; }
  if (!av::glLoadFunctions([](const char* n) -> void* { return (void*)SDL_GL_GetProcAddress(n); })) return 1;
  SDL_GL_SetSwapInterval(shot ? 0 : 1);
  std::printf("[arena] GL %s | %s\n", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));

  int dw = W, dh = H;
  SDL_GL_GetDrawableSize(win, &dw, &dh);
  if (!game.initGL(dw, dh)) { std::fprintf(stderr, "No se pudo iniciar el render\n"); return 1; }
  game.setQuality(q);

  if (!posArg.empty() || haveYaw || havePitch) {
    float x = 0, y = 0, z = 0;
    if (!posArg.empty()) std::sscanf(posArg.c_str(), "%f,%f,%f", &x, &y, &z);
    Vec3 p = posArg.empty() ? Vec3{game.player().pos.x, game.player().pos.y, -game.player().pos.z} : Vec3{x, y, z};
    game.placeAt(p, haveYaw ? yawArg : game.player().yaw / kDeg, havePitch ? pitchArg : game.player().pitch / kDeg);
  }

  InputState in;
  bool keys[SDL_NUM_SCANCODES] = {false};
  if (!shot) SDL_SetRelativeMouseMode(SDL_TRUE);
  bool running = true;
  Uint64 last = SDL_GetPerformanceCounter();
  int frame = 0;
  while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) running = false;
      else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
        bool down = e.type == SDL_KEYDOWN;
        keys[e.key.keysym.scancode] = down;
        if (down && e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) running = false;
        if (down && e.key.keysym.scancode == SDL_SCANCODE_F1) game.setQuality(Quality::Baja);
        if (down && e.key.keysym.scancode == SDL_SCANCODE_F2) game.setQuality(Quality::Media);
        if (down && e.key.keysym.scancode == SDL_SCANCODE_F3) game.setQuality(Quality::Alta);
        if (down && e.key.keysym.scancode == SDL_SCANCODE_R) game.respawn(game.player().grounded ? (int)(SDL_GetTicks() % 97) : 0);
      } else if (e.type == SDL_MOUSEMOTION && !shot) { in.lookDX += (float)e.motion.xrel; in.lookDY += (float)e.motion.yrel; }
      else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        game.resize(dw, dh);
      }
    }
    in.moveX = (keys[SDL_SCANCODE_D] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_A] ? 1.0f : 0.0f);
    in.moveY = (keys[SDL_SCANCODE_W] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_S] ? 1.0f : 0.0f);
    in.jump = keys[SDL_SCANCODE_SPACE];

    Uint64 now = SDL_GetPerformanceCounter();
    float dt = (float)((double)(now - last) / (double)SDL_GetPerformanceFrequency());
    last = now;
    game.update(shot ? 1.0f / 60.0f : dt, in);  // en captura el tiempo es simulado: resultado determinista
    game.render(in);

    ++frame;
    if (shot && frame >= frames) {
      std::vector<uint8_t> px;
      game.renderer().readPixels(px);
      const int w = game.renderer().width(), h = game.renderer().height();
      std::vector<uint8_t> flip(px.size());
      for (int y = 0; y < h; ++y) std::memcpy(&flip[(size_t)y * w * 4], &px[(size_t)(h - 1 - y) * w * 4], (size_t)w * 4);
      for (size_t i = 3; i < flip.size(); i += 4) flip[i] = 255;
      int ok = stbi_write_png(shotPath.c_str(), w, h, 4, flip.data(), w * 4);
      std::printf("[arena] captura %s (%dx%d) tras %d fotogramas: %s | pies=(%.2f, %.2f, %.2f) suelo=%d\n", shotPath.c_str(), w, h, frame, ok ? "OK" : "ERROR",
                  game.player().pos.x, game.player().pos.y, game.player().pos.z, game.player().grounded ? 1 : 0);
      running = false;
      if (!ok) return 1;
    } else {
      SDL_GL_SwapWindow(win);
    }
  }
  game.shutdownGL();
  SDL_GL_DeleteContext(ctx);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
