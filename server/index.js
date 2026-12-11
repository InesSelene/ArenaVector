import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import fs from 'node:fs';
import { fileURLToPath } from 'node:url';
import { ExpressPeerServer } from 'peer';
import { createApp } from './app.js';
import { Rooms } from './rooms.js';

const here = path.dirname(fileURLToPath(import.meta.url));
const dist = path.resolve(here, '../client/dist');
const PORT = Number(process.env.PORT) || 9000;

const rooms = new Rooms();
const app = createApp({ rooms, staticDir: fs.existsSync(dist) ? dist : null });
const server = http.createServer(app);

// Señalización WebRTC propia en /peerjs (misma IP y puerto).
const peerServer = ExpressPeerServer(server, { path: '/', allow_discovery: false, proxied: true });
app.use('/peerjs', peerServer);

server.listen(PORT, '0.0.0.0', () => {
  console.log(`Arena Vector v3 · servidor en el puerto ${PORT}`);
  if (!fs.existsSync(dist)) console.log('Aviso: falta client/dist. Ejecuta "npm run build" primero.');
  for (const list of Object.values(os.networkInterfaces()))
    for (const i of list || []) if (i.family === 'IPv4' && !i.internal) console.log(`Abre http://${i.address}:${PORT} en los móviles`);
  console.log(`Local: http://localhost:${PORT}`);
});
