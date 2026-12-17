// Texturas procedurales dibujadas en canvas + mapas de normales.
import { B } from './babylon.js';

export const rnd = (a, b) => a + Math.random() * (b - a);

export function createTextures(scene, { size = 512, bump = true } = {}) {
  const TS = size, LOW = !bump;
  function canvasTex(name, draw, o = {}) {
    const t = new B.DynamicTexture(name, { width: TS, height: TS }, scene, true);
    const g = t.getContext();
    draw(g, TS); t.update();
    t.wrapU = t.wrapV = B.Texture.WRAP_ADDRESSMODE; t.anisotropicFilteringLevel = LOW ? 1 : 8;
    let n = null;
    if (o.bump && !LOW) {
      const src = g.getImageData(0, 0, TS, TS).data, n2 = new B.DynamicTexture(name + 'N', { width: TS, height: TS }, scene, true), ng = n2.getContext(), out = ng.createImageData(TS, TS), k = o.bump;
      const L = (x, y) => { x = (x + TS) % TS; y = (y + TS) % TS; const i = (y * TS + x) * 4; return (src[i] + src[i + 1] + src[i + 2]) / 765; };
      for (let y = 0; y < TS; y++) for (let x = 0; x < TS; x++) {
        const dx = (L(x + 1, y) - L(x - 1, y)) * k, dy = (L(x, y + 1) - L(x, y - 1)) * k, l = Math.hypot(dx, dy, 1), i = (y * TS + x) * 4;
        out.data[i] = (-dx / l * 0.5 + 0.5) * 255; out.data[i + 1] = (dy / l * 0.5 + 0.5) * 255; out.data[i + 2] = (1 / l * 0.5 + 0.5) * 255; out.data[i + 3] = 255;
      }
      ng.putImageData(out, 0, 0); n2.update(); n2.wrapU = n2.wrapV = 1; n = n2;
    }
    return { t, n };
  }
  function grime(g, s, n, a) { for (let i = 0; i < n; i++) { g.fillStyle = `rgba(0,0,0,${Math.random() * a})`; const w = rnd(4, s / 6); g.fillRect(rnd(0, s), rnd(0, s), w, rnd(2, w)); } }
  function scratches(g, s, n) { g.lineWidth = 1; for (let i = 0; i < n; i++) { g.strokeStyle = `rgba(255,255,255,${rnd(0.05, 0.18)})`; const x = rnd(0, s), y = rnd(0, s); g.beginPath(); g.moveTo(x, y); g.lineTo(x + rnd(-30, 30), y + rnd(-12, 12)); g.stroke(); } }
  const TX={
    floor:canvasTex('tFloor',(g,s)=>{g.fillStyle='#b5b1a9';g.fillRect(0,0,s,s);grime(g,s,500,.06);
      const q=s/2;g.strokeStyle='rgba(40,38,35,.55)';g.lineWidth=s/170;for(let i=0;i<=2;i++){g.beginPath();g.moveTo(i*q,0);g.lineTo(i*q,s);g.stroke();g.beginPath();g.moveTo(0,i*q);g.lineTo(s,i*q);g.stroke()}
      g.fillStyle='rgba(30,30,30,.25)';for(const [x,y] of [[q*.5,q*.5],[q*1.5,q*1.5]]){g.fillRect(x-s/20,y-s/80,s/10,s/40)}
      g.strokeStyle='rgba(255,255,255,.18)';g.lineWidth=2;g.strokeRect(q*.08,q*.08,q*.84,q*.84);scratches(g,s,60)},{bump:2.5}),
    wall:canvasTex('tWall',(g,s)=>{g.fillStyle='#7f8a96';g.fillRect(0,0,s,s);grime(g,s,300,.07);
      const c=s/4;for(let i=0;i<4;i++){g.fillStyle=i%2?'#76818d':'#87929e';g.fillRect(0,i*c,s,c-4);g.fillStyle='rgba(20,25,30,.7)';g.fillRect(0,i*c+c-4,s,4)}
      g.fillStyle='rgba(20,25,30,.7)';g.fillRect(s/2-2,0,4,s);
      g.fillStyle='#4a535d';for(let k=0;k<6;k++)g.fillRect(s*.62,s*.3+k*s/40,s*.28,s/80);
      g.fillStyle='rgba(255,255,255,.5)';for(let x=8;x<s;x+=s/8)for(let y=10;y<s;y+=c)g.fillRect(x,y,3,3);scratches(g,s,80)},{bump:3}),
    metal:canvasTex('tMetal',(g,s)=>{g.fillStyle='#4b535c';g.fillRect(0,0,s,s);
      const k=s/16;for(let y=0;y<16;y++)for(let x=0;x<16;x++){g.fillStyle=(x+y)%2?'#5b646e':'#434b54';g.save();g.translate(x*k+k/2,y*k+k/2);g.rotate((x+y)%2?.6:-.6);g.fillRect(-k*.32,-k*.08,k*.64,k*.16);g.restore()}
      g.strokeStyle='rgba(15,18,22,.8)';g.lineWidth=4;g.strokeRect(2,2,s-4,s-4);grime(g,s,200,.08);scratches(g,s,60)},{bump:3}),
    trim:canvasTex('tTrim',(g,s)=>{g.fillStyle='#d99a1e';g.fillRect(0,0,s,s);g.fillStyle='#1b1d20';for(let i=-s;i<s*2;i+=s/4){g.beginPath();g.moveTo(i,0);g.lineTo(i+s/8,0);g.lineTo(i+s/8-s,s);g.lineTo(i-s,s);g.fill()}grime(g,s,200,.12);scratches(g,s,50)},{bump:1.5}),
    crate:canvasTex('tCrate',(g,s)=>{g.fillStyle='#5d6b4a';g.fillRect(0,0,s,s);grime(g,s,200,.1);g.strokeStyle='#3e4832';g.lineWidth=s/14;g.strokeRect(s/28,s/28,s-s/14,s-s/14);
      g.beginPath();g.moveTo(s/14,s/14);g.lineTo(s-s/14,s-s/14);g.stroke();g.fillStyle='#e8d9a8';g.font=`700 ${s/9}px sans-serif`;g.fillText('KPL-07',s*.56,s*.3);g.fillStyle='#d99a1e';g.fillRect(s*.12,s*.78,s*.3,s/22);scratches(g,s,70)},{bump:2.5}),
    armor:canvasTex('tArmor',(g,s)=>{g.fillStyle='#e6e6e6';g.fillRect(0,0,s,s);
      g.strokeStyle='rgba(60,60,60,.55)';g.lineWidth=3;for(let i=0;i<7;i++){g.beginPath();const y=rnd(0,s);g.moveTo(0,y);g.lineTo(s*.4,y);g.lineTo(s*.5,y+s*.08);g.lineTo(s,y+s*.08);g.stroke()}
      for(let i=0;i<5;i++){g.beginPath();const x=rnd(0,s);g.moveTo(x,0);g.lineTo(x,s);g.stroke()}
      g.fillStyle='rgba(80,80,80,.6)';for(let i=0;i<30;i++)g.fillRect(rnd(0,s),rnd(0,s),4,4);
      grime(g,s,160,.05);g.lineWidth=1;for(let i=0;i<160;i++){g.strokeStyle=`rgba(255,255,255,${rnd(.2,.6)})`;const x=rnd(0,s),y=rnd(0,s);g.beginPath();g.moveTo(x,y);g.lineTo(x+rnd(-14,14),y+rnd(-5,5));g.stroke()}},{bump:2}),
    suit:canvasTex('tSuit',(g,s)=>{g.fillStyle='#2a2e33';g.fillRect(0,0,s,s);for(let y=0;y<s;y+=6)for(let x=(y/6%2)*6;x<s;x+=12){g.fillStyle='#33383e';g.fillRect(x,y,6,6)}grime(g,s,80,.15)},{bump:4}),
  };
  TX.floor.t.uScale = TX.floor.t.vScale = 24;
  if (TX.floor.n) TX.floor.n.uScale = TX.floor.n.vScale = 24;
  return TX;
}

/** Mapa de brillo (especular) compartido para el metal de las armas: cepillado, arañazos y desgaste. 256 px, una sola instancia por escena. */
const SCR = new WeakMap();
export function weaponScratch(scene) {
  if (SCR.has(scene)) return SCR.get(scene);
  const S = 256, t = new B.DynamicTexture('wScratch', { width: S, height: S }, scene, true), g = t.getContext();
  g.fillStyle = '#b4b4b4'; g.fillRect(0, 0, S, S);
  for (let i = 0; i < 520; i++) { const v = 150 + Math.random() * 105 | 0; g.fillStyle = `rgba(${v},${v},${v},${0.18 + Math.random() * 0.3})`; g.fillRect(rnd(0, S), rnd(0, S), rnd(18, 90), 1); } // cepillado
  for (let i = 0; i < 64; i++) { g.strokeStyle = `rgba(255,255,255,${rnd(0.3, 0.8)})`; g.lineWidth = 1; const x = rnd(0, S), y = rnd(0, S); g.beginPath(); g.moveTo(x, y); g.lineTo(x + rnd(-26, 26), y + rnd(-8, 8)); g.stroke(); } // arañazos que brillan
  for (let i = 0; i < 40; i++) { g.fillStyle = `rgba(40,40,40,${rnd(0.2, 0.5)})`; const w = rnd(3, 14); g.fillRect(rnd(0, S), rnd(0, S), w, rnd(2, w)); } // manchas mates
  t.update(); t.wrapU = t.wrapV = B.Texture.WRAP_ADDRESSMODE;
  SCR.set(scene, t); return t;
}
