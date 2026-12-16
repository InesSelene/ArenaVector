// Ambiente de mapa personalizable: hora del día, clima y color de las luces. Se aplica sobre el ENV de cualquier mapa.
// El anfitrión lo elige y lo manda en 'welcome' (amb), así todos ven lo mismo. Solo cambia el aspecto, no la jugabilidad.
import { B } from '../../engine/babylon.js';

export const TIMES = {
  orig: { label: 'Original' },
  dusk: { label: 'Atardecer', k: 0.72, tint: [1, 0.74, 0.55], sky: [1, 0.62, 0.48], sun: [-0.9, -0.45, -0.2] },
  night: { label: 'Noche', k: 0.45, tint: [0.55, 0.66, 1], sky: [0.22, 0.27, 0.45], sun: [-0.3, -1, 0.4] },
};
export const WEATHERS = {
  clear: { label: 'Despejado' },
  fog: { label: 'Niebla', fog: 3, gray: 0.5, k: 0.9 },
  rain: { label: 'Lluvia', fog: 1.8, gray: 0.6, k: 0.75, fx: 'rain' },
  snow: { label: 'Nieve', fog: 1.6, gray: 0.35, k: 0.95, fx: 'snow' },
  ash: { label: 'Ceniza', fog: 2, gray: 0.2, k: 0.8, fx: 'ash', tint: [1, 0.7, 0.55] },
};
export const ACCENTS = { orig: ['Original'], cyan: ['Cian', '#3fd8f2'], amber: ['Ámbar', '#ffb052'], green: ['Verde', '#5cff9d'], magenta: ['Magenta', '#ff5ad9'], red: ['Rojo', '#ff4a3a'], white: ['Blanco', '#f0f6ff'] };
/** Materiales de luz de los mapas que cambian con el color de luces (la lava y las ascuas no cambian). */
const ACCENT_KEYS = ['light', 'glow', 'pad', 'lamp'];

export const defaultAmb = () => ({ t: 'orig', w: 'clear', c: 'orig' });
export function sanitizeAmb(a) {
  a = a && typeof a === 'object' ? a : {};
  const ok = (o, v) => typeof v === 'string' && Object.prototype.hasOwnProperty.call(o, v);
  return { t: ok(TIMES, a.t) ? a.t : 'orig', w: ok(WEATHERS, a.w) ? a.w : 'clear', c: ok(ACCENTS, a.c) ? a.c : 'orig' };
}
export const ambKey = (a) => `${a.t}/${a.w}/${a.c}`;
export const ambLabel = (a) => [a.t !== 'orig' && TIMES[a.t].label, a.w !== 'clear' && WEATHERS[a.w].label, a.c !== 'orig' && 'Luces ' + ACCENTS[a.c][0].toLowerCase()].filter(Boolean).join(' · ') || 'Ambiente original';

const C3 = (h) => (Array.isArray(h) ? new B.Color3(h[0], h[1], h[2]) : B.Color3.FromHexString(h));
const mul = (c, t, k = 1) => new B.Color3(c.r * t[0] * k, c.g * t[1] * k, c.b * t[2] * k);
/** Guarda el valor original del material (los materiales se cachean y se reutilizan entre mapas). */
const orig = (m, f) => (m._amb0 = m._amb0 || {}, (m._amb0[f] = m._amb0[f] || m[f].clone()));

/**
 * Aplica el ambiente `amb` al mapa recién cargado. `map` = {def, built, meshes}. Devuelve dispose() para el clima.
 * Se llama después de applyEnv (que deja niebla y luces en los valores originales del mapa).
 */
export function applyAmbience(map, scene, renderer, amb) {
  const T = TIMES[amb.t], W = WEATHERS[amb.w], M = (map.built && map.built.M) || {};
  const k = (T.k ?? 1) * (W.k ?? 1), tint = T.tint || [1, 1, 1], wt = W.tint || [1, 1, 1];
  const hemi = scene.getLightByName('h'), sun = renderer.sun;
  // luces
  if (hemi) { hemi.intensity *= k; hemi.diffuse = mul(hemi.diffuse, tint); hemi.groundColor = mul(hemi.groundColor, tint); }
  sun.intensity *= k * (amb.w === 'clear' || amb.w === 'snow' ? 1 : 0.6); sun.diffuse = mul(sun.diffuse, tint);
  if (T.sun) sun.direction = new B.Vector3(...T.sun).normalize();
  // niebla y fondo: tinte de la hora, el clima lo acerca al gris
  const g = W.gray || 0, fogT = (c) => { const x = mul(c, tint, Math.max(k, 0.25)), l = (x.r + x.g + x.b) / 3; return new B.Color3(x.r + (l - x.r) * g, x.g + (l - x.g) * g, x.b + (l - x.b) * g).multiply(new B.Color3(...wt)); };
  scene.fogColor = fogT(scene.fogColor); scene.fogDensity *= W.fog || 1;
  const cc = fogT(new B.Color3(scene.clearColor.r, scene.clearColor.g, scene.clearColor.b)); scene.clearColor = new B.Color4(cc.r, cc.g, cc.b, 1);
  // materiales: la luz propia (emisivo) de los materiales iluminados baja con la hora; las luces cambian de color
  for (const key in M) {
    const m = M[key]; if (!m || !m.emissiveColor) continue;
    const e0 = orig(m, 'emissiveColor');
    if (!m.disableLighting) m.emissiveColor = mul(e0, tint, Math.max(k, 0.3));
    else if (amb.c !== 'orig' && ACCENT_KEYS.includes(key)) { const a = C3(ACCENTS[amb.c][1]), l = Math.max(e0.r, e0.g, e0.b); m.emissiveColor = a.scale(Math.max(0.6, l)); }
    else m.emissiveColor = e0.clone();
  }
  // cielo: se tiñe (textura como difusa + color; sin iluminación = textura × color)
  const sky = map.meshes.find((m) => m.name === 'sky');
  if (sky && sky.material) {
    const sm = sky.material;
    if (sm.emissiveTexture) { sm.diffuseTexture = sm.emissiveTexture; sm.emissiveTexture = null; sm.specularColor = B.Color3.Black(); }
    const st = T.sky || [1, 1, 1], f = 1 - g * 0.8;
    const sc = new B.Color3(st[0] * wt[0], st[1] * wt[1], st[2] * wt[2]); const l = (sc.r + sc.g + sc.b) / 3;
    sm.diffuseColor = new B.Color3(sc.r * f + l * (1 - f) * 0.8, sc.g * f + l * (1 - f) * 0.8, sc.b * f + l * (1 - f) * 0.8);
  }
  return W.fx ? weatherFx(scene, renderer, W.fx) : () => {};
}

/** Partículas de clima alrededor de la cámara (cantidad según la calidad). */
function weatherFx(scene, renderer, kind) {
  const q = renderer.qname, cap = { bajo: 260, medio: 600, alto: 1000 }[q] || 400;
  const tex = new B.DynamicTexture('wx_' + kind, { width: 32, height: 32 }, scene, false), c = tex.getContext();
  const rg = c.createRadialGradient(16, 16, 0, 16, 16, 16); rg.addColorStop(0, 'rgba(255,255,255,1)'); rg.addColorStop(1, 'rgba(255,255,255,0)');
  c.fillStyle = rg; c.fillRect(0, 0, 32, 32); tex.hasAlpha = true; tex.update();
  const em = new B.TransformNode('wxEmitter', scene);
  const ps = new B.ParticleSystem('wx', cap, scene); ps.particleTexture = tex; ps.emitter = em; ps.isLocal = false;
  const box = (x, y) => { ps.minEmitBox = new B.Vector3(-x, 0, -x); ps.maxEmitBox = new B.Vector3(x, y, x); };
  ps.blendMode = B.ParticleSystem.BLENDMODE_STANDARD; ps.gravity = B.Vector3.Zero();
  if (kind === 'rain') {
    box(16, 6); ps.billboardMode = B.ParticleSystem.BILLBOARDMODE_STRETCHED;
    ps.direction1 = new B.Vector3(-0.6, -18, 0.3); ps.direction2 = new B.Vector3(0.6, -22, -0.3); ps.minEmitPower = ps.maxEmitPower = 1;
    ps.minSize = 0.035; ps.maxSize = 0.05; ps.minScaleY = 9; ps.maxScaleY = 14; ps.minLifeTime = 0.55; ps.maxLifeTime = 0.75;
    ps.color1 = new B.Color4(0.75, 0.82, 0.95, 0.45); ps.color2 = new B.Color4(0.65, 0.72, 0.85, 0.3); ps.colorDead = new B.Color4(0.7, 0.75, 0.85, 0);
  } else {
    box(18, 4); const snow = kind === 'snow';
    ps.direction1 = new B.Vector3(-0.8, snow ? -1.8 : -0.9, -0.6); ps.direction2 = new B.Vector3(0.8, snow ? -1.2 : -0.4, 0.8); ps.minEmitPower = ps.maxEmitPower = 1;
    ps.minSize = snow ? 0.06 : 0.05; ps.maxSize = snow ? 0.12 : 0.09; ps.minLifeTime = 3.5; ps.maxLifeTime = 5;
    ps.minAngularSpeed = -1; ps.maxAngularSpeed = 1;
    ps.color1 = snow ? new B.Color4(1, 1, 1, 0.9) : new B.Color4(0.35, 0.33, 0.32, 0.75); ps.color2 = snow ? new B.Color4(0.9, 0.95, 1, 0.7) : new B.Color4(1, 0.55, 0.25, 0.8); ps.colorDead = new B.Color4(1, 1, 1, 0);
  }
  ps.emitRate = cap / ((ps.minLifeTime + ps.maxLifeTime) / 2);
  const follow = scene.onBeforeRenderObservable.add(() => { const cam = scene.activeCamera; if (cam) { const p = cam.globalPosition || cam.position; em.position.set(p.x, p.y + (kind === 'rain' ? 4 : 2.5), p.z); } });
  ps.preWarmCycles = 60; ps.preWarmStepOffset = 5; ps.start();
  return () => { scene.onBeforeRenderObservable.remove(follow); ps.dispose(); em.dispose(); tex.dispose(); };
}
