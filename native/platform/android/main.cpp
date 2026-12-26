// Plataforma Android: NativeActivity + android_native_app_glue, contexto EGL (GLES 3 con respaldo GLES 2), control táctil.
//   - Compatibilidad: detecta la GPU (Adreno, Mali, PowerVR, Xclipse) y el SoC (Snapdragon, MediaTek, Exynos, Unisoc), elige la calidad
//     automática, y si GLES 3 no existe o sus shaders fallan (drivers viejos) repite con GLES 2. Todo queda en diagnostico.txt.
//   - Los datos se cargan en otro hilo para no congelar la actividad (ANR) en teléfonos lentos.
//   - Mitad izquierda: joystick flotante de movimiento. Mitad derecha: arrastrar para mirar. Botón de salto abajo a la derecha.
//   - Los datos (data/...) se leen del APK con AAssetManager.
//   - Ciclo de vida: al destruirse la ventana se liberan EGL y los recursos GL; al volver se recrean desde los datos en CPU.
#include <EGL/egl.h>
#include <android/asset_manager.h>
#include <android/input.h>
#include <android/log.h>
#include <dlfcn.h>
#include <android/native_activity.h>
#include <android_native_app_glue.h>
#include <jni.h>
#include <signal.h>
#include <sys/system_properties.h>
#include <time.h>
#include <unistd.h>

#include <android/keycodes.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>
#include <cstring>
#include <string>
#include <vector>

#include "assets.h"
#include "audio.h"
#include "diag.h"
#include "game.h"
#include "gpu.h"
#include "touch_layout.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "arenavector", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "arenavector", __VA_ARGS__)

#ifndef EGL_OPENGL_ES3_BIT
#define EGL_OPENGL_ES3_BIT 0x00000040
#endif
#ifndef EGL_CONTEXT_LOST
#define EGL_CONTEXT_LOST 0x300E
#endif

using namespace av;

namespace {

struct Pointer {
  enum Role { None, Joy, Look, Button, Menu } role = None;
  int id = -1;
  float lastX = 0, lastY = 0;
  int button = -1;  // TouchBtn pulsado (role == Button)
};

struct App {
  android_app* app = nullptr;
  Game game;
  InputState in;
  bool dataOk = false;
  // EGL
  EGLDisplay dpy = EGL_NO_DISPLAY;
  EGLSurface surf = EGL_NO_SURFACE;
  EGLContext ctx = EGL_NO_CONTEXT;
  EGLConfig cfg = nullptr;
  int w = 0, h = 0;
  bool hasWindow = false, resumed = false, focused = false;
  // táctil
  Pointer ptrs[10];
  double lastTime = 0;
  int swapInterval = 1;
  int rateCap = -1;        // límite de FPS ya pedido a la ventana (-1 = ninguno)
  double nextFrame = 0;    // cuándo puede empezar el siguiente fotograma
  int api = 3;              // GLES del contexto actual (3 o 2)
  bool gles3Broken = false; // GLES 3 falló en esta sesión: se usa GLES 2 hasta cerrar
  bool reported = false;    // informe de la GPU ya escrito en diagnostico.txt
  std::atomic<bool> loadDone{false};
  std::thread loader;
  std::string loadErr;
  int audioSamples = 0;
  bool active() const { return hasWindow && resumed && focused && dataOk; }
};

App g;

double nowSec() {
  timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/// Oculta barras del sistema (modo inmersivo) vía JNI sobre las clases del framework (sin código Java propio).
void setImmersive(android_app* app) {
  JavaVM* vm = app->activity->vm;
  JNIEnv* env = nullptr;
  bool attached = false;
  if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_EDETACHED) {
    if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
    attached = true;
  }
  if (env) {
    jobject act = app->activity->clazz;
    jclass ac = env->GetObjectClass(act);
    jmethodID getWindow = env->GetMethodID(ac, "getWindow", "()Landroid/view/Window;");
    jobject win = getWindow ? env->CallObjectMethod(act, getWindow) : nullptr;
    if (win && !env->ExceptionCheck()) {
      jclass wc = env->GetObjectClass(win);
      jmethodID getDecor = env->GetMethodID(wc, "getDecorView", "()Landroid/view/View;");
      jobject decor = getDecor ? env->CallObjectMethod(win, getDecor) : nullptr;
      if (decor && !env->ExceptionCheck()) {
        jclass vc = env->GetObjectClass(decor);
        jmethodID setVis = env->GetMethodID(vc, "setSystemUiVisibility", "(I)V");
        // LAYOUT_STABLE | HIDE_NAVIGATION | FULLSCREEN | IMMERSIVE_STICKY | LAYOUT_HIDE_NAVIGATION | LAYOUT_FULLSCREEN
        if (setVis) env->CallVoidMethod(decor, setVis, (jint)(0x100 | 0x2 | 0x4 | 0x1000 | 0x200 | 0x400));
      }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
  }
  if (attached) vm->DetachCurrentThread();
}

bool eglStart(int api) {
  g.dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  if (g.dpy == EGL_NO_DISPLAY || !eglInitialize(g.dpy, nullptr, nullptr)) { diagLog("ERROR: eglInitialize falló (0x%x)", eglGetError()); return false; }
  // 8888 con profundidad 24 y, si no hay, 16; por último 565 (algunos PowerVR/Mali viejos solo ofrecen eso en ES2)
  struct Try { int r, gr, b, depth; } tries[] = {{8, 8, 8, 24}, {8, 8, 8, 16}, {5, 6, 5, 16}};
  for (const Try& t : tries) {
    const EGLint attrs[] = {EGL_RENDERABLE_TYPE, api == 3 ? EGL_OPENGL_ES3_BIT : EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, t.r,
                            EGL_GREEN_SIZE, t.gr, EGL_BLUE_SIZE, t.b, EGL_DEPTH_SIZE, t.depth, EGL_NONE};
    EGLint n = 0;
    if (eglChooseConfig(g.dpy, attrs, &g.cfg, 1, &n) && n > 0) { diagLog("EGL: GLES %d, color %d%d%d, profundidad %d", api, t.r, t.gr, t.b, t.depth); break; }
    g.cfg = nullptr;
  }
  if (!g.cfg) { diagLog("EGL: sin configuración para GLES %d", api); return false; }
  EGLint format = 0;
  eglGetConfigAttrib(g.dpy, g.cfg, EGL_NATIVE_VISUAL_ID, &format);
  ANativeWindow_setBuffersGeometry(g.app->window, 0, 0, format);
  g.surf = eglCreateWindowSurface(g.dpy, g.cfg, g.app->window, nullptr);
  const EGLint cattr[] = {EGL_CONTEXT_CLIENT_VERSION, api, EGL_NONE};
  g.ctx = eglCreateContext(g.dpy, g.cfg, EGL_NO_CONTEXT, cattr);
  if (g.surf == EGL_NO_SURFACE || g.ctx == EGL_NO_CONTEXT) { diagLog("EGL: no se pudo crear superficie/contexto GLES %d (0x%x)", api, eglGetError()); return false; }
  if (!eglMakeCurrent(g.dpy, g.surf, g.surf, g.ctx)) { diagLog("EGL: eglMakeCurrent falló (0x%x)", eglGetError()); return false; }
  g.api = api;
  eglSwapInterval(g.dpy, 1); g.swapInterval = 1;
  g.rateCap = -1;  // la ventana es nueva: hay que volver a pedirle el ritmo
  eglQuerySurface(g.dpy, g.surf, EGL_WIDTH, &g.w);
  eglQuerySurface(g.dpy, g.surf, EGL_HEIGHT, &g.h);
  return true;
}

void eglStop() {
  if (g.dpy != EGL_NO_DISPLAY) {
    eglMakeCurrent(g.dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (g.ctx != EGL_NO_CONTEXT) eglDestroyContext(g.dpy, g.ctx);
    if (g.surf != EGL_NO_SURFACE) eglDestroySurface(g.dpy, g.surf);
    eglTerminate(g.dpy);
  }
  g.dpy = EGL_NO_DISPLAY; g.surf = EGL_NO_SURFACE; g.ctx = EGL_NO_CONTEXT; g.cfg = nullptr;
}

void* eglProc(const char* n) { return (void*)eglGetProcAddress(n); }

/// Crea el contexto e inicia el render: GLES 3 y, si no existe o su driver no compila los shaders, GLES 2.
void startGL() {
  if (!g.app->window || !g.dataOk) return;
  for (int api : {3, 2}) {
    if (api == 3 && g.gles3Broken) continue;
    if (!eglStart(api)) { eglStop(); if (api == 3) g.gles3Broken = true; continue; }
    gpuDetect(api, eglProc);
    diagSetGpuLine(gpuLine());
    if (!g.reported || api != 3) { diagRaw(gpuReport()); g.reported = true; }
    if (g.game.initGL(g.w, g.h)) {
      g.hasWindow = true;
      g.game.setRecommendedQuality(gpuRecommendQuality(gpu(), diagDevice()));
      diagLog("GL listo: GLES %d, %dx%d, calidad %s (recomendada para %s %d)", api, g.w, g.h, qualityName(g.game.quality()), gpuFamilyName(gpu().family), gpu().series);
      return;
    }
    diagLog("ERROR: el render no arrancó con GLES %d%s", api, api == 3 ? "; se prueba GLES 2" : "");
    g.game.shutdownGL();
    eglStop();
    if (api == 3) g.gles3Broken = true;
  }
  diagLog("ERROR: sin gráficos (ni GLES 3 ni GLES 2)");
}

void stopGL() {
  g.game.shutdownGL();
  eglStop();
  g.hasWindow = false;
}

void resetTouch() {
  for (auto& p : g.ptrs) p = Pointer{};
  g.in.moveX = g.in.moveY = 0;
  g.in.jump = g.in.fire = g.in.ads = g.in.crouch = false;
  g.in.touch.btn[BtnAds].on = g.in.touch.btn[BtnCrouch].on = false;
  g.in.touch.joyActive = false;
  if (g.in.uiHeld) { g.in.uiHeld = false; g.in.uiRelease = true; }
  for (auto& b : g.in.touch.btn) b.down = false;
}

/// Márgenes seguros (muesca, esquinas redondeadas) vía JNI: Window.getDecorView().getRootWindowInsets().getDisplayCutout().getSafeInsetXxx() (API 28+).
/// Si algo falla (API < 28, sin muesca) devuelve false y se usa un margen conservador (3 % del ancho a los lados).
bool queryInsets(android_app* app, Insets& out) {
  JavaVM* vm = app->activity->vm;
  JNIEnv* env = nullptr;
  bool attached = false;
  if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_EDETACHED) {
    if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return false;
    attached = true;
  }
  bool ok = false;
  if (env) {
    jobject act = app->activity->clazz;
    jclass ac = env->GetObjectClass(act);
    jmethodID getWindow = env->GetMethodID(ac, "getWindow", "()Landroid/view/Window;");
    jobject win = getWindow ? env->CallObjectMethod(act, getWindow) : nullptr;
    if (win && !env->ExceptionCheck()) {
      jclass wc = env->GetObjectClass(win);
      jmethodID getDecor = env->GetMethodID(wc, "getDecorView", "()Landroid/view/View;");
      jobject decor = getDecor ? env->CallObjectMethod(win, getDecor) : nullptr;
      if (decor && !env->ExceptionCheck()) {
        jclass vc = env->GetObjectClass(decor);
        jmethodID getRoot = env->GetMethodID(vc, "getRootWindowInsets", "()Landroid/view/WindowInsets;");  // API 23
        jobject wi = getRoot ? env->CallObjectMethod(decor, getRoot) : nullptr;
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (wi) {
          jclass ic = env->GetObjectClass(wi);
          jmethodID getCut = env->GetMethodID(ic, "getDisplayCutout", "()Landroid/view/DisplayCutout;");  // API 28: en API < 28 no existe
          if (env->ExceptionCheck()) env->ExceptionClear();
          jobject cut = getCut ? env->CallObjectMethod(wi, getCut) : nullptr;
          if (env->ExceptionCheck()) env->ExceptionClear();
          if (cut) {
            jclass cc = env->GetObjectClass(cut);
            jmethodID gl = env->GetMethodID(cc, "getSafeInsetLeft", "()I"), gt = env->GetMethodID(cc, "getSafeInsetTop", "()I"),
                      gr = env->GetMethodID(cc, "getSafeInsetRight", "()I"), gb = env->GetMethodID(cc, "getSafeInsetBottom", "()I");
            if (gl && gt && gr && gb) {
              out.l = (float)env->CallIntMethod(cut, gl); out.t = (float)env->CallIntMethod(cut, gt);
              out.r = (float)env->CallIntMethod(cut, gr); out.b = (float)env->CallIntMethod(cut, gb);
              ok = !env->ExceptionCheck();
            }
          }
        }
      }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
  }
  if (attached) vm->DetachCurrentThread();
  return ok;
}

/// Bloqueo multicast del Wi-Fi (WifiManager.createMulticastLock): sin él muchos móviles descartan las difusiones UDP (la baliza de las salas)
/// con la pantalla apagada o en ahorro de energía. Se activa solo mientras se buscan partidas (gancho de Game::netSearch).
void multicastLock(bool on) {
  static jobject lock = nullptr;  // referencia global: vive entre llamadas
  android_app* app = g.app;
  if (!app) return;
  JavaVM* vm = app->activity->vm;
  JNIEnv* env = nullptr;
  bool attached = false;
  if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_EDETACHED) {
    if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
    attached = true;
  }
  if (env) {
    if (on && !lock) {
      jobject act = app->activity->clazz;
      jclass ac = env->GetObjectClass(act);
      jmethodID getCtx = env->GetMethodID(ac, "getApplicationContext", "()Landroid/content/Context;");
      jmethodID getSvc = env->GetMethodID(ac, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
      jobject ctx = getCtx ? env->CallObjectMethod(act, getCtx) : nullptr;
      jstring wifiName = env->NewStringUTF("wifi");
      jobject wm = (ctx && getSvc && !env->ExceptionCheck()) ? env->CallObjectMethod(ctx, getSvc, wifiName) : nullptr;
      if (env->ExceptionCheck()) env->ExceptionClear();
      if (wm) {
        jclass wc = env->GetObjectClass(wm);
        jmethodID mk = env->GetMethodID(wc, "createMulticastLock", "(Ljava/lang/String;)Landroid/net/wifi/WifiManager$MulticastLock;");
        jstring tag = env->NewStringUTF("arenavector-lan");
        jobject l = mk ? env->CallObjectMethod(wm, mk, tag) : nullptr;
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (l) {
          jclass lc = env->GetObjectClass(l);
          jmethodID setRef = env->GetMethodID(lc, "setReferenceCounted", "(Z)V"), acq = env->GetMethodID(lc, "acquire", "()V");
          if (setRef) env->CallVoidMethod(l, setRef, (jboolean)JNI_FALSE);
          if (acq) env->CallVoidMethod(l, acq);
          if (env->ExceptionCheck()) env->ExceptionClear();
          lock = env->NewGlobalRef(l);
        }
      }
    } else if (!on && lock) {
      jclass lc = env->GetObjectClass(lock);
      jmethodID rel = env->GetMethodID(lc, "release", "()V");
      if (rel) env->CallVoidMethod(lock, rel);
      if (env->ExceptionCheck()) env->ExceptionClear();
      env->DeleteGlobalRef(lock);
      lock = nullptr;
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
  }
  if (attached) vm->DetachCurrentThread();
}

/// Pide dibujar bajo la muesca (layoutInDisplayCutoutMode = SHORT_EDGES / ALWAYS) para ocupar toda la pantalla; el HUD respeta los márgenes seguros.
void allowCutout(android_app* app) {
  JavaVM* vm = app->activity->vm;
  JNIEnv* env = nullptr;
  bool attached = false;
  if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_EDETACHED) {
    if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
    attached = true;
  }
  if (env) {
    jobject act = app->activity->clazz;
    jclass ac = env->GetObjectClass(act);
    jmethodID getWindow = env->GetMethodID(ac, "getWindow", "()Landroid/view/Window;");
    jobject win = getWindow ? env->CallObjectMethod(act, getWindow) : nullptr;
    if (win && !env->ExceptionCheck()) {
      jclass wc = env->GetObjectClass(win);
      jmethodID getAttr = env->GetMethodID(wc, "getAttributes", "()Landroid/view/WindowManager$LayoutParams;");
      jmethodID setAttr = env->GetMethodID(wc, "setAttributes", "(Landroid/view/WindowManager$LayoutParams;)V");
      jobject lp = getAttr ? env->CallObjectMethod(win, getAttr) : nullptr;
      if (lp && setAttr && !env->ExceptionCheck()) {
        jclass lc = env->GetObjectClass(lp);
        jfieldID f = env->GetFieldID(lc, "layoutInDisplayCutoutMode", "I");  // API 28; si no existe lanza NoSuchFieldError (se limpia)
        if (env->ExceptionCheck()) env->ExceptionClear();
        else if (f) { env->SetIntField(lp, f, 1 /* SHORT_EDGES */); env->CallVoidMethod(win, setAttr, lp); }
      }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
  }
  if (attached) vm->DetachCurrentThread();
}

void layoutTouch() {
  Insets ins;
  if (!queryInsets(g.app, ins)) { ins.l = ins.r = g.w * 0.03f; ins.t = ins.b = 0; }  // margen conservador si no hay datos
  g.in.insets = ins;
  layoutTouchHud(g.in.touch, (float)g.w, (float)g.h, ins);
}

/// Botón bajo (x, y) o -1. Se usa un radio algo mayor que el dibujado para que sea fácil de pulsar.
int hitButton(float x, float y) {
  const TouchHud& t = g.in.touch;
  for (int b = 0; b < BtnCount; ++b) {
    const TouchButton& k = t.btn[b];
    if (!k.visible || k.r <= 0) continue;
    float dx = x - k.x, dy = y - k.y;
    if (dx * dx + dy * dy < k.r * k.r * 1.44f) return b;
  }
  return -1;
}

void pressButton(int b, bool down) {
  TouchHud& t = g.in.touch;
  t.btn[b].down = down;
  switch (b) {
    case BtnFire: g.in.fire = down; if (down) g.in.firePress = true; break;
    case BtnAds: if (down) { g.in.ads = !g.in.ads; t.btn[b].on = g.in.ads; } break;  // alterna (más cómodo en táctil)
    case BtnMelee: if (down) g.in.meleePress = true; break;
    case BtnCrouch: if (down) { g.in.crouch = !g.in.crouch; t.btn[b].on = g.in.crouch; } break;  // alterna, como en la web
    case BtnPause: if (down) g.in.backPress = true; break;
    case BtnBoard: g.in.board = down; break;
    case BtnJump: g.in.jump = down; break;
    case BtnReload: if (down) g.in.reloadPress = true; break;
    case BtnSwitch: if (down) g.in.switchPress = true; break;
    case BtnPickup: if (down) g.in.pickupPress = true; break;
    case BtnGrenade: if (down) g.in.grenadePress = true; break;
    default: break;
  }
}

void touchDown(int slot, int id, float x, float y) {
  if (g.game.screen() != Game::Screen::Playing) {  // menús: el toque es un clic; el primer dedo se sigue para arrastrar (pestañas)
    g.in.uiX = x; g.in.uiY = y; g.in.uiTap = true;
    if (!g.in.uiHeld) { Pointer& p = g.ptrs[slot]; p.id = id; p.role = Pointer::Menu; p.lastX = x; p.lastY = y; g.in.uiHeld = true; }
    return;
  }
  Pointer& p = g.ptrs[slot];
  p.id = id; p.lastX = x; p.lastY = y; p.button = -1;
  TouchHud& t = g.in.touch;
  const int b = hitButton(x, y);
  if (b >= 0) { p.role = Pointer::Button; p.button = b; pressButton(b, true); }
  else if (x < t.joyZoneX) { p.role = Pointer::Joy; t.joyActive = true; t.joyBaseX = t.joyKnobX = x; t.joyBaseY = t.joyKnobY = y; }
  else p.role = Pointer::Look;
}

void touchMove(Pointer& p, float x, float y) {
  TouchHud& t = g.in.touch;
  if (p.role == Pointer::Menu) { g.in.uiX = x; g.in.uiY = y; p.lastX = x; p.lastY = y; return; }
  // Mirar: zona libre derecha y también arrastrando sobre FUEGO (disparar y apuntar a la vez).
  if (p.role == Pointer::Look || (p.role == Pointer::Button && p.button == BtnFire)) {
    g.in.lookDX += (x - p.lastX) * 1.5f;
    g.in.lookDY += (y - p.lastY) * 1.5f;
  } else if (p.role == Pointer::Joy) {
    float dx = x - t.joyBaseX, dy = y - t.joyBaseY, len = std::sqrt(dx * dx + dy * dy);
    if (len > t.joyRadius) { dx *= t.joyRadius / len; dy *= t.joyRadius / len; len = t.joyRadius; }
    t.joyKnobX = t.joyBaseX + dx; t.joyKnobY = t.joyBaseY + dy;
    float k = len / t.joyRadius;
    if (k < 0.12f) { g.in.moveX = g.in.moveY = 0; }
    else { g.in.moveX = dx / t.joyRadius; g.in.moveY = -dy / t.joyRadius; }
  }
  p.lastX = x; p.lastY = y;
}

void touchUp(Pointer& p) {
  if (p.role == Pointer::Menu) { g.in.uiHeld = false; g.in.uiRelease = true; }
  if (p.role == Pointer::Joy) { g.in.moveX = g.in.moveY = 0; g.in.touch.joyActive = false; }
  else if (p.role == Pointer::Button && p.button >= 0) pressButton(p.button, false);
  p = Pointer{};
}

int findSlot(int id) {
  for (int i = 0; i < 10; ++i) if (g.ptrs[i].id == id && g.ptrs[i].role != Pointer::None) return i;
  return -1;
}

int32_t onInput(android_app*, AInputEvent* ev) {
  if (AInputEvent_getType(ev) == AINPUT_EVENT_TYPE_KEY) {  // botón atrás: pausa / vuelve del submenú; en el menú principal sale (comportamiento del sistema)
    if (AKeyEvent_getKeyCode(ev) != AKEYCODE_BACK) return 0;
    if (g.game.screen() == Game::Screen::Menu) return 0;
    if (AKeyEvent_getAction(ev) == AKEY_EVENT_ACTION_UP) g.in.backPress = true;
    return 1;
  }
  if (AInputEvent_getType(ev) != AINPUT_EVENT_TYPE_MOTION) return 0;
  const int32_t actionRaw = AMotionEvent_getAction(ev);
  const int32_t action = actionRaw & AMOTION_EVENT_ACTION_MASK;
  const size_t index = (size_t)((actionRaw & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
  switch (action) {
    case AMOTION_EVENT_ACTION_DOWN:
    case AMOTION_EVENT_ACTION_POINTER_DOWN: {
      int id = AMotionEvent_getPointerId(ev, index);
      int slot = -1;
      for (int i = 0; i < 10; ++i) if (g.ptrs[i].role == Pointer::None) { slot = i; break; }
      if (slot >= 0) touchDown(slot, id, AMotionEvent_getX(ev, index), AMotionEvent_getY(ev, index));
      return 1;
    }
    case AMOTION_EVENT_ACTION_MOVE: {
      const size_t n = AMotionEvent_getPointerCount(ev);
      for (size_t i = 0; i < n; ++i) {
        int slot = findSlot(AMotionEvent_getPointerId(ev, i));
        if (slot >= 0) touchMove(g.ptrs[slot], AMotionEvent_getX(ev, i), AMotionEvent_getY(ev, i));
      }
      return 1;
    }
    case AMOTION_EVENT_ACTION_UP:
    case AMOTION_EVENT_ACTION_POINTER_UP: {
      int slot = findSlot(AMotionEvent_getPointerId(ev, index));
      if (slot >= 0) touchUp(g.ptrs[slot]);
      return 1;
    }
    case AMOTION_EVENT_ACTION_CANCEL:
      resetTouch();
      return 1;
    default:
      return 0;
  }
}

void onCmd(android_app* app, int32_t cmd) {
  switch (cmd) {
    case APP_CMD_INIT_WINDOW:
      if (app->window) { allowCutout(app); startGL(); setImmersive(app); layoutTouch(); g.lastTime = nowSec(); }
      break;
    case APP_CMD_LOW_MEMORY:
      diagLog("aviso: el sistema pide memoria (onLowMemory)");
      break;
    case APP_CMD_TERM_WINDOW:  // la superficie desaparece: se libera todo lo de GL
      stopGL();
      resetTouch();
      break;
    case APP_CMD_WINDOW_RESIZED:
    case APP_CMD_CONFIG_CHANGED:
      break;  // el tamaño se comprueba cada fotograma
    case APP_CMD_RESUME:
      g.resumed = true; g.lastTime = nowSec();
      audioDevicePause(false);
      break;
    case APP_CMD_PAUSE:
      g.resumed = false;
      audioDevicePause(true);  // sin sonido en segundo plano
      if (g.game.screen() == Game::Screen::Playing) g.in.backPress = true;  // al volver, la partida está en pausa
      resetTouch();
      break;
    case APP_CMD_GAINED_FOCUS:
      g.focused = true; g.lastTime = nowSec();
      setImmersive(app);
      break;
    case APP_CMD_LOST_FOCUS:
      g.focused = false;
      resetTouch();
      break;
    default:
      break;
  }
}

/// Pide a la pantalla el ritmo del juego (Android 11+): un panel de 90 o 120 Hz se pone en 60 o en un múltiplo y cada imagen dura lo mismo.
void requestFrameRate(int cap) {
  using Fn = int32_t (*)(ANativeWindow*, float, int8_t);
  static const Fn fn = (Fn)dlsym(RTLD_DEFAULT, "ANativeWindow_setFrameRate");  // no existe antes de la API 30
  if (fn && g.app->window) fn(g.app->window, cap > 0 ? (float)cap : 120.0f, 0);
}

/// Espera hasta que toque el siguiente fotograma. Con la sincronía vertical sola, «60» eran 90 o 120 en paneles rápidos y «30» no bajaba de 60,
/// porque casi ningún equipo admite saltarse refrescos con eglSwapInterval(2): calor y batería de más y un ritmo irregular.
void limitFrameRate(int cap) {
  const double t = nowSec();
  if (cap <= 0) { g.nextFrame = t; return; }
  const double step = 0.995 / cap;  // un pelo por debajo: en un panel del mismo ritmo manda la sincronía vertical
  if (g.nextFrame > t && g.nextFrame - t < 0.1) {
    const double w = g.nextFrame - t;
    const timespec ts{0, (long)(w * 1e9)};
    nanosleep(&ts, nullptr);
  }
  g.nextFrame = std::max(g.nextFrame + step, t);
}

void frame() {
  EGLint w = 0, h = 0;
  eglQuerySurface(g.dpy, g.surf, EGL_WIDTH, &w);
  eglQuerySurface(g.dpy, g.surf, EGL_HEIGHT, &h);
  if (w > 0 && h > 0 && (w != g.w || h != g.h)) { g.w = w; g.h = h; g.game.resize(w, h); layoutTouch(); }
  double t = nowSec();
  float dt = (float)(t - g.lastTime);
  g.lastTime = t;
  diagFrame(dt, g.game.renderer().dynamicScale());
  g.game.renderer().adaptResolution(dt, g.game.settings().fpsCap == 30 ? 1.0f / 30.0f : 1.0f / 60.0f);
  const bool wasPlaying = g.game.screen() == Game::Screen::Playing;
  g.game.update(dt, g.in);
  if (g.game.vitals().dead && (g.in.ads || g.in.crouch)) g.in.ads = g.in.crouch = g.in.touch.btn[BtnAds].on = g.in.touch.btn[BtnCrouch].on = false;  // al morir se sueltan los botones que alternan: no se reaparece apuntando o agachado
  if (wasPlaying != (g.game.screen() == Game::Screen::Playing)) resetTouch();  // cambio juego <-> menú: se sueltan joystick y botones
  g.game.render(g.in);
  const int cap = g.game.settings().fpsCap;
  {  // límite de FPS: 30 y 60 con sincronía vertical y espera; MAX = sin sincronía
    const int want = cap == 0 ? 0 : 1;
    if (want != g.swapInterval) { eglSwapInterval(g.dpy, want); g.swapInterval = want; }
    if (cap != g.rateCap) { requestFrameRate(cap); g.rateCap = cap; }
  }
  if (!eglSwapBuffers(g.dpy, g.surf)) {
    EGLint e = eglGetError();
    if (e == EGL_CONTEXT_LOST || e == EGL_BAD_CONTEXT || e == EGL_BAD_SURFACE) {  // contexto perdido: se recrea todo
      diagLog("EGL perdido (0x%x): se recrea el contexto", e);
      stopGL();
      startGL();
      layoutTouch();
    }
  }
  limitFrameRate(cap);  // antes de leer los toques: la espera no añade retraso al control
}

std::string prop(const char* name) {
  char v[PROP_VALUE_MAX] = {0};
  __system_property_get(name, v);
  return v;
}

/// Teléfono: fabricante, modelo, SoC, RAM, Android y ABI (para la calidad automática y los reportes de los testers).
DeviceInfo readDevice() {
  DeviceInfo d;
  d.manufacturer = prop("ro.product.manufacturer");
  d.model = prop("ro.product.model");
  d.board = prop("ro.board.platform");
  d.hardware = prop("ro.hardware");
  d.soc = prop("ro.soc.model");  // Android 12+
  if (d.soc.empty()) d.soc = prop("ro.hardware.chipname");
  if (d.soc.empty()) d.soc = prop("ro.chipname");
  d.socVendor = socVendorOf(d.board, d.hardware, prop("ro.soc.manufacturer"));
  d.android = prop("ro.build.version.release");
  d.sdk = std::atoi(prop("ro.build.version.sdk").c_str());
  d.abiList = prop("ro.product.cpu.abilist");
  d.lowRam = prop("ro.config.low_ram") == "true";
#if defined(__aarch64__)
  d.abiApp = "arm64-v8a";
#elif defined(__arm__)
  d.abiApp = "armeabi-v7a";
#elif defined(__x86_64__)
  d.abiApp = "x86_64";
#else
  d.abiApp = "x86";
#endif
  d.cores = (int)sysconf(_SC_NPROCESSORS_CONF);
  d.ramMB = (int)((double)sysconf(_SC_PHYS_PAGES) * (double)sysconf(_SC_PAGESIZE) / (1024.0 * 1024.0));
  return d;
}

// --- cierre por error: deja una marca en diagnostico.txt (solo write(), seguro dentro de un manejador de señales) y sigue al manejador del sistema ---
struct sigaction g_oldSig[32];
void writeStr(int fd, const char* s) { if (fd >= 0) { const ssize_t r = write(fd, s, std::strlen(s)); (void)r; } }
void onCrash(int sig, siginfo_t*, void*) {
  const int fd = diagFd();
  const char* name = sig == SIGSEGV ? "SIGSEGV (acceso a memoria no válido)" : sig == SIGABRT ? "SIGABRT (abortado)" : sig == SIGBUS ? "SIGBUS (memoria desalineada)"
                   : sig == SIGFPE ? "SIGFPE (operación aritmética)" : sig == SIGILL ? "SIGILL (instrucción no válida)" : "señal";
  writeStr(fd, "\n!!! CERRADO POR ");
  writeStr(fd, name);
  writeStr(fd, "\n");
  sigaction(sig, &g_oldSig[sig], nullptr);  // el sistema genera su informe (tombstone) como siempre
  if (sig == SIGABRT) raise(sig);           // las demás se repiten solas al volver a la instrucción
}
void installCrashHandler() {
  for (int sig : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL}) {
    struct sigaction sa;
    std::memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = onCrash;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    sigaction(sig, &sa, &g_oldSig[sig]);
  }
}

/// Fin de la carga en segundo plano (hilo principal): ajustes, audio y, si ya hay ventana, el contexto GL.
void finishLoading() {
  if (g.loader.joinable()) g.loader.join();
  g.dataOk = g.loadErr.empty();
  if (!g.dataOk) diagLog("ERROR al cargar datos: %s", g.loadErr.c_str());
  if (audioDeviceStart()) audio().setEnabled(true);
  diagLog("audio: %d muestras, dispositivo %s", g.audioSamples, audio().enabled() ? "OK" : "no disponible (mudo)");
  {  // ajustes guardados en el almacenamiento interno; la calidad es automática (según GPU y RAM) hasta que se elige a mano
    Settings def; def.quality = 0; def.fpsCap = 60;
    std::string pref;
    if (g.app->activity->internalDataPath) pref = std::string(g.app->activity->internalDataPath) + "/ajustes.txt";
    g.game.initSettings(pref, def);
    g.game.setMulticastHook(multicastLock);
    g.game.setScreen(Game::Screen::Menu);
  }
  if (g.app->window && !g.hasWindow) { allowCutout(g.app); startGL(); setImmersive(g.app); layoutTouch(); g.lastTime = nowSec(); }
}

}  // namespace

void android_main(android_app* app) {
  g.app = app;
  app->onAppCmd = onCmd;
  app->onInputEvent = onInput;

  AAssetManager* mgr = app->activity->assetManager;
  assetSetReader([mgr](const std::string& rel, std::vector<uint8_t>& out) {
    AAsset* a = AAssetManager_open(mgr, ("data/" + rel).c_str(), AASSET_MODE_BUFFER);
    if (!a) return false;
    off_t n = AAsset_getLength(a);
    out.resize((size_t)n);
    int got = n > 0 ? AAsset_read(a, out.data(), (size_t)n) : 0;
    AAsset_close(a);
    return got == (int)n;
  });

  // diagnóstico: archivo en el almacenamiento interno y copia en la carpeta externa de la app (Android/data/<paquete>/files, visible con un cable o un gestor de archivos)
  const char* extDir = app->activity->externalDataPath;
  diagOpen(extDir && *extDir ? extDir : (app->activity->internalDataPath ? app->activity->internalDataPath : ""));
  installCrashHandler();
  {
    const DeviceInfo d = readDevice();
    diagSetDevice(d);
    diagLog("Arena Vector nativo | %s %s | SoC %s %s (placa %s, hw %s) | %d MB RAM%s | %d núcleos | Android %s (API %d) | app %s, equipo %s",
            d.manufacturer.c_str(), d.model.c_str(), d.socVendor.c_str(), d.soc.c_str(), d.board.c_str(), d.hardware.c_str(), d.ramMB, d.lowRam ? " (Android Go)" : "",
            d.cores, d.android.c_str(), d.sdk, d.abiApp.c_str(), d.abiList.c_str());
  }

  // carga en otro hilo: el hilo principal sigue atendiendo a Android (si no, en un teléfono lento salta «la aplicación no responde»)
  g.loader = std::thread([]() {
    const double t0 = nowSec();
    std::string err;
    if (!g.game.loadData("kepler", err) && err.empty()) err = "error desconocido";
    g.loadErr = err;
    g.audioSamples = audio().loadSamples();
    diagLog("carga de datos: %.2f s", nowSec() - t0);
    g.loadDone = true;
    ALooper_wake(g.app->looper);
  });

  while (true) {
    int events;
    android_poll_source* src;
    int timeout = g.active() ? 0 : -1;  // en pausa se duerme hasta el próximo evento
    // ALooper_wake (fin de la carga) devuelve ALOOPER_POLL_WAKE (< 0) y sale de este bucle
    while (ALooper_pollOnce(timeout, nullptr, &events, (void**)&src) >= 0) {
      if (src) src->process(app, src);
      if (app->destroyRequested) break;
      if (g.loadDone && g.loader.joinable()) break;
      timeout = g.active() ? 0 : -1;
    }
    if (g.loadDone && g.loader.joinable()) finishLoading();
    if (app->destroyRequested) {
      if (g.loader.joinable()) g.loader.join();
      stopGL();
      audioDeviceStop();
      diagLog("salida normal");
      return;
    }
    if (g.active() && g.dpy != EGL_NO_DISPLAY) frame();
  }
}
