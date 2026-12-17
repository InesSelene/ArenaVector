// Ambiente dinámico en tiempo real: ciclo de día a noche continuo y clima que cambia solo según el mapa.
// Todo se calcula a partir de {p: fase del día 0..1 (0 = mediodía, 0.5 = medianoche), s: semilla del clima, t: segundos
// transcurridos}. El anfitrión manda ese estado en 'welcome' (amb) y cada cliente avanza el mismo reloj, así todos ven lo mismo.
// Cuando oscurece del todo se activa la visión nocturna (luz verde amplificada + capa de pantalla). Solo es aspecto.
import { B } from '../../engine/babylon.js';

export const DAY_SECONDS = 300; // un día completo cada 5 minutos
const WX_SECONDS = 70; // cada tramo de clima dura ~70 s (con 8 s de transición)
export const WEATHERS = {
  clear: { label: 'Despejado' },
  fog: { label: 'Niebla', fog: 3, gray: 0.5, k: 0.9 },
  rain: { label: 'Lluvia', fog: 1.8, gray: 0.6, k: 0.75, fx: 'rain' },
  snow: { label: 'Nieve', fog: 1.6, gray: 0.35, k: 0.95, fx: 'snow' },
  ash: { label: 'Ceniza', fog: 2, gray: 0.2, k: 0.8, fx: 'ash', tint: [1, 0.7, 0.55] },
};
/** Climas posibles por mapa (se repite 'clear' para que salga más a menudo). */
const MAP_WX = { kepler: ['clear', 'clear', 'rain', 'fog'], foundry: ['clear', 'ash', 'ash', 'fog'], glacier: ['clear', 'snow', 'snow', 'fog'], garden: ['clear', 'clear', 'rain', 'fog'] };

export function sanitizeAmb(a) {
  a = a && typeof a === 'object' ? a : {};
  const n = (v, d) => (v !== null && v !== '' && Number.isFinite(+v) ? +v : d);
  return { p: ((n(a.p, Math.random()) % 1) + 1) % 1, s: n(a.s, (Math.random() * 1e6) | 0) >>> 0, t: Math.max(0, n(a.t, 0)) };
}
const hash = (x) => { x = Math.imul(x ^ (x >>> 16), 0x45d9f3b); x = Math.imul(x ^ (x >>> 16), 0x45d9f3b); return ((x ^ (x >>> 16)) >>> 0) / 4294967296; };
const sstep = (a, b, x) => { const t = Math.min(1, Math.max(0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };
const lerp = (a, b, t) => a + (b - a) * t;

/** Estado visual en el instante t: {p, night, dusk, w (clima), wi (intensidad 0..1)}. */
export function ambAt(mapId, a, t) {
  const p = (a.p + t / DAY_SECONDS) % 1, elev = Math.cos(p * Math.PI * 2); // 1 mediodía, -1 medianoche
  const list = MAP_WX[mapId] || MAP_WX.kepler, seg = Math.floor(t / WX_SECONDS), into = t - seg * WX_SECONDS;
  const pick = (i) => list[Math.floor(hash((a.s + i * 7919) >>> 0) * list.length)];
  const cur = pick(seg), prev = pick(seg - 1);
  // transición: en los primeros 8 s del tramo se apaga el clima anterior y se enciende el nuevo
  const f = sstep(0, 8, into);
  let w = cur, wi = 1;
  if (prev !== cur) { if (f < 0.5) { w = prev; wi = 1 - f * 2; } else wi = f * 2 - 1; }
  if (w === 'clear') wi = 0;
  return { p, night: sstep(0.05, -0.45, elev), dusk: Math.max(0, 1 - Math.abs(elev - 0.05) / 0.4), w, wi };
}

/**
 * Crea el controlador de ambiente del mapa recién cargado (después de applyEnv). `map` = {def, built, meshes}.
 * Devuelve {update(dt), state(), sync(amb), dispose(), nv}.
 */
export function createAmbience(map, scene, renderer, amb0) {
  const def = map.def, M = (map.built && map.built.M) || {}, hemi = scene.getLightByName('h'), sun = renderer.sun;
  const base = {
    hi: hemi ? hemi.intensity : 0, hd: hemi ? hemi.diffuse.clone() : null, hg: hemi ? hemi.groundColor.clone() : null,
    si: sun.intensity, sd: sun.diffuse.clone(), fog: scene.fogColor.clone(), dens: scene.fogDensity, clear: new B.Color3(scene.clearColor.r, scene.clearColor.g, scene.clearColor.b),
    // la luz propia de los materiales iluminados baja de noche (las luces y la lava no cambian)
    em: Object.values(M).filter((m) => m && m.emissiveColor && !m.disableLighting).map((m) => [m, (m._amb0 = m._amb0 || m.emissiveColor.clone())]),
  };
  const sky = map.meshes.find((m) => m.name === 'sky'), sm = sky && sky.material;
  if (sm && sm.emissiveTexture) { sm.diffuseTexture = sm.emissiveTexture; sm.emissiveTexture = null; sm.specularColor = B.Color3.Black(); } // cielo teñible
  let amb = sanitizeAmb(amb0), t = amb.t, acc = 0, nv = 0, last = null;
  const wx = {}; // sistemas de partículas por tipo (se crean al necesitarlos)
  const NVC = new B.Color3(0.45, 1, 0.55), DUSK = [1, 0.72, 0.52], NIGHT = [0.5, 0.62, 1], SKY_DUSK = [1, 0.6, 0.46], SKY_NIGHT = [0.16, 0.2, 0.36];
  const mix3 = (a, b, k) => [lerp(a[0], b[0], k), lerp(a[1], b[1], k), lerp(a[2], b[2], k)];
  const mul = (c, tt, k = 1) => new B.Color3(c.r * tt[0] * k, c.g * tt[1] * k, c.b * tt[2] * k);

  function apply(step) {
    const s = (last = ambAt(def.id, amb, t)), W = WEATHERS[s.w], wi = s.wi;
    const tint = mix3(mix3([1, 1, 1], DUSK, s.dusk * (1 - s.night)), NIGHT, s.night);
    const k = lerp(1, 0.3, s.night) * lerp(1, 0.88, s.dusk) * lerp(1, W.k ?? 1, wi);
    // visión nocturna: se enciende sola cuando la escena queda muy oscura (antes en mapas oscuros como Fundición), con histéresis
    const dark = k * (base.hi + base.si * 0.5), want = dark < 0.42 ? 1 : dark > 0.52 ? 0 : nv > 0.5 ? 1 : 0;
    nv += (want - nv) * Math.min(1, step * 2.5);
    const g = (W.gray || 0) * wi, wt = W.tint ? mix3([1, 1, 1], W.tint, wi) : [1, 1, 1];
    if (hemi) {
      hemi.intensity = base.hi * k + nv * 0.9;
      hemi.diffuse = B.Color3.Lerp(mul(base.hd, tint), NVC, nv * 0.8); hemi.groundColor = B.Color3.Lerp(mul(base.hg, tint), NVC.scale(0.5), nv * 0.8);
    }
    sun.intensity = base.si * k * lerp(1, s.w === 'snow' ? 1 : 0.6, wi) * (1 - s.night * 0.7); sun.diffuse = mul(base.sd, tint);
    const fogT = (c) => { const x = mul(c, tint, Math.max(k, 0.2)), l = (x.r + x.g + x.b) / 3; return new B.Color3(lerp(x.r, l, g) * wt[0], lerp(x.g, l, g) * wt[1], lerp(x.b, l, g) * wt[2]); };
    scene.fogColor = B.Color3.Lerp(fogT(base.fog), new B.Color3(0.05, 0.16, 0.07), nv * 0.85);
    scene.fogDensity = base.dens * lerp(1, W.fog || 1, wi) * (1 - nv * 0.35);
    const cc = B.Color3.Lerp(fogT(base.clear), new B.Color3(0.04, 0.12, 0.05), nv * 0.85); scene.clearColor = new B.Color4(cc.r, cc.g, cc.b, 1);
    for (const [m, e0] of base.em) m.emissiveColor = mul(e0, tint, Math.max(k, 0.3));
    if (sm) {
      const st = mix3(mix3([1, 1, 1], SKY_DUSK, s.dusk * (1 - s.night)), SKY_NIGHT, s.night), f = 1 - g * 0.8, l = (st[0] + st[1] + st[2]) / 3;
      const c = new B.Color3(lerp(l * 0.8, st[0], f) * wt[0], lerp(l * 0.8, st[1], f) * wt[1], lerp(l * 0.8, st[2], f) * wt[2]);
      sm.diffuseColor = B.Color3.Lerp(c, new B.Color3(0.3, 0.75, 0.35), nv * 0.6);
    }
    document.body.classList.toggle('nv', nv > 0.5);
    if (W.fx && wi > 0 && !wx[W.fx]) wx[W.fx] = weatherFx(scene, renderer, W.fx);
    for (const kind in wx) wx[kind].set(kind === W.fx ? wi : 0);
  }
  apply(1);
  return {
    get nv() { return nv > 0.5; },
    get now() { return last; },
    state: () => ({ p: amb.p, s: amb.s, t: Math.round(t * 10) / 10 }),
    /** Un cliente recibe el estado del anfitrión. */
    sync(a) { amb = sanitizeAmb(a); t = amb.t; apply(1); },
    /** Salta a un instante (pruebas). */
    at(tt) { t = tt; apply(1); },
    update(dt) { t += dt; acc += dt; if (acc >= 0.2) { apply(acc); acc = 0; } }, // 5 veces por segundo basta: los cambios son lentos
    dispose() { for (const k in wx) wx[k].dispose(); document.body.classList.remove('nv'); },
  };
}

/** Partículas de clima alrededor de la cámara. set(i) ajusta la intensidad 0..1 (0 = parado). */
function weatherFx(scene, renderer, kind) {
  const cap = { bajo: 220, medio: 500, alto: 900 }[renderer.qname] || 300;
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
  const full = cap / ((ps.minLifeTime + ps.maxLifeTime) / 2);
  const follow = scene.onBeforeRenderObservable.add(() => { const cam = scene.activeCamera; if (cam) { const p = cam.globalPosition || cam.position; em.position.set(p.x, p.y + (kind === 'rain' ? 4 : 2.5), p.z); } });
  let on = false;
  return {
    set(i) {
      ps.emitRate = full * i;
      if (i > 0.01 && !on) { on = true; ps.start(); } else if (i <= 0.01 && on) { on = false; ps.stop(); }
    },
    dispose() { scene.onBeforeRenderObservable.remove(follow); ps.dispose(); em.dispose(); tex.dispose(); },
  };
}
