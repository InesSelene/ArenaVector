// Kit de interfaz 2D sobre el lote del HUD de Renderer: texto con fuentes reales (atlas SDF de Chakra Petch, kerning y espaciado de letras como el CSS),
// paneles con esquinas redondeadas o cortadas, degradados, bordes, resplandores, sprites del atlas de iconos y recorte. Todo escribe vértices en el lote
// del renderizador (una sola llamada de dibujo por fotograma) y no reserva memoria por fotograma. Los colores salen de los mismos tokens que client/src/style.css.
#pragma once
#include <cmath>

#include "renderer.h"

#include "ui_scale.h"

namespace av::ui {

struct Color { float r = 1, g = 1, b = 1, a = 1; };
constexpr Color hex(unsigned rgb, float a = 1) { return {(float)((rgb >> 16) & 255) / 255.0f, (float)((rgb >> 8) & 255) / 255.0f, (float)(rgb & 255) / 255.0f, a}; }
/// Multiplica la opacidad.
constexpr Color alpha(Color c, float a) { return {c.r, c.g, c.b, c.a * a}; }
inline Color mix(Color a, Color b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }

/// Tokens de color de style.css / armory.css.
namespace col {
inline constexpr Color ink = hex(0xeef3f6), dim = hex(0x9fb0bb), acc = hex(0x47e6ff), warm = hex(0xffb052), bad = hex(0xff5a5a), good = hex(0x8fd19a);
inline constexpr Color neon = hex(0x3fe0ff), neon2 = hex(0x3fe0ff, 0.55f), line = hex(0xa0bed7, 0.26f), bg = hex(0x0c1218);
inline constexpr Color steelTop = hex(0x283440, 0.94f), steelBot = hex(0x10161e, 0.96f);        // --steel
inline constexpr Color glassTop = hex(0x0e2642, 0.82f), glassBot = hex(0x06101e, 0.72f);        // --glass (HUD neón)
inline constexpr Color ink2 = hex(0xe9e4da), mut = hex(0xa79f92), hl = hex(0xe0a24a), ln = hex(0xffffff, 0.13f), paper = hex(0xe9e4da, 0.92f), dark = hex(0x15110d);  // armero
inline constexpr Color white = hex(0xffffff);
}  // namespace col

enum Font { Reg = 0, Semi, Bold, BoldI, RegI, FontCount };
enum Align { Left = 0, Center, Right };

/// Carga atlas y métricas (data/ui/fonts.*, data/ui/icons.*) y los sube al renderizador. Llamar tras Renderer::init y tras cada pérdida de contexto.
bool init(Renderer& r);
/// Fija el renderizador al que dibujan las demás funciones (cada fotograma) y limpia el recorte.
void begin(Renderer& r);
bool fontsReady();
/// Opacidad global y desplazamiento de todo lo que se dibuje a continuación (fundidos y deslizamientos de pantalla). `begin` los restablece.
void setAlpha(float a);
void setOffset(float dx, float dy);

// ---------- recorte (solo cuadros y texto; las formas redondeadas se descartan si quedan fuera) ----------
void clip(float x, float y, float w, float h);
void unclip();

// ---------- texto ----------
/// Ancho del texto en píxeles (px = tamaño de fuente; spacing = espaciado extra entre letras en px, como letter-spacing).
float textWidth(Font f, float px, const char* s, float spacing = 0);
/// Altura de las mayúsculas en píxeles.
float capHeight(Font f, float px);
/// Línea base de una línea de texto de alto `lineH` que empieza en `top` (como la coloca CSS: centrada con ascendente y descendente de la fuente).
float baseline(Font f, float px, float top, float lineH);
/// Dibuja con la línea base en `baseline`. Devuelve el ancho. shadow > 0: sombra suave desplazada (opacidad relativa).
float text(Font f, float px, float x, float baseline, const char* s, Color c, float spacing = 0, float shadow = 0);
/// Texto dentro de [x, x+w] con las mayúsculas centradas verticalmente en cy. fit: encoge el tamaño si no cabe.
float textIn(Font f, float px, float x, float w, float cy, const char* s, Color c, Align al = Left, float spacing = 0, bool fit = true, float shadow = 0);
/// Mayúsculas (ASCII y acentos latinos de UTF-8) en un búfer rotatorio.
/// Texto girado -90 grados (lee de abajo arriba): `bx` = x de la línea base, `by` = y donde empieza. Como writing-mode vertical + rotate(180deg) del CSS.
float textUp(Font f, float px, float bx, float by, const char* s, Color c, float spacing = 0);
const char* upper(const char* s);

// ---------- formas ----------
struct Shape {
  float x = 0, y = 0, w = 0, h = 0;
  float r = 0;                        // radio de las esquinas
  float cut[4] = {0, 0, 0, 0};        // esquinas cortadas (sup. izq., sup. der., inf. der., inf. izq.) en px: como clip-path
  float cutV[4] = {0, 0, 0, 0};       // corte vertical de cada esquina si difiere del horizontal (0 = igual que cut)
  float skew = 0;                     // cizalla horizontal (tan del ángulo); skewX(-20deg) = 0,364
};
inline Shape box(float x, float y, float w, float h, float r = 0) { Shape s; s.x = x; s.y = y; s.w = w; s.h = h; s.r = r; return s; }
void fill(const Shape& s, Color top, Color bottom);
inline void fill(const Shape& s, Color c) { fill(s, c, c); }
void fillH(const Shape& s, Color left, Color right);
/// Borde de `w` px hacia dentro (como border en CSS).
void stroke(const Shape& s, float w, Color c);
/// Resplandor exterior (box-shadow 0 0 spread) que se desvanece.
void glow(const Shape& s, float spread, Color c);
/// Resplandor interior (box-shadow inset).
void glowIn(const Shape& s, float spread, Color c);
/// Cuadro liso (con recorte).
void rect(float x, float y, float w, float h, Color c);
void rectV(float x, float y, float w, float h, Color top, Color bottom);
void line(float x0, float y0, float x1, float y1, float width, Color c);
/// Disco con degradado radial de c0 (centro desplazado oy*r) a c1 (en el radio `stop`*r; después liso).
void disc(float cx, float cy, float r, Color c0, Color c1, float stop = 1, float oy = 0);
/// Anillo entre radios con color distinto en cada borde (para resplandores); a0..a1 en radianes.
void ring(float cx, float cy, float r0, float r1, Color c0, Color c1, float a0 = 0, float a1 = 6.2831853f);
void tri(float x0, float y0, float x1, float y1, float x2, float y2, Color c);
/// Polígono convexo relleno (puntos x,y consecutivos).
void poly(const float* pts, int n, Color c);

// ---------- sprites del atlas de iconos ----------
/// Icono por nombre ("fire", "w_rifle"...) dentro del cuadro; `fitW` = ancho/alto del icono (1 = cuadrado, 2 = silueta de arma 2:1) y se ajusta sin deformar.
bool icon(const char* name, float x, float y, float w, float h, Color c);
bool iconCentered(const char* name, float cx, float cy, float size, Color c);

// ---------- componentes (tokens de la web) ----------
/// Panel de acero del menú: degradado, borde fino y línea de acento superior de 2 px (".card").
void steelPanel(float x, float y, float w, float h, float s);
/// Panel de cristal neón del HUD (.hp/#wpn/#topc): degradado azul, borde cian con brillo; cut = esquinas cortadas.
void glassPanel(const Shape& sh, float s, float accentLeft = 0, float accentRight = 0);
/// Botón redondo táctil con aro luminoso (clase .tb): lit = pulsado/activo.
void roundButton(float cx, float cy, float r, bool lit, Color ring, float s);

}  // namespace av::ui
