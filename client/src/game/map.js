// Estación Kepler: arena, cielo, puntos de aparición y de armas.
import { B } from '../engine/babylon.js';
import { mat, C3 } from '../engine/Geometry.js';

const V3 = B.Vector3, MB = B.MeshBuilder;
const rnd = (a, b) => a + Math.random() * (b - a);

export const SPAWNS = [[42, 3.6, -5], [42, 3.6, 5], [-42, 3.6, -5], [-42, 3.6, 5], [41, 0, 0], [-41, 0, 0], [45, 0, -30], [-45, 0, 30], [45, 0, 30], [-45, 0, -30], [10, 0, -30], [-10, 0, 30], [8, 0, -18], [-8, 0, 18], [0, 3.6, -5]];
// Puntos fijos de aparición de armas (15)
export const PICKS = [
  { w: 'launcher', p: [0, 3.6, 3.4] },
  { w: 'rail', p: [22, 5.5, -24] }, { w: 'rail', p: [-22, 5.5, 24] },
  { w: 'shotgun', p: [0, 0, 5.5] }, { w: 'shotgun', p: [0, 0, -5.5] },
  { w: 'smg', p: [-30, 0, -8] }, { w: 'smg', p: [30, 0, 8] },
  { w: 'carbine', p: [-12, 0, 20] }, { w: 'carbine', p: [12, 0, -20] },
  { w: 'arc', p: [38, 3.6, 0] }, { w: 'arc', p: [-38, 3.6, 0] },
  { w: 'rifle', p: [-8, 0, -30] }, { w: 'rifle', p: [8, 0, 30] },
  { w: 'pistol', p: [-24, 0, 6] }, { w: 'pistol', p: [24, 0, -6] },
];
export const PADS = [{ p: [22, 0, -17.6], v: [0, 15, -5] }, { p: [-22, 0, 17.6], v: [0, 15, 5] }];
export const WAYPOINTS = [[-25, -25], [25, 25], [-25, 25], [25, -25], [0, -22], [0, 22], [-20, 0], [20, 0], [-40, 0], [40, 0], [-10, -30], [10, 30], [-44, -28], [44, 28], [8, -8], [-8, 8]];

export function buildMap(scene, renderer, TX) {
  const q = renderer.q, shadows = renderer.shadows, LOW = !q.bump;
  const M = {
    floor: mat('mFloor', '#ffffff', { tx: TX.floor, spec: 0.12 }),
    wall: mat('mWall', '#ffffff', { tx: TX.wall, spec: 0.25 }),
    metal: mat('mMetal', '#ffffff', { tx: TX.metal, spec: 0.5, pow: 64 }),
    trim: mat('mTrim', '#ffffff', { tx: TX.trim, spec: 0.2 }),
    crate: mat('mCrate', '#ffffff', { tx: TX.crate, spec: 0.15 }),
    light: mat('mLight', '#000000', { em: '#47e6ff', noLight: 1 }),
    warm: mat('mWarm', '#000000', { em: '#ffb052', noLight: 1 }),
    pad: mat('mPad', '#000000', { em: '#5cff9d', noLight: 1 }),
    core: mat('mCore', '#0a3340', { em: '#36d6ff' }),
  };
  // ---------- cielo ----------
  {
      const W=1024,H=512,t=new B.DynamicTexture('sky',{width:W,height:H},scene,true),g=t.getContext();g.translate(0,H);g.scale(1,-1);
      const gr=g.createLinearGradient(0,0,0,H);gr.addColorStop(0,'#141d33');gr.addColorStop(.25,'#3c5378');gr.addColorStop(.4,'#a58fa0');gr.addColorStop(.5,'#f2b98a');gr.addColorStop(.53,'#6e6a70');gr.addColorStop(1,'#26252a');
      g.fillStyle=gr;g.fillRect(0,0,W,H);
      for(let i=0;i<500;i++){g.fillStyle=`rgba(255,255,255,${Math.random()*.8*(1-i/700)})`;g.fillRect(Math.random()*W,Math.random()*H*.3,1.5,1.5)}
      const px=W*.3,py=H*.27,pr=70;const pg=g.createRadialGradient(px-25,py-25,10,px,py,pr);pg.addColorStop(0,'#f1d7b5');pg.addColorStop(.7,'#b37a5b');pg.addColorStop(1,'#5a3a40');
      g.save();g.beginPath();g.arc(px,py,pr,0,7);g.fillStyle=pg;g.fill();g.clip();for(let i=0;i<9;i++){g.fillStyle=`rgba(90,50,40,${rnd(.08,.25)})`;g.fillRect(px-pr,py-pr+i*16+rnd(0,6),pr*2,rnd(3,9))}g.restore();
      g.strokeStyle='rgba(240,215,190,.55)';g.lineWidth=5;g.beginPath();g.ellipse(px,py,pr*1.9,pr*.38,-.25,0,7);g.stroke();
      g.fillStyle='#e8ecf2';g.beginPath();g.arc(W*.78,H*.18,9,0,7);g.fill();
      g.fillStyle='#2c2b31';g.beginPath();g.moveTo(0,H*.52);for(let x=0;x<=W;x+=16)g.lineTo(x,H*.505-Math.abs(Math.sin(x*.013)*Math.cos(x*.031))*28-(x%96<16?18:0));g.lineTo(W,H*.53);g.lineTo(0,H*.53);g.fill();
      t.update();
      const sky=MB.CreateSphere('sky',{diameter:900,segments:24,sideOrientation:B.Mesh.BACKSIDE},scene);
      const m=new B.StandardMaterial('skyM',scene);m.emissiveTexture=t;m.disableLighting=true;m.fogEnabled=false;sky.material=m;sky.isPickable=false;sky.infiniteDistance=true;sky.rotation.y=2.3;
  }
  // ---------- nivel ----------
  
  const LV = {};
  const add=(k,m)=>((LV[k]=LV[k]||[]).push(m),m);
  function blk(x,y,z,w,h,d,k='wall',ry=0){const T=4,u=(a,b)=>new B.Vector4(0,0,a/T,b/T);
    const b=MB.CreateBox('lv',{width:w,height:h,depth:d,faceUV:[u(w,h),u(w,h),u(d,h),u(d,h),u(w,d),u(w,d)]},scene);b.position.set(x,y+h/2,z);b.rotation.y=ry;return add(k,b)}
  function deco(k,m){m.isPickable=false;return add('d_'+k,m)}
  function ramp(cx,cz,len,rise,wid,axis,s){
    const L=Math.hypot(len,rise),a=Math.atan2(rise,len);
    const r=axis==='x'?blk(cx,0,cz,L,.4,wid,'metal'):blk(cx,0,cz,wid,.4,L,'metal');
    r.position.y=rise/2-.12;if(axis==='x')r.rotation.z=s*a;else r.rotation.x=s*a;return r;
  }
  {
    const fl=MB.CreateGround('floor',{width:100,height:70},scene);fl.material=M.floor;fl.checkCollisions=true;fl.receiveShadows=true;fl.metadata={level:1};fl.freezeWorldMatrix();
    for(const [x,z,w,d] of [[0,-35.5,101,1],[0,35.5,101,1],[-50.5,0,1,72],[50.5,0,1,72]])blk(x,0,z,w,9,d);
    for(let x=-45;x<=45;x+=10)for(const s of [-1,1]){blk(x,0,s*34.6,1.4,9,1,'metal');if(x<45)deco('light',MB.CreateBox('l',{width:8.6,height:.12,depth:.1},scene)).position.set(x+5,2.4,s*34.94)}
    for(let z=-25;z<=25;z+=10)for(const s of [-1,1]){blk(s*49.6,0,z,1,9,1.4,'metal');if(z<25)deco('light',MB.CreateBox('l',{width:.1,height:.12,depth:8.6},scene)).position.set(s*49.94,2.4,z+5)}
    for(const [x,z,w,d] of [[0,-35,101,1.4],[0,35,101,1.4],[-50,0,1.4,72],[50,0,1.4,72]])blk(x,9,z,w,.5,d,'trim');
    for(const s of [-1,1]){
      // base elevada con techo
      blk(s*41,3,0,14,.6,22,'metal');
      for(const [x,z] of [[35,-10],[47,-10],[35,10],[47,10]])blk(s*x,0,z,1.2,3,1.2,'wall');
      blk(s*41,3.6,-10.7,14,2.2,.6,'wall');blk(s*41,3.6,10.7,14,2.2,.6,'wall');
      blk(s*44,5.8,0,8,.4,22,'metal');
      blk(s*34.3,3.6,-4.5,.6,1.1,4,'trim');blk(s*34.3,3.6,4.5,.6,1.1,4,'trim');
      for(const z of [-8.75,8.75])ramp(s*29,z,10,3.6,3.5,'x',s);
      deco('warm',MB.CreateBox('l',{width:.1,height:.1,depth:20},scene)).position.set(s*40.05,5.75,0);
      blk(s*45,3.6,-6,1.6,1.6,1.6,'crate',.3);blk(s*45,3.6,6,1.6,1.6,1.6,'crate',-.2);
      // puente hacia el centro
      blk(s*20.5,3,0,27,.6,3,'metal');blk(s*20.5,3.6,-1.55,27,.8,.12,'trim');blk(s*20.5,3.6,1.55,27,.8,.12,'trim');
      blk(s*20,0,0,1.2,3,1.2,'wall');
      ramp(0,s*11.9,10,3.6,4,'z',s);
      // torre con plataforma de salto
      const tz=-s*24,tx=s*22;
      blk(tx,0,tz,5,5.5,5,'wall');
      for(const [dx,dz,w,d] of [[0,2.3,5,.4],[0,-2.3,5,.4],[2.3,0,.4,4.2],[-2.3,0,.4,4.2]])if(dz!==s*2.3)blk(tx+dx,5.5,tz+dz,w,.9,d,'trim');
      deco('light',MB.CreateBox('l',{width:5.05,height:.12,depth:5.05},scene)).position.set(tx,4.4,tz);
      // carriles laterales
      for(const x of [-30,-10,10,30])blk(x,0,s*24,8,1.3,.8,'wall');
      for(const [x,z,r] of [[-18,29,.4],[4,30,-.3],[26,28,.2],[-38,22,.6]])blk(x*s,0,z*s,1.6,1.6,1.6,'crate',r);
      blk(-6*s,0,29*s,1.6,1.6,1.6,'crate');blk(-6*s,1.6,29*s,1.6,1.6,1.6,'crate',.4);
      for(const [x,z,ry] of [[14,8,.5],[-14,-8,.5],[30,-14,-.4],[-30,14,-.4]])blk(x*s,0,z*s,4,1.2,.8,'wall',ry);
      const col=MB.CreateCylinder('lv',{diameter:1.8,height:7,tessellation:LOW?10:16},scene);col.position.set(s*12,3.5,-s*14);add('metal',col);
      deco('light',MB.CreateTorus('l',{diameter:1.9,thickness:.1,tessellation:LOW?12:24},scene)).position.set(s*12,2.6,-s*14);
    }
    const oct=MB.CreateCylinder('lv',{diameter:15,height:.6,tessellation:8},scene);oct.position.y=3.3;oct.rotation.y=Math.PI/8;add('metal',oct);
    for(const [x,z] of [[-4.6,-4.6],[4.6,-4.6],[-4.6,4.6],[4.6,4.6]])blk(x,0,z,1.2,3,1.2,'wall');
    blk(0,3.6,-2.6,3.2,1.1,.6,'trim');blk(0,3.6,2.6,3.2,1.1,.6,'trim');
    blk(0,0,0,2.6,.7,2.6,'metal');
    const core=MB.CreateCylinder('core',{diameter:1.5,height:2.3,tessellation:12},scene);core.position.y=1.85;core.material=M.core;core.checkCollisions=true;core.metadata={level:1};
    scene.onBeforeRenderObservable.add(()=>{const k=.6+Math.sin(performance.now()/400)*.25;M.core.emissiveColor.set(.21*k,.84*k,k)});
    for(const p of PADS){const d=MB.CreateCylinder('pad',{diameter:2.2,height:.12,tessellation:16},scene);d.position.set(p.p[0],.06,p.p[2]);d.material=M.pad;d.isPickable=false;
      const r=MB.CreateTorus('padR',{diameter:2.6,thickness:.08,tessellation:20},scene);r.position.set(p.p[0],.1,p.p[2]);r.material=M.pad;r.isPickable=false}
    for(const k in LV){const mesh=B.Mesh.MergeMeshes(LV[k],true,true);
      if(k.startsWith('d_')){mesh.material=M[k.slice(2)];mesh.isPickable=false;continue}
      mesh.material=M[k];mesh.checkCollisions=true;mesh.receiveShadows=true;mesh.metadata={level:1};shadows.addShadowCaster(mesh);mesh.freezeWorldMatrix()}
  }
  return { M };
}
