import express from 'express';
import cors from 'cors';
import { Rooms } from './rooms.js';

export function createApp({ rooms = new Rooms(), staticDir = null } = {}) {
  const app = express();
  app.disable('x-powered-by');
  app.use(cors());
  app.use(express.json({ limit: '4kb' }));

  app.get('/api/health', (_req, res) => res.json({ ok: true, name: 'Arena Vector', version: 3, rooms: rooms.list().length }));
  app.get('/api/rooms', (_req, res) => res.json({ rooms: rooms.list() }));
  app.get('/api/rooms/code/:code', (req, res) => {
    const r = rooms.byCode(req.params.code);
    r ? res.json({ room: r }) : res.status(404).json({ error: 'No existe esa sala' });
  });
  app.post('/api/rooms', (req, res) => {
    const out = rooms.create(req.body);
    if (out.error) return res.status(out.status).json({ error: out.error });
    res.status(201).json({ room: out.room });
  });
  app.post('/api/rooms/:id/beat', (req, res) => {
    const r = rooms.beat(req.params.id, req.body);
    r ? res.json({ room: r }) : res.status(404).json({ error: 'La sala caducó' });
  });
  app.delete('/api/rooms/:id', (req, res) => {
    rooms.remove(req.params.id) ? res.json({ ok: true }) : res.status(404).json({ error: 'No existe esa sala' });
  });

  if (staticDir) app.use(express.static(staticDir, { maxAge: '1h' }));
  app.use((err, _req, res, _next) => res.status(400).json({ error: 'Petición no válida' }));
  return app;
}
