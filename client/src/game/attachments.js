// Accesorios de armas: catálogo por ranura, qué admite cada arma, modificadores y configuración guardada.
import { WEAPONS, START } from './weapons.js';
import { Storage } from '../engine/Storage.js';

export const SLOTS = ['optic', 'muzzle', 'barrel', 'mag', 'grip', 'stock'];
export const SLOT_NAMES = { optic: 'Mira', muzzle: 'Boca', barrel: 'Cañón', mag: 'Cargador', grip: 'Empuñadura', stock: 'Culata' };

// Modificadores (todos multiplicadores salvo indicación):
// dmg, range, spread, adsSpread, rv/rh (retroceso), rate (intervalo entre disparos), magK (tamaño del cargador), reload, adsK (velocidad de apuntado),
// moveK (movilidad), zoom (absoluto), scope (mira de francotirador a pantalla completa), supp (silenciado), noflash (sin fogonazo)
export const CATALOG = {
  optic: {
    iron: { name: 'Alza y punto', desc: 'Miras de hierro: apuntado rápido y sin estorbos.', mod: { zoom: 1.2, adsK: 1.12 } },
    holo: { name: 'Holográfica', desc: 'Retícula holográfica clara. Equilibrada.', mod: { zoom: 1.35 } },
    red: { name: 'Réflex punto rojo', desc: 'Compacta y rápida, buen campo de visión.', mod: { zoom: 1.25, adsK: 1.06 } },
    acog: { name: 'ACOG 2x', desc: 'Mira de 2 aumentos para media distancia.', mod: { zoom: 2, adsK: 0.9 } },
    scope4: { name: 'Telescopio 4x', desc: 'Francotirador de 4 aumentos. Apuntado lento.', mod: { zoom: 4, scope: true, adsK: 0.72, moveK: 0.97 } },
  },
  muzzle: {
    none: { name: 'Sin accesorio', desc: 'Boca desnuda.', mod: {} },
    supp: { name: 'Silenciador', desc: 'Suena apagado y casi sin fogonazo. Menos alcance y daño.', mod: { supp: true, noflash: true, range: 0.88, dmg: 0.95 } },
    brake: { name: 'Freno de boca', desc: 'Domina el retroceso vertical. Más fogonazo.', mod: { rv: 0.82, rh: 1.08 } },
    comp: { name: 'Compensador', desc: 'Reduce la deriva lateral y la dispersión.', mod: { rh: 0.75, spread: 0.92 } },
  },
  barrel: {
    std: { name: 'Cañón estándar', desc: 'El de fábrica.', mod: {} },
    long: { name: 'Cañón largo', desc: 'Más alcance y precisión. Apuntas más despacio.', mod: { range: 1.25, dmg: 1.06, spread: 0.9, adsSpread: 0.85, adsK: 0.92, moveK: 0.98 } },
    short: { name: 'Cañón corto', desc: 'Ligero y ágil. Pierde alcance.', mod: { range: 0.8, adsK: 1.12, moveK: 1.03, spread: 1.1 } },
  },
  mag: {
    std: { name: 'Cargador estándar', desc: 'Capacidad de fábrica.', mod: {} },
    ext: { name: 'Cargador ampliado', desc: '+40% de munición. Recarga más lenta.', mod: { magK: 1.4, reload: 1.12, moveK: 0.98 } },
    fast: { name: 'Cargador rápido', desc: 'Recarga mucho más rápida. Capacidad algo menor.', mod: { reload: 0.72, magK: 0.9 } },
  },
  grip: {
    none: { name: 'Sin empuñadura', desc: 'Guardamanos de fábrica.', mod: {} },
    vert: { name: 'Empuñadura vertical', desc: 'Menos retroceso vertical. Algo más lenta al apuntar.', mod: { rv: 0.85, adsK: 0.95 } },
    angled: { name: 'Empuñadura angular', desc: 'Apuntado rápido y menos dispersión al moverte.', mod: { adsK: 1.1, rh: 0.9, spread: 0.95 } },
  },
  stock: {
    std: { name: 'Culata estándar', desc: 'La de fábrica.', mod: {} },
    light: { name: 'Culata ligera', desc: 'Más movilidad. Más retroceso.', mod: { moveK: 1.04, adsK: 1.08, rv: 1.1, rh: 1.1 } },
    heavy: { name: 'Culata pesada', desc: 'Estabiliza el disparo. Menos movilidad.', mod: { rv: 0.84, rh: 0.84, adsSpread: 0.9, moveK: 0.96, adsK: 0.92 } },
  },
};

// Qué admite cada arma por ranura; DEFAULTS marca la mira de fábrica
export const ALLOWED = {
  rifle: { optic: ['iron', 'holo', 'red', 'acog', 'scope4'], muzzle: ['none', 'supp', 'brake', 'comp'], barrel: ['std', 'long', 'short'], mag: ['std', 'ext', 'fast'], grip: ['none', 'vert', 'angled'], stock: ['std', 'light', 'heavy'] },
  pistol: { optic: ['iron', 'red'], muzzle: ['none', 'supp', 'comp'], barrel: ['std', 'long'], mag: ['std', 'ext', 'fast'] },
  smg: { optic: ['iron', 'holo', 'red', 'acog'], muzzle: ['none', 'supp', 'brake', 'comp'], barrel: ['std', 'long', 'short'], mag: ['std', 'ext', 'fast'], grip: ['none', 'vert', 'angled'], stock: ['std', 'light', 'heavy'] },
  carbine: { optic: ['iron', 'holo', 'red', 'acog', 'scope4'], muzzle: ['none', 'supp', 'brake', 'comp'], barrel: ['std', 'long', 'short'], mag: ['std', 'ext', 'fast'], grip: ['none', 'vert', 'angled'], stock: ['std', 'light', 'heavy'] },
  shotgun: { optic: ['iron', 'red'], muzzle: ['none', 'supp', 'comp'], barrel: ['std', 'long', 'short'], grip: ['none', 'vert'], stock: ['std', 'light', 'heavy'] },
  rail: { optic: ['scope4'] },
  launcher: { optic: ['iron', 'red'], grip: ['none', 'vert'] },
  arc: { grip: ['none', 'vert'], stock: ['std', 'light'] },
};
export const DEFAULTS = { rifle: 'holo', smg: 'holo', carbine: 'acog', rail: 'scope4', pistol: 'iron', shotgun: 'iron', launcher: 'iron', arc: 'iron' };

export const defaultCfg = (key) => ({ optic: DEFAULTS[key] || 'iron', muzzle: 'none', barrel: 'std', mag: 'std', grip: 'none', stock: 'std' });
export const slotsOf = (key) => SLOTS.filter((s) => ALLOWED[key] && ALLOWED[key][s]);
export function optionsOf(key, slot) { return ((ALLOWED[key] && ALLOWED[key][slot]) || []).map((id) => ({ id, ...CATALOG[slot][id] })); }

/** Devuelve una configuración válida para el arma (rellena y corrige lo que falte o no se admita). */
export function sanitizeCfg(key, cfg) {
  const out = defaultCfg(key);
  if (cfg && typeof cfg === 'object') for (const s of SLOTS) { const v = cfg[s]; if (ALLOWED[key] && ALLOWED[key][s] && ALLOWED[key][s].includes(v)) out[s] = v; }
  return out;
}
export function getCfg(key) { const all = Storage.get('armory', {}) || {}; return sanitizeCfg(key, all[key]); }
export function saveCfg(key, cfg) { const all = Storage.get('armory', {}) || {}; all[key] = sanitizeCfg(key, cfg); Storage.set('armory', all); }

/** Copia de WEAPONS[key] con las estadísticas modificadas por los accesorios (no muta WEAPONS). */
export function applyAttachments(key, cfg) {
  const base = WEAPONS[key]; if (!base) return base;
  const c = sanitizeCfg(key, cfg), W = { ...base, rc: base.rc && { ...base.rc }, snd: base.snd && { ...base.snd } };
  const M = { dmg: 1, range: 1, spread: 1, adsSpread: 1, rv: 1, rh: 1, rate: 1, magK: 1, reload: 1, adsK: 1, moveK: 1 };
  let supp = false, noflash = false;
  for (const s of SLOTS) {
    const a = CATALOG[s][c[s]]; if (!a) continue;
    const isDef = s === 'optic' ? c[s] === DEFAULTS[key] : (c[s] === 'none' || c[s] === 'std');
    if (isDef) continue;
    const m = a.mod;
    for (const k in M) if (m[k] != null) M[k] *= m[k];
    if (s === 'optic') { W.adsZoom = m.zoom || W.adsZoom; if (m.scope) W.scope = true; else delete W.scope; }
    if (m.supp) supp = true; if (m.noflash) noflash = true;
  }
  W.dmg = base.dmg * M.dmg; W.range = base.range * M.range;
  W.spread = base.spread * M.spread; W.adsSpread = base.adsSpread * M.adsSpread;
  if (W.rc) { W.rc.v = base.rc.v * M.rv; W.rc.h = base.rc.h * M.rh; }
  if (base.mag > 0) W.mag = Math.max(1, Math.round(base.mag * M.magK));
  W.reload = base.reload * M.reload; W.rate = base.rate * M.rate;
  W.adsK = M.adsK; W.moveK = M.moveK; W.supp = supp; W.noflash = noflash; W.cfg = c;
  if (supp) W.snd = { ...W.snd, sfx: 'suppressed', vol: (W.snd.vol || 0.2) * 0.5 };
  return W;
}

/** Estadísticas 0-100 para las barras del armero. */
export function statBars(W) {
  const cl = (x) => Math.max(0, Math.min(100, x));
  const rc = W.rc || { v: 0.01, h: 0.005 };
  const dmgTot = W.dmg * (W.pellets > 1 ? W.pellets * 0.6 : 1);
  return {
    'Daño': cl(100 * (dmgTot / 110) ** 0.55),
    'Alcance': cl(100 * (W.range / 400) ** 0.6),
    'Precisión': cl(100 * (1 - (W.adsSpread * 0.6 + W.spread * 0.4) / 0.05)),
    'Control': cl(100 - (rc.v * 1000 + rc.h * 600) * 2),
    'Cadencia': cl(100 * Math.min(1, (0.06 / W.rate) ** 0.55)),
    'Movilidad': cl(92 - W.adsZoom * 8 + ((W.adsK || 1) - 1) * 40 + ((W.moveK || 1) - 1) * 150),
  };
}

/* ---------- equipamiento elegido (Storage 'loadout'): arma principal y secundaria; la granada es única de momento ---------- */
export const GRENADE_TYPES = { frag: { name: 'Granada de fragmentación', desc: 'Explosión en área tras 2,5 s. Cuenta con 2.' } };
/** Equipamiento válido { p, s, g }: dos armas distintas de WEAPONS; si falta o es inválido, el de fábrica (START). */
export function sanitizeLoadout(x) {
  const ok = (k) => typeof k === 'string' && WEAPONS[k];
  let p = x && ok(x.p) ? x.p : START[0], sec = x && ok(x.s) ? x.s : START[1];
  if (p === sec) sec = START.find((k) => k !== p) || Object.keys(WEAPONS).find((k) => k !== p);
  return { p, s: sec, g: 'frag' };
}
export function getLoadout() { return sanitizeLoadout(Storage.get('loadout', null)); }
export function saveLoadout(l) { Storage.set('loadout', sanitizeLoadout(l)); }
/** Claves [principal, secundaria] con las que se aparece / reaparece. */
export const loadoutKeys = () => { const l = getLoadout(); return [l.p, l.s]; };
