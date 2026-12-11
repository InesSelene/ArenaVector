import test from 'node:test';
import assert from 'node:assert/strict';
import { Rooms } from '../rooms.js';

test('crea una sala con código de 5 letras', () => {
  const r = new Rooms();
  const { room } = r.create({ name: 'Mi sala', hostPeerId: 'av3-ABCDE', max: 4 });
  assert.match(room.code, /^[A-Z]{5}$/);
  assert.equal(room.max, 4);
  assert.equal(room.players, 1);
  assert.equal(r.list().length, 1);
});

test('limita tamaños y valores', () => {
  const r = new Rooms();
  const { room } = r.create({ name: 'x'.repeat(200), hostPeerId: 'abc', max: 99, kills: 1 });
  assert.equal(room.name.length, 24);
  assert.equal(room.max, 8);
  assert.equal(room.kills, 5);
});

test('rechaza hostPeerId inválido', () => {
  const r = new Rooms();
  assert.equal(r.create({ name: 'a', hostPeerId: '' }).status, 400);
  assert.equal(r.create({ name: 'a', hostPeerId: 'a b<' }).status, 400);
});

test('limite de 50 salas', () => {
  const r = new Rooms();
  for (let i = 0; i < 50; i++) assert.ok(r.create({ hostPeerId: 'h' + i }).room);
  assert.equal(r.create({ hostPeerId: 'extra' }).status, 429);
});

test('caduca sin latido y el latido la mantiene', () => {
  let t = 1000;
  const r = new Rooms({ now: () => t });
  const a = r.create({ hostPeerId: 'a' }).room;
  const b = r.create({ hostPeerId: 'b' }).room;
  t += 10000;
  assert.ok(r.beat(a.id, { players: 3 }));
  t += 10000;
  const ids = r.list().map((x) => x.id);
  assert.deepEqual(ids, [a.id]);
  assert.equal(r.beat(b.id), null);
  assert.equal(r.list()[0].players, 3);
});

test('borrar y buscar por código', () => {
  const r = new Rooms();
  const { room } = r.create({ hostPeerId: 'a' });
  assert.equal(r.byCode(room.code.toLowerCase()).id, room.id);
  assert.ok(r.remove(room.id));
  assert.equal(r.byCode(room.code), null);
});

test('códigos únicos', () => {
  const r = new Rooms();
  const codes = new Set();
  for (let i = 0; i < 40; i++) codes.add(r.create({ hostPeerId: 'h' + i }).room.code);
  assert.equal(codes.size, 40);
});
