// Plataforma PC (SDL2): ventana + contexto GL 3.3 core, teclado y ratón.
// Uso: arena_pc [--map id] [--data dir] [--quality baja|media|alta] [--size WxH]
//      arena_pc --shot out.png [--frames N] [--map id] [--pos x,y,z --yaw g --pitch g]   (captura sin interacción y sale)
//      Guion de prueba para capturas: [--weapon clave] [--fire N] [--fire-from F] [--ads] [--reload F] [--spawn I]
//        --weapon: equipa esa arma en la ranura actual; --fire N: mantiene el gatillo hasta el fotograma N (desde --fire-from F, por defecto 0);
//        --ads: apunta desde el principio; --reload F: pulsa recargar en el fotograma F; --spawn I: aparece en el punto I.
// Controles: WASD, ratón (mirar), clic izquierdo disparar, derecho apuntar, R recargar, Q o rueda cambiar de arma, E recoger, G granada, V golpe, C agacharse, F5 reaparecer, F1-F3 calidad.
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "assets.h"
#include "audio.h"
#include "diag.h"
#include "game.h"
#include "gpu.h"
#include "gl_api.h"
#include "touch_layout.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

using namespace av;

static void usage() {
  std::fprintf(stderr,
               "Uso: arena_pc [--map id] [--data dir] [--quality baja|media|alta] [--size WxH] [--mute]\n"
               "             [--host N] [--join IP[:puerto]] [--multi 0|1|3|4] [--net-wait MS] [--autobegin] [--shot out.png [--frames N] [--pos x,y,z] [--yaw g] [--pitch g] [--weapon clave] [--fire N] [--fire-from F] [--ads] [--reload F] [--spawn I] [--bots N] [--dummies] [--lookbot] [--time 0..1] [--weather rain|snow|ash|fog|clear]]\n");
}

int main(int argc, char** argv) {
  std::string mapId = "kepler", dataDir = ARENA_DATA_DIR, shotPath, posArg, weaponArg;
  bool touchArg = false, muteArg = false, crouchArg = false;
  int hudSel = -1;
  std::string hudCfg;
  std::string wavPath;
  Insets insetsArg;
  std::string momentArg;
  int frames = 30, W = 1280, H = 720, fireFrames = 0, fireFrom = 0, reloadFrame = -1, spawnArg = -1;
  bool adsArg = false, lookBot = false;
  float timeArg = -1;
  int botsArg = -1;
  bool dummiesArg = false;
  std::string weatherArg, screenArg, attArg, ecArg;
  int emblemArg = -1;
  bool playArg = false;
  int customCat = 0, armorySlot = 0;
  std::string armoryWeapon;
  int grenadeFrame = -1;
  int multiPage = -1, hostBots = -1, netWait = 0;
  bool autoBegin = false;
  std::string joinArg, ipArg;
  bool lineup = false, poses = false, boardArg = false;
  float posesD = 3.8f;
  float drag[4] = {0, 0, 0, 0}; bool dragArg = false;
  int glesArg = 0;         // --gles 3|2: contexto OpenGL ES de Mesa (prueba los shaders de Android); 0 = GL 3.3 core
  bool gpuStrict = false, autoQ = false;  // --gpu-strict (con --gles 2): ES2 mínimo sin extensiones, como un Mali-400
  std::string diagDir;
  float yawArg = 0, pitchArg = 0;
  bool haveYaw = false, havePitch = false;
  Quality q = Quality::Alta;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--map") mapId = next();
    else if (a == "--data") dataDir = next();
    else if (a == "--wav") wavPath = next();                             // con --shot: renderiza el audio de la captura (sin dispositivo) a un WAV de 16 bits
    else if (a == "--mute") muteArg = true;                              // sin sonido (no abre el dispositivo de audio)
    else if (a == "--shot") shotPath = next();
    else if (a == "--frames") frames = std::atoi(next());
    else if (a == "--pos") posArg = next();
    else if (a == "--yaw") { yawArg = (float)std::atof(next()); haveYaw = true; }
    else if (a == "--pitch") { pitchArg = (float)std::atof(next()); havePitch = true; }
    else if (a == "--weapon") weaponArg = next();
    else if (a == "--emblem") emblemArg = std::atoi(next());            // emblema del jugador (0..9) y su color --ec RRGGBB (capturas)
    else if (a == "--ec") ecArg = next();
    else if (a == "--att") attArg = next();  // accesorios del arma de --weapon/--armory: "optic=acog,muzzle=supp,barrel=long,mag=ext,grip=vert,stock=heavy"
    else if (a == "--fire") fireFrames = std::atoi(next());
    else if (a == "--fire-from") fireFrom = std::atoi(next());
    else if (a == "--ads") adsArg = true;
    else if (a == "--reload") reloadFrame = std::atoi(next());
    else if (a == "--spawn") spawnArg = std::atoi(next());
    else if (a == "--bots") botsArg = std::atoi(next());                 // número de bots (por defecto 11: 6 contra 6)
    else if (a == "--lookbot") lookBot = true;                           // en el último fotograma se coloca la cámara frente al bot 1
    else if (a == "--dummies") dummiesArg = true;                        // muñecos inmóviles en lugar de bots (pruebas)
    else if (a == "--time") timeArg = (float)std::atof(next());       // fase del día 0..1 (0 mediodía, 0.5 medianoche)
    else if (a == "--weather") weatherArg = next();                    // rain|snow|ash|fog|clear
    else if (a == "--insets") std::sscanf(next(), "%f,%f,%f,%f", &insetsArg.l, &insetsArg.t, &insetsArg.r, &insetsArg.b);  // márgenes seguros en px
    else if (a == "--touch") touchArg = true;  // dibuja los controles táctiles (vista previa de Android)
    else if (a == "--hudedit") { screenArg = "hudedit"; hudSel = std::atoi(next()); touchArg = true; }  // editor de controles con un elemento elegido (-1 = ninguno)
    else if (a == "--hudcfg") hudCfg = next();                          // ajustes de los controles táctiles (texto de la clave hud=)
    else if (a == "--crouch") crouchArg = true;                         // agachado (capturas)
    else if (a == "--menu") screenArg = "menu";                          // capturas de las pantallas de menú
    else if (a == "--maps") screenArg = "maps";
    else if (a == "--settings") screenArg = "settings";
    else if (a == "--pause") screenArg = "pause";
    else if (a == "--results") screenArg = "results";
    else if (a == "--custom") { screenArg = "custom"; customCat = std::atoi(next()); }       // PERSONALIZAR (categoría 0..7)
    else if (a == "--armory") { screenArg = "armory"; armoryWeapon = next(); armorySlot = std::atoi(next()); }  // ARMERO (arma, ranura 0..5)
    else if (a == "--multi") multiPage = std::atoi(next());             // pantalla MULTIJUGADOR (página 0 principal, 1 sala, 3 búsqueda, 4 IP)
    else if (a == "--host") hostBots = std::atoi(next());               // abre una sala con N bots propios
    else if (a == "--join") joinArg = next();                           // se une a IP[:puerto]
    else if (a == "--ip") ipArg = next();                               // texto de la IP en la página 4
    else if (a == "--autobegin") autoBegin = true;                      // el anfitrión empieza al entrar el primer cliente
    else if (a == "--net-wait") netWait = std::atoi(next());            // ms de espera por fotograma (las capturas van más rápido que la red)
    else if (a == "--grenade") grenadeFrame = std::atoi(next());       // pulsa GRANADA en ese fotograma
    else if (a == "--lineup") lineup = true;                           // en el último fotograma, los bots posan en fila delante de la cámara
    else if (a == "--moment") momentArg = next();                       // capturas del ritmo de la partida: cuenta | baja | muerte | protegido
    else if (a == "--board") boardArg = true;                            // marcador completo abierto (capturas)
    else if (a == "--poses") poses = true;                             // fila de soldados quietos con poses: reposo, agachado, recarga, golpe, caída atrás, de rodillas
    else if (a == "--poses-d" && i + 1 < argc) posesD = (float)std::atof(argv[++i]);  // distancia de la fila de --poses (m)
    else if (a == "--drag" && i + 1 < argc) { dragArg = std::sscanf(argv[++i], "%f,%f,%f,%f", &drag[0], &drag[1], &drag[2], &drag[3]) == 4; }  // arrastre en menús: pulsa en x0,y0, mueve a x1,y1 y suelta (fotogramas -60..-30)
    else if (a == "--gles") glesArg = std::atoi(next());
    else if (a == "--gpu-strict") gpuStrict = true;
    else if (a == "--auto") autoQ = true;                               // aplica la calidad recomendada para la GPU (como Android)
    else if (a == "--diag") diagDir = next();                          // carpeta donde escribir diagnostico.txt
    else if (a == "--play") playArg = true;                              // sin menú: directo a la partida
    else if (a == "--size") std::sscanf(next(), "%dx%d", &W, &H);
    else if (a == "--quality") { std::string v = next(); q = v == "baja" ? Quality::Baja : (v == "media" ? Quality::Media : (v == "ultra" ? Quality::Ultra : Quality::Alta)); }
    else { usage(); return a == "--help" ? 0 : 2; }
  }
  const bool shot = !shotPath.empty();
  assetSetBaseDir(dataDir);

  Game game;
  std::string err;
  game.setAmbience(timeArg, weatherArg);
  {  // ajustes guardados (SDL_GetPrefPath); en capturas no se leen ni se escriben para que sean deterministas
    Settings def; def.quality = (int)q;
    std::string pref;
    if (!shot) {
      char* pp = SDL_GetPrefPath("ArenaVector", "arenavector");
      if (pp) { pref = std::string(pp) + "ajustes.txt"; SDL_free(pp); }
    }
    game.initSettings(pref, def);
  }
  if (botsArg >= 0) game.setBots(botsArg);
  game.setDummies(dummiesArg);
  if (!game.loadData(mapId, err)) { std::fprintf(stderr, "Error al cargar datos: %s\n", err.c_str()); return 1; }
  std::vector<int16_t> wav;
  if (shot && !wavPath.empty()) { audio().loadSamples(); audio().setEnabled(true); }  // audio fuera de línea: 800 muestras por fotograma simulado
  if (!shot && !muteArg) {  // audio: muestras MP3 + SDL; sin dispositivo (xvfb, CI) el juego sigue mudo
    const int ns = audio().loadSamples();
    if (audioDeviceStart()) audio().setEnabled(true);
    std::printf("[arena] audio: %d muestras, %s\n", ns, audio().enabled() ? "dispositivo abierto" : "mudo (sin dispositivo)");
  }

  if (SDL_Init(SDL_INIT_VIDEO) != 0) { std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
  if (glesArg == 2 || glesArg == 3) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, glesArg);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  } else {
    glesArg = 0;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  }
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_Window* win = SDL_CreateWindow("Arena Vector (nativo)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
  if (!win) { std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError()); return 1; }
  SDL_GLContext ctx = SDL_GL_CreateContext(win);
  if (!ctx) { std::fprintf(stderr, "SDL_GL_CreateContext: %s\n", SDL_GetError()); return 1; }
  if (!av::glLoadFunctions([](const char* n) -> void* { return (void*)SDL_GL_GetProcAddress(n); })) return 1;
  SDL_GL_SetSwapInterval(shot ? 0 : 1);
  std::printf("[arena] GL %s | %s\n", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));
  if (!diagDir.empty()) diagOpen(diagDir);
  {
    DeviceInfo d;
    d.manufacturer = "PC"; d.model = SDL_GetPlatform(); d.ramMB = SDL_GetSystemRAM(); d.cores = SDL_GetCPUCount();
    d.abiApp = sizeof(void*) == 8 ? "64 bits" : "32 bits";
    diagSetDevice(d);
  }
  gpuDetect(glesArg, [](const char* n) -> void* { return (void*)SDL_GL_GetProcAddress(n); }, gpuStrict && glesArg == 2);
  diagSetGpuLine(gpuLine());
  diagRaw(gpuReport());
  std::printf("[arena] %s | calidad recomendada %d\n", gpuLine().c_str(), gpuRecommendQuality(gpu(), diagDevice()));

  int dw = W, dh = H;
  SDL_GL_GetDrawableSize(win, &dw, &dh);
  if (!game.initGL(dw, dh)) { std::fprintf(stderr, "No se pudo iniciar el render\n"); return 1; }
  if (autoQ) game.setRecommendedQuality(gpuRecommendQuality(gpu(), diagDevice()));
  if (!shot && !playArg) game.setScreen(Game::Screen::Menu);

  if (spawnArg >= 0) game.respawn(spawnArg);
  if (emblemArg >= 0 || !ecArg.empty()) {
    Loadout l = game.loadout();
    if (emblemArg >= 0) l.emblem = emblemArg;
    if (!ecArg.empty()) l.ec = (unsigned)std::strtoul(ecArg.c_str(), nullptr, 16);
    game.setLoadout(l);
  }
  if (!attArg.empty()) {
    const std::string wk = !armoryWeapon.empty() && armoryWeapon != "home" && armoryWeapon != "pick" ? armoryWeapon : (weaponArg.empty() ? "rifle" : weaponArg);
    AttachCfg c = game.armoryCfg(wk);
    for (size_t pos = 0; pos < attArg.size();) {
      size_t e = attArg.find(',', pos); if (e == std::string::npos) e = attArg.size();
      const std::string kv = attArg.substr(pos, e - pos); pos = e + 1;
      const size_t eq = kv.find('=');
      if (eq == std::string::npos) continue;
      for (int s = 0; s < kAttSlots; ++s) if (game.attach().slot[s] == kv.substr(0, eq)) c.opt[s] = kv.substr(eq + 1);
    }
    game.setArmoryCfg(wk, c);
  }
  if (!weaponArg.empty() && !game.giveWeapon(weaponArg)) { std::fprintf(stderr, "Arma desconocida: %s\n", weaponArg.c_str()); return 2; }
  if (!posArg.empty() || haveYaw || havePitch) {
    float x = 0, y = 0, z = 0;
    if (!posArg.empty()) std::sscanf(posArg.c_str(), "%f,%f,%f", &x, &y, &z);
    Vec3 p = posArg.empty() ? Vec3{game.player().pos.x, game.player().pos.y, -game.player().pos.z} : Vec3{x, y, z};
    game.placeAt(p, haveYaw ? yawArg : game.player().yaw / kDeg, havePitch ? pitchArg : game.player().pitch / kDeg);
  }

  if (hostBots >= 0 && !game.netHost(hostBots, err)) { std::fprintf(stderr, "No se pudo abrir la sala: %s\n", err.c_str()); return 1; }
  if (!joinArg.empty()) {
    std::string ip = joinArg;
    int port = net::kTcpPort;
    const size_t c = ip.find(':');
    if (c != std::string::npos) { port = std::atoi(ip.c_str() + c + 1); ip.resize(c); }
    if (!game.netJoin(ip, port, err)) { std::fprintf(stderr, "No se pudo conectar: %s\n", err.c_str()); return 1; }
  }
  if (!hudCfg.empty()) game.setTouchConfig(hudCfg);
  if (multiPage >= 0) game.openMulti(multiPage, ipArg);
  if (!screenArg.empty()) {  // capturas de menús
    if (screenArg == "results") game.debugScores();
    else if (screenArg == "hudedit") { game.setScreen(Game::Screen::Paused); game.openHudEdit(hudSel); }
    else if (screenArg == "custom") game.openCustomize(customCat);
    else if (screenArg == "armory") game.openArmory(armoryWeapon, armorySlot);
    else game.setScreen(screenArg == "menu" ? Game::Screen::Menu : screenArg == "maps" ? Game::Screen::Maps : screenArg == "settings" ? Game::Screen::Settings : Game::Screen::Paused);
  }
  InputState in;
  if (touchArg) {  // misma disposición que en Android (game/touch_layout.cpp); --insets l,t,r,b simula una muesca
    in.insets = insetsArg;
    layoutTouchHud(in.touch, (float)W, (float)H, in.insets, game.touchConfig());
  }
  bool keys[SDL_NUM_SCANCODES] = {false};
  if (!shot) SDL_SetRelativeMouseMode(SDL_TRUE);
  bool running = true;
  Uint64 last = SDL_GetPerformanceCounter();
  int frame = 0, lastCap = -1;
  while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_QUIT) running = false;
      else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
        bool down = e.type == SDL_KEYDOWN;
        keys[e.key.keysym.scancode] = down;
        if (down && !e.key.repeat && e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) in.backPress = true;
        if (down && e.key.keysym.scancode == SDL_SCANCODE_F1) game.setQuality(Quality::Baja);
        if (down && e.key.keysym.scancode == SDL_SCANCODE_F2) game.setQuality(Quality::Media);
        if (down && e.key.keysym.scancode == SDL_SCANCODE_F3) game.setQuality(Quality::Alta);
        if (down && e.key.keysym.scancode == SDL_SCANCODE_F5) game.respawn((int)(SDL_GetTicks() % 97));
        if (down && !e.key.repeat) {
          if (e.key.keysym.scancode == SDL_SCANCODE_R) in.reloadPress = true;
          if (e.key.keysym.scancode == SDL_SCANCODE_Q) in.switchPress = true;
          if (e.key.keysym.scancode == SDL_SCANCODE_E) in.pickupPress = true;
          if (e.key.keysym.scancode == SDL_SCANCODE_G) in.grenadePress = true;
          if (e.key.keysym.scancode == SDL_SCANCODE_V) in.meleePress = true;
        }
      } else if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) {
        const bool down = e.type == SDL_MOUSEBUTTONDOWN;
        if (e.button.button == SDL_BUTTON_LEFT) {
          in.fire = down; if (down) in.firePress = true;
          { int ww = W, wh = H; SDL_GetWindowSize(win, &ww, &wh); in.uiX = (float)e.button.x * (float)dw / (float)(ww > 0 ? ww : 1); in.uiY = (float)e.button.y * (float)dh / (float)(wh > 0 ? wh : 1); }
          if (down) in.uiTap = true; else if (in.uiHeld) in.uiRelease = true;
          in.uiHeld = down;
        }
        if (e.button.button == SDL_BUTTON_RIGHT) in.ads = down;
      } else if (e.type == SDL_MOUSEWHEEL) { if (e.wheel.y != 0) in.switchPress = true; }
      else if (e.type == SDL_MOUSEMOTION && !shot) {
        in.lookDX += (float)e.motion.xrel; in.lookDY += (float)e.motion.yrel;
        if (in.uiHeld) { int ww = W, wh = H; SDL_GetWindowSize(win, &ww, &wh); in.uiX = (float)e.motion.x * (float)dw / (float)(ww > 0 ? ww : 1); in.uiY = (float)e.motion.y * (float)dh / (float)(wh > 0 ? wh : 1); }
      }
      else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        game.resize(dw, dh);
      }
    }
    {  // ratón libre en los menús, capturado jugando
      const bool playing = game.screen() == Game::Screen::Playing;
      if (!shot && (SDL_GetRelativeMouseMode() == SDL_TRUE) != playing) { SDL_SetRelativeMouseMode(playing ? SDL_TRUE : SDL_FALSE); SDL_ShowCursor(playing ? SDL_DISABLE : SDL_ENABLE); }
      if (!playing) { in.fire = false; in.ads = false; }
    }
    in.moveX = (keys[SDL_SCANCODE_D] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_A] ? 1.0f : 0.0f);
    in.moveY = (keys[SDL_SCANCODE_W] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_S] ? 1.0f : 0.0f);
    in.jump = keys[SDL_SCANCODE_SPACE];
    if (!touchArg) in.crouch = keys[SDL_SCANCODE_C] || keys[SDL_SCANCODE_LCTRL];
    if (!touchArg) in.board = keys[SDL_SCANCODE_TAB];
    if (boardArg) in.board = true;
    if (shot) {  // guion de captura
      in.fire = frame >= fireFrom && frame < fireFrames;
      in.ads = adsArg;
      if (touchArg) { in.crouch = crouchArg; in.touch.btn[BtnCrouch].on = crouchArg; in.touch.btn[BtnAds].on = adsArg; in.touch.btn[BtnFire].down = in.fire; }
      if (frame == reloadFrame) in.reloadPress = true;
      if (frame == grenadeFrame) in.grenadePress = true;
      if (dragArg) {
        const int f0 = frames - 60, f1 = frames - 30;
        if (frame == f0) { in.uiX = drag[0]; in.uiY = drag[1]; in.uiTap = true; in.uiHeld = true; }
        else if (frame > f0 && frame < f1) { const float t = (float)(frame - f0) / (float)(f1 - f0); in.uiX = drag[0] + (drag[2] - drag[0]) * t; in.uiY = drag[1] + (drag[3] - drag[1]) * t; }
        else if (frame == f1) { in.uiX = drag[2]; in.uiY = drag[3]; in.uiHeld = false; in.uiRelease = true; }
      }
      if (poses && frame >= frames - 90) {  // los bots pasan a "remotos" (sin IA) y posan delante de la cámara
        auto& bs = game.botsMut();
        const Vec3 P = game.player().pos;
        const float yw = game.player().yaw, sy = std::sin(yw), cy = std::cos(yw);
        const int k = frame - (frames - 90);
        for (size_t i = 0; i < bs.size(); ++i) {
          auto& b = bs[i];
          const float o = ((float)i - (float)(bs.size() - 1) * 0.5f) * 0.95f, d = posesD;
          const Vec3 q{P.x - sy * d + cy * o, P.y, P.z - cy * d - sy * o};
          b.remote = true; b.ps.pos = q; b.tp = q; b.ps.vel = {0, 0, 0};
          b.ps.yaw = b.tyaw = yw + 3.14159f + (bs.size() == 1 ? 0.5f : (i % 2 ? 0.35f : -0.35f)); b.ps.pitch = b.tpitch = 0;
          b.vit.respawnAt = 1e9f;
          const int pz = (int)(i % 6);
          b.crouch = pz == 1;
          b.nrD = 2.0f; b.nrT = pz == 2 ? 2.0f - std::min(1.4f, k / 60.0f) : 0.0f;
          if (pz == 3 && k % 30 == 0) { b.flash = 0.12f; b.hitSide = (k / 30) % 2 ? 1.0f : -1.0f; }
          if ((pz == 4 || pz == 5) && k == 0) { b.vit.dead = true; b.fallDir = pz == 4 ? -1 : 0; b.fallRoll = 0.15f; }
        }
      }
      if (!momentArg.empty()) {
        if (momentArg == "cuenta" ? frame == 1 : frame == frames - 20) game.debugMoment(momentArg.c_str());
      }
      if (lineup && frame == frames - 2) {
        auto& bs = game.botsMut();
        const Vec3 P = game.player().pos;
        const float yw = game.player().yaw, sy = std::sin(yw), cy = std::cos(yw);
        for (size_t i = 0; i < bs.size(); ++i) {
          const float o = ((float)i - (float)(bs.size() - 1) * 0.5f) * 1.5f, d = 6.5f + (i % 2) * 0.8f;
          bs[i].ps.pos = {P.x - sy * d + cy * o, P.y, P.z - cy * d - sy * o};
          bs[i].ps.yaw = yw + 3.14159f; bs[i].ps.vel = {0, 0, 0}; bs[i].vit.dead = false;
        }
      }
      if (lookBot && frame == frames - 2 && !game.bots().empty()) {  // plano de un bot a 6 m (z de placeAt: Babylon)
        const Vec3 bp = game.bots()[0].ps.pos;
        const float dx = 5.5f, dz = 2.5f;
        game.placeAt({bp.x + dx, bp.y + 0.05f, -(bp.z + dz)}, std::atan2(dx, dz) * 57.29578f, -4.0f);
      }
    }

    Uint64 now = SDL_GetPerformanceCounter();
    float dt = (float)((double)(now - last) / (double)SDL_GetPerformanceFrequency());
    last = now;
    if (autoBegin && game.netRole() == Game::NetRole::Host && !game.netStarted() && game.netPlayers() > 1) game.netBegin();
    if (netWait > 0) SDL_Delay((Uint32)netWait);
    if (!shot) diagFrame(dt, game.renderer().dynamicScale());
    if (!shot) game.renderer().adaptResolution(dt, game.settings().fpsCap == 30 ? 1.0f / 30.0f : 1.0f / 60.0f);
    game.update(shot ? 1.0f / 60.0f : dt, in);  // en captura el tiempo es simulado: resultado determinista
    game.render(in);
    if (shot && !wavPath.empty()) {
      float tmp[800 * 2];
      audio().render(tmp, 800);
      for (float v : tmp) wav.push_back((int16_t)std::lround(std::max(-1.0f, std::min(1.0f, v)) * 32767.0f));
    }
    if (game.wantsQuit()) running = false;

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
      const Renderer::Stats& st = game.renderer().stats();
      std::printf("[arena] dibujo: mapa %d llamadas / %d triángulos, modelos %d / %d\n", st.mapDraws, st.mapTris, st.modelDraws, st.modelTris);
      running = false;
      if (!ok) return 1;
    } else {
      SDL_GL_SwapWindow(win);
      const int cap = game.settings().fpsCap;  // 0 = MAX (sin sincronía), 30 = sincronía + espera, 60 = sincronía
      if (cap != lastCap) { SDL_GL_SetSwapInterval(cap == 0 ? 0 : 1); lastCap = cap; }
      if (cap == 30) { const double el = (double)(SDL_GetPerformanceCounter() - now) / (double)SDL_GetPerformanceFrequency(); if (el < 1.0 / 30.0) SDL_Delay((Uint32)((1.0 / 30.0 - el) * 1000.0)); }
    }
  }
  if (!wavPath.empty() && !wav.empty()) {
    if (std::FILE* f = std::fopen(wavPath.c_str(), "wb")) {
      const uint32_t n = (uint32_t)(wav.size() * 2), rate = (uint32_t)kAudioRate, br = rate * 4, riff = 36 + n, sixteen = 16;
      const uint16_t fmt = 1, ch = 2, ba = 4, bits = 16;
      std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); std::fwrite(&sixteen, 4, 1, f);
      std::fwrite(&fmt, 2, 1, f); std::fwrite(&ch, 2, 1, f); std::fwrite(&rate, 4, 1, f); std::fwrite(&br, 4, 1, f); std::fwrite(&ba, 2, 1, f); std::fwrite(&bits, 2, 1, f);
      std::fwrite("data", 1, 4, f); std::fwrite(&n, 4, 1, f); std::fwrite(wav.data(), 2, wav.size(), f); std::fclose(f);
      std::printf("[arena] audio %s (%.1f s)\n", wavPath.c_str(), (double)wav.size() / 2.0 / (double)kAudioRate);
    }
  }
  audioDeviceStop();
  game.shutdownGL();
  SDL_GL_DeleteContext(ctx);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
