import { B } from '../engine/babylon.js';
const V3 = B.Vector3;
export const arr = (v) => [+v.x.toFixed(2), +v.y.toFixed(2), +v.z.toFixed(2)];
export function jitter(d, s) {
  if (!s) return d;
  const r = d.clone(); r.x += (Math.random() - 0.5) * s * 2; r.y += (Math.random() - 0.5) * s * 2; r.z += (Math.random() - 0.5) * s * 2;
  return r.normalize();
}
export const rndPick = (a) => a[Math.floor(Math.random() * a.length)];
export { V3 };
