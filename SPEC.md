# Arena Vector v3 — especificación (escrita por Opus, implementa Sonnet)

Base de partida: `/home/user/game/arena.html` (v2, un solo archivo, Babylon.js 8.56.2 UMD + PeerJS 1.5.5).
Todo el texto visible del juego en ESPAÑOL. Diseño 100 % original (inspirado en shooters de arena, sin nombres/arte/diseños de Halo).
Objetivo principal: MÓVIL (Android, landscape) + escritorio. Rendimiento en gama media (Helio G85, 2 GB RAM).

## Estructura del repositorio (monorepo, npm workspaces)
```
/package.json            workspaces: ["client","server"]; scripts: dev, build, start, test
/client                  Vite 6/7 (versión publicada hace >2 semanas), salida en client/dist
  index.html
  src/main.js            arranque: crea Engine, carga Game
  src/engine/            "motor gráfico": NADA específico del juego aquí
    Engine.js            bucle, reloj fijo opcional, registro de sistemas (update(dt) por orden), eventos (EventBus)
    Renderer.js          Babylon Engine+Scene, presets de calidad (bajo/medio/alto) que cambian escala de render, sombras, glow, tamaño de texturas, relieve
    Input.js             teclado/ratón (pointer lock) y táctil (joystick, zona de mirar, botones) → acciones abstractas (move x/y, look dx/dy, fire, aim, jump, reload, swap, grenade, melee, use, scoreboard)
    Physics.js           mover con elipsoide (moveWithCollisions), gravedad, suelo, plataformas de salto, raycasts con filtro
    Audio.js             WebAudio sintetizado (disparos por perfil de arma, impactos, recarga, recogida, explosión)
    Textures.js          texturas procedurales en canvas + mapas de normales (de v2)
    Geometry.js          bev(), limb(), mergeChildren(), utilidades de malla (de v2)
    Net.js               transporte P2P (PeerJS): host/cliente, star topology, mensajes JSON; configurable con servidor de señalización propio (host/port/path/secure) o la nube de PeerJS
    Lobby.js             cliente REST del servidor Node (listar/crear/borrar salas, latido)
    UI.js                helpers DOM (pantallas, toasts)
    Storage.js           localStorage con try/catch
  src/game/
    Game.js              orquesta modos: práctica (bots) / host / cliente
    weapons.js           DATOS de armas (tabla) + modelos procedurales por arma (buildWeapon)
    soldier.js           modelo del soldado con PERSONALIZACIÓN y animaciones 3ª persona (andar, saltar, apuntar, recargar, morir)
    viewmodel.js         arma en 1ª persona con animaciones: balanceo, retroceso, RECARGA por fases (sacar cargador, meter, montar), APUNTAR (ADS: el arma se centra y se alinea la mira, FOV baja, sensibilidad baja), cambio de arma (bajar/subir), golpe
    map.js               Estación Kepler (de v2) + puntos de aparición de armas ampliados
    pickups.js           armas en el suelo + armas soltadas al morir
    bots.js              IA de práctica
    rules.js             daño, escudo/vida, regeneración, bajas, fin de partida
    hud.js               HUD nuevo
    menu.js              menús (ver abajo)
    customize.js         pantalla de personalización con vista 3D
  public/                icono, manifest
/server                  Node.js (>=20), sin framework pesado: express + peer (ExpressPeerServer)
  index.js               sirve client/dist, PeerServer en /peerjs, API de salas en /api/rooms
  rooms.js               salas en memoria: {id, code(5 letras), name, hostPeerId, map, mode, max, players, createdAt, lastBeat}; caducan sin latido 15 s
  test/                  pruebas con node:test
/android                 generado por Capacitor en CI (no se sube)
/capacitor.config.json   appId com.inesselene.arenavector, appName "Arena Vector", webDir client/dist, server.androidScheme https, cleartext permitido para LAN
/.github/workflows/apk.yml  CI: npm ci, test, build, cap add android, sync, assembleDebug, sube APK como Release "prueba-N"
/README.md               en español: cómo jugar, cómo arrancar el servidor (npm start), cómo conectar los móviles por Wi-Fi
```
Babylon y PeerJS se instalan con npm (`babylonjs` 8.x, `peerjs` 1.5.x) y se empaquetan: el APK debe funcionar sin internet en práctica.

## Personalización (customize.js + soldier.js)
- Color primario, secundario, color del visor (luz), casco (3 diseños originales: "Halcón" rendija horizontal, "Bastión" visor en T invertida ancha con mandíbula pesada, "Espectro" visor en V afilado con crestas), hombreras (3: estándar, pesadas, ligeras), mochila (2: celdas, antena), emblema (6 formas simples dibujadas en canvas en el pecho).
- Pantalla con el soldado girando (arrastrar para rotar), selectores táctiles grandes (44 px), guardado en Storage, enviado en el `hello` de red y aplicado en todos los clientes.

## Armas (weapons.js) — 8, todas con modelo procedural propio y color de trazador
| clave | nombre | tipo | notas |
|---|---|---|---|
| rifle | Fusil de pulsos | auto | inicial |
| pistol | Pistola Magna | semi, mira x1.6 | inicial |
| smg | Subfusil Enjambre | auto rápido, dispersión alta | suelo |
| carbine | Carabina Ráfaga | ráfaga de 3, mira x1.8 | suelo |
| shotgun | Escopeta de dispersión | 8 perdigones | suelo |
| rail | Rifle de riel | 1 disparo cargado, mira x4 | suelo (torres) |
| launcher | Lanzador Nova | proyectil explosivo lento (radio 4.5) | suelo (centro) |
| arc | Proyector de arco | haz continuo corto alcance, calienta en vez de munición | suelo |
Cada arma: dmg, head, rate, mag, reserve (munición de reserva finita, se recarga con armas iguales del suelo), reload, spread, adsSpread, adsFov, auto/burst, pellets, range, projectile?, heat?, sonido.

## Armas en el suelo (pickups.js) — problema reportado por Ines: "no se pueden agarrar en el suelo"
- Aviso claro en pantalla: "Mantén E / botón RECOGER para cambiar por <arma>" cuando estás encima. Botón táctil RECOGER que aparece solo cerca de un arma.
- Si ya llevas esa arma, recoger rellena reserva automáticamente al pasar por encima.
- Al cambiar, tu arma actual cae al suelo (se queda 30 s). Al morir sueltas tu arma.
- Puntos fijos de aparición (≥10 en el mapa) con anillo de color y el nombre flotando; reaparecen a los 30 s. Autoridad: el host (red) o local (práctica).

## HUD (hud.js) — mejorado
- Arriba izq: escudo como arco segmentado + barra de vida; abajo: icono del arma (dibujado en canvas) + munición grande + reserva + barra de cargador; segunda arma en pequeño; granadas.
- Retícula distinta por arma (círculo, cruz, punto, horquilla de escopeta), que se abre con la dispersión; marcador de impacto (X) y de baja.
- Indicadores de daño direccionales (arcos rojos hacia el atacante).
- Radar de movimiento abajo-izquierda (escritorio) / arriba-centro (móvil): enemigos que se mueven o disparan, radio 25 m.
- Barra de recarga/calor, aviso "SIN MUNICIÓN", marcador de puntuación arriba, feed de bajas con icono del arma, temporizador de partida.
- En móvil los controles táctiles no tapan el HUD; tamaños ≥44 px; zonas seguras (env(safe-area-inset-*)).

## Menús (menu.js)
Pantalla principal: JUGAR PRÁCTICA · MULTIJUGADOR · PERSONALIZAR · AJUSTES.
- MULTIJUGADOR: campo "Servidor" (por defecto el mismo origen si la página la sirve el servidor Node; en el APK, IP:puerto recordado, p. ej. 192.168.1.20:9000), botón Probar conexión, lista de salas (nombre, jugadores x/8, mapa, ping del host) con Actualizar, CREAR SALA (nombre, máx jugadores 2–8, límite de bajas), UNIRSE por lista o por código de 5 letras. Si no hay servidor Node, opción "Nube de PeerJS (código)" como respaldo.
- AJUSTES: calidad (Bajo/Medio/Alto, por defecto Bajo en táctil), sensibilidad mirar, invertir Y, FOV, volumen, ayuda de puntería (táctil), mostrar FPS.
- Sala de espera antes de empezar (host ve jugadores y pulsa EMPEZAR); también se puede entrar a partida en curso.

## Red
- Topología estrella, host autoritativo (vida/escudo/bajas/armas del suelo/proyectiles), igual que v2. Mensajes nuevos: `loadout` (personalización), `drop`, `pick`, `proj` (proyectil del lanzador), `reload` (para la animación remota), `ads`.
- El host registra la sala en el servidor Node (POST /api/rooms), manda latido cada 5 s y la borra al salir.
- Señalización WebRTC: PeerServer propio del servidor Node (misma IP/puerto, path /peerjs). STUN de Google en la config ICE.

## Servidor Node (server/)
- `npm start` → puerto 9000 (PORT env), escucha en 0.0.0.0, imprime las IPs LAN ("Abre http://192.168.x.x:9000 en los móviles").
- CORS abierto (el APK usa origen https://localhost).
- Rutas: GET /api/health, GET /api/rooms, POST /api/rooms, POST /api/rooms/:id/beat, DELETE /api/rooms/:id. Validación de tamaños de texto, límite 50 salas.
- Pruebas node:test para rooms.js y rutas.

## Rendimiento móvil
- Preset Bajo: escala de render ~1/1.4 dpr, sombras estáticas (render once) + sombras de mancha, sin relieve, texturas 256, glow ligero, 3 bots. Medio/Alto suben.
- Mallas fusionadas por material (de v2), materiales congelados donde se pueda, sin luces dinámicas nuevas.

## Pruebas que debe dejar
- `npm test` (servidor).
- Script `tools/smoke.mjs` con puppeteer-core + /usr/bin/google-chrome (args --no-sandbox --use-angle=swiftshader --enable-unsafe-swiftshader) que: abre el build servido por el servidor Node, inicia práctica, recoge un arma del suelo, recarga, apunta, dispara, abre personalizar; y con DOS navegadores crea sala vía servidor, la lista, se une, se ven, uno daña al otro. Guarda capturas en /tmp/av3shots. Ganchos de prueba en `window.__av`.
