import test from 'node:test';
import assert from 'node:assert/strict';
import http from 'node:http';
import { createApp } from '../app.js';
import { Rooms } from '../rooms.js';

async function withServer(fn) {
  const server = http.createServer(createApp({ rooms: new Rooms() }));
  await new Promise((r) => server.listen(0, '127.0.0.1', r));
  const base = `http://127.0.0.1:${server.address().port}`;
  try { await fn(base); } finally { server.close(); }
}
const j = (base, p, method = 'GET', body) =>
  fetch(base + p, { method, headers: { 'content-type': 'application/json' }, body: body ? JSON.stringify(body) : undefined }).then(async (r) => ({ status: r.status, headers: r.headers, body: await r.json() }));

test('health y CORS abierto', async () => {
  await withServer(async (b) => {
    const r = await j(b, '/api/health');
    assert.equal(r.status, 200);
    assert.equal(r.body.ok, true);
    assert.equal(r.headers.get('access-control-allow-origin'), '*');
  });
});

test('ciclo completo de sala', async () => {
  await withServer(async (b) => {
    let r = await j(b, '/api/rooms', 'POST', { name: 'Prueba', hostPeerId: 'av3-XXXXX', max: 4 });
    assert.equal(r.status, 201);
    const id = r.body.room.id;
    r = await j(b, '/api/rooms');
    assert.equal(r.body.rooms.length, 1);
    r = await j(b, `/api/rooms/${id}/beat`, 'POST', { players: 2 });
    assert.equal(r.body.room.players, 2);
    r = await j(b, `/api/rooms/code/${r.body.room.code}`);
    assert.equal(r.status, 200);
    r = await j(b, `/api/rooms/${id}`, 'DELETE');
    assert.equal(r.status, 200);
    r = await j(b, `/api/rooms/${id}/beat`, 'POST', {});
    assert.equal(r.status, 404);
    r = await j(b, '/api/rooms');
    assert.equal(r.body.rooms.length, 0);
  });
});

test('validación', async () => {
  await withServer(async (b) => {
    assert.equal((await j(b, '/api/rooms', 'POST', { name: 'x' })).status, 400);
    const bad = await fetch(b + '/api/rooms', { method: 'POST', headers: { 'content-type': 'application/json' }, body: '{nope' });
    assert.equal(bad.status, 400);
  });
});
