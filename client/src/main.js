// Arranque: crea Renderer, Engine y Game.
import './style.css';
import { Renderer, QUALITY } from './engine/Renderer.js';
import { Engine } from './engine/Engine.js';
import { initGeometry } from './engine/Geometry.js';
import { createTextures } from './engine/Textures.js';
import { Input } from './engine/Input.js';
import { GameAudio } from './engine/Audio.js';
import { Physics } from './engine/Physics.js';
import { Net } from './engine/Net.js';
import { Lobby } from './engine/Lobby.js';
import { Storage } from './engine/Storage.js';
import { UI, $ } from './engine/UI.js';
import { Fx } from './game/fx.js';
import { initSoldier, defaultLoadout, sanitizeLoadout, buildSoldier, disposeSoldier, animateSoldier, setSoldierWeapon, COLORS, VISORS } from './game/soldier.js';
import { preloadSoldierModel } from './game/soldierModel.js';
import { HUD, buildTouchLayer } from './game/hud.js';
import { Game } from './game/Game.js';
import { initMenu } from './game/menu.js';
import { initCustomize } from './game/customize.js';
import { initArmory } from './game/armory.js';

const qs = new URLSearchParams(location.search);
const TOUCH = qs.has('touch') || ((matchMedia('(pointer:coarse)').matches || 'ontouchstart' in window) && !qs.has('desk'));
if (TOUCH) document.body.classList.add('touch');

const defaults = { q: TOUCH ? 'bajo' : 'alto', sens: 1, invertY: false, fov: 72, vol: 0.8, assist: 1, autofire: false, fireLeft: false, btnScale: 100, sensAds: 1, haptics: true, diff: 3, fps: false, server: '', cloud: false, name: 'Soldado', lo: defaultLoadout() };
const settings = Object.assign({}, defaults, Storage.get('settings', {}));
if (qs.get('q') && QUALITY[qs.get('q')]) settings.q = qs.get('q');
if (!QUALITY[settings.q]) settings.q = defaults.q;
settings.lo = sanitizeLoadout(settings.lo);
if (typeof settings.assist === 'boolean') settings.assist = settings.assist ? 1 : 0;

async function boot() {
  const canvas = $('c');
  const renderer = new Renderer(canvas, { quality: settings.q });
  const { scene } = renderer;
  initGeometry(scene, renderer.shadows, renderer.q.charShadows);
  const TX = createTextures(scene, { size: renderer.q.tex, bump: renderer.q.bump });
  initSoldier(scene, TX, renderer.qname);
  await preloadSoldierModel(new URL('models/soldier.glb', document.baseURI).href); // modelo del soldado (si falla, se usa el procedural)
  const engine = new Engine(renderer);
  const input = new Input(canvas, { touch: TOUCH });
  const audio = new GameAudio(), net = new Net(), lobby = new Lobby('');
  const physics = new Physics(scene), fx = new Fx(scene);
  const hud = new HUD(TOUCH);
  const app = $('app');
  const touchUI = buildTouchLayer();
  const uiRoot = document.createElement('div'); uiRoot.id = 'ui';
  app.append(uiRoot); hud.mount(app); app.append(touchUI.layer);
  input.bindTouch(touchUI.layer, touchUI.joy, touchUI.knob, touchUI.hint);
  UI.register = ((reg) => function (name, el) { reg.call(this, name, el); uiRoot.append(el); })(UI.register);
  const game = new Game({ renderer, engine, input, audio, net, lobby, hud, physics, fx, settings, touch: TOUCH, ui: UI, TX });
  initMenu(game, { touch: TOUCH, lobby, defaults });
  initCustomize(game, { onDone: () => game.closeCustomize() });
  initArmory(game);
  game.camFor('main');
  game.setShowcase(game.lo);
  hud.show(false);
  UI.show(/[?&]skiptitle/.test(location.search) ? 'main' : 'title');
  engine.start();
  $('load').remove();
  window.__av = {
    soldierApi: { buildSoldier, disposeSoldier, animateSoldier, setSoldierWeapon, COLORS, VISORS }, // pruebas y capturas
    game, engine, renderer, input, net, lobby, hud, scene, settings, UI,
    get P() { return game.P; }, get ENT() { return game.ENT; }, get me() { return game.me; }, get mode() { return game.mode; }, get code() { return game.net.code; },
    start: (m, map) => (m === 'practice' ? game.startPractice(map) : null),
    forceActive: (v = true) => { game.forceOn = v; input.locked = v; },
    set god(v) { game.god = !!v; },
    set yaw(v) { game.yaw = v; }, set pitch(v) { game.pitch = v; },
  };
}
boot().catch((e) => { console.error(e); const l = $('load'); if (l) l.textContent = 'No se pudo iniciar el motor 3D: ' + e.message; });
