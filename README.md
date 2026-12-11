# Arena Vector v3

Shooter de arena en primera persona para **móvil (Android, horizontal)** y **escritorio**, hecho con Babylon.js.
Mapa **Estación Kepler**, 8 armas, bots de práctica y multijugador de 2 a 8 jugadores con sala de espera.
Todo el texto del juego está en español y el diseño (soldados, armas, mapa) es original.

## Cómo jugar

**Escritorio**

| Acción | Tecla |
|---|---|
| Moverse | `W` `A` `S` `D` |
| Saltar | `Espacio` |
| Disparar / apuntar | Clic izquierdo / clic derecho (mantener) |
| Recargar | `R` |
| **Recoger arma del suelo** | **Mantén `E`** cuando salga el aviso |
| Cambiar de arma | `Q` o rueda del ratón |
| Agacharse (mantener) | `C` |
| Granada / golpe | `G` / `V` |
| Marcador | `Tab` |
| Pausa | `Esc` |

**Móvil**: joystick a la izquierda, desliza a la derecha para mirar. Los botones forman un arco alrededor de FUEGO: SALTO, RECARGA, MIRA (alterna apuntar), ARMA (cambiar), GRANADA, GOLPE, AGACHAR (alterna) y **RECOGER** (aparece solo cuando estás sobre un arma del suelo). Se puede mantener FUEGO y arrastrar el dedo para apuntar a la vez.

**Ajustes útiles**: dificultad de los bots (Fácil/Normal/Difícil), sensibilidad al mirar y al apuntar con mira por separado, ayuda de puntería táctil (Off/Baja/Alta), disparo automático al apuntar a un enemigo (Off por defecto), botón de fuego también a la izquierda, tamaño de los botones (80–130 %) y vibración.

### Disparo y HUD (v3.1)

Cada arma tiene retroceso con patrón (sube y deriva en zigzag y se recupera); la dispersión crece con el fuego continuo, al moverte y en el aire, y baja al apuntar y agachado. La cadencia no depende de los FPS. Marcadores de impacto: azul = escudo, blanco = vida, rojo = cabeza, X grande = baja. Chispas, marcas en la pared (32), casquillos y fogonazo sin luces nuevas (emisivo + glow).
HUD en rejilla fija: arriba centro marcador y tiempo · arriba izquierda escudo (barra segmentada) y vida · arriba derecha feed de bajas (máx. 4) · radar (abajo izquierda en escritorio; bajo las barras en móvil) · abajo derecha arma, munición, secundaria y granadas · centro retícula y avisos.

### Bots (IA)

Patrullan por un grafo de navegación (A*) que se valida contra la geometría al empezar (rampas, puente, bases, plataformas de salto), persiguen el último punto visto, buscan cobertura con el escudo < 30 %, esquivan y saltan, recogen armas mejores del suelo, lanzan granadas y reaccionan con retraso humano (0,25–0,5 s según dificultad). En partidas de red el anfitrión puede activar de 0 a 6 bots.

### Armas

Fusil de pulsos y Pistola Magna (iniciales) · Subfusil Enjambre · Carabina Ráfaga (ráfagas de 3) · Escopeta de dispersión · Rifle de riel (se carga antes de disparar, mira x4) · Lanzador Nova (proyectil explosivo, sirve para saltar) · Proyector de arco (haz corto que se calienta, sin munición).

Hay 15 puntos de aparición con un anillo de color y el nombre flotando (reaparecen a los 30 s). Al recoger un arma distinta, **la tuya cae al suelo** (30 s). Si ya llevas esa arma, al pasar por encima rellenas la reserva. Al morir sueltas tu arma.

## Estructura

```
client/            Vite (salida: client/dist)
  src/engine/      motor gráfico, sin nada del juego: Engine, Renderer, Input, Physics, Audio,
                   Textures, Geometry, Net (transportes LAN / PeerJS / Node), Lobby (REST), UI, Storage
  src/game/        el juego: Game, weapons, soldier, viewmodel, map, pickups, bots, rules, hud,
                   menu, customize, fx
server/            Node.js >= 20: Express + PeerServer propio + API de salas (opcional, escritorio y pruebas; node:test)
plugins/lan/       plugin Capacitor propio (Java): partida por Wi-Fi sin servidor; test en plugins/lan/test
capacitor.config.json   empaquetado Android
.github/workflows/apk.yml   CI: genera el APK y lo publica como Release "prueba-N"
tools/smoke.mjs    prueba de humo con puppeteer-core (un navegador en práctica, dos en multijugador)
```

## Arrancar en el ordenador

```bash
npm install
npm run build      # compila el cliente en client/dist
npm start          # servidor en el puerto 9000 (PORT=xxxx para cambiarlo)
```

La consola mostrará algo como `Abre http://192.168.1.20:9000 en los móviles`. Para desarrollar con recarga automática: `npm run dev` (cliente en el puerto 5173).

### Pruebas

```bash
npm test                 # pruebas del servidor (node:test)
npm run test:lan         # núcleo Java del plugin LAN (javac): anfitrión + 2 clientes en 127.0.0.1, UDP, mensajes grandes
node tools/smoke.mjs     # humo en Chrome (necesita npm run build y /usr/bin/google-chrome); capturas en /tmp/av3shots
                         # el flujo Wi-Fi se prueba con un plugin Lan simulado (tools/fake-lan.mjs) que enruta entre dos navegadores
```

## Jugar por Wi-Fi con los móviles (sin ordenador ni servidor)

Con el **APK**, un teléfono hace de anfitrión y los demás lo encuentran solos:

1. **Todos conectados a la misma Wi-Fi.**
2. El anfitrión abre MULTIJUGADOR → **CREAR PARTIDA (soy el anfitrión)**: nombre, máximo de jugadores (2–8), límite de bajas y **bots en la sala** (0–6). Aparece la sala de espera con la lista de jugadores y **su IP**.
3. Los demás abren MULTIJUGADOR → **BUSCAR PARTIDAS EN MI WI-FI**. La lista se actualiza sola; se pulsa la partida (**UNIRSE**).
4. El anfitrión pulsa **EMPEZAR** (también se puede entrar con la partida en curso).

Si el anfitrión sale, la partida termina para todos con un aviso («Partida terminada»). No hay migración de anfitrión.

**Punto de acceso (hotspot) del móvil anfitrión**: también funciona; los demás se conectan a la Wi-Fi que crea ese móvil. En Android la IP del anfitrión suele ser `192.168.43.1` (o parecida; la sala de espera muestra la real y otras direcciones). En algunos móviles el *broadcast* no atraviesa el hotspot o el router (aislamiento de clientes): si **BUSCAR** no muestra nada, usa **UNIRSE POR IP** y escribe la IP que ve el anfitrión en su sala de espera.

Otras formas de jugar (menú MULTIJUGADOR): **Unirse por IP**, y **Jugar por internet (código)**: el anfitrión crea una partida con código de 5 letras (PeerJS en la nube) y los demás lo escriben; funciona en cualquier red.

### Cómo funciona (red)

- **Plugin Capacitor propio `plugins/lan`** (Java, sin librerías externas; `npm` lo enlaza con `"arena-vector-lan": "file:plugins/lan"` y `npx cap sync android` lo registra solo).
  - Núcleo Java puro, sin Android, en `plugins/lan/android/src/main/java/com/inesselene/arenavector/lan/core/`: `LanHostCore` (servidor TCP **27961**, `TCP_NODELAY`, mensajes JSON de una línea, máx. 64 KB, hasta 7 clientes), `LanClientCore`, `LanDiscoveryCore` y `LanBeaconSender` (baliza UDP **27962** cada 1 s: `{game:"arenavector",v:1,name,players,max,port}` a 255.255.255.255 y a la difusión de cada interfaz).
  - Envoltorio `LanPlugin.java` (Capacitor 8): `startHost({name,max})`, `stopHost()`, `startDiscovery()`, `stopDiscovery()`, `connect({host,port})`, `disconnect()`, `send({data,to?})` (`to`: un id, una lista o nada = todos), `kick({id})`; eventos `message {from,data}`, `peerJoin {id}`, `peerLeave {id}`, `room {ip,name,players,max,port}`, `status {state,message}`. Adquiere un `MulticastLock` mientras se busca. Permisos (se fusionan en el manifiesto): `INTERNET`, `ACCESS_WIFI_STATE`, `ACCESS_NETWORK_STATE`, `CHANGE_WIFI_MULTICAST_STATE`.
- **`client/src/engine/Net.js`**: transportes intercambiables con la misma interfaz: `LanTransport` (plugin; por defecto en el APK), `PeerTransport` (PeerJS en la nube) y `WsTransport` (opcional, servidor Node propio, ver abajo). El juego (anfitrión autoritativo, estrella) no cambia.
- **Servidor Node (opcional)**: el servidor de `server/` con su PeerServer y la lista REST de salas sigue disponible solo para escritorio y pruebas: MULTIJUGADOR → *SERVIDOR NODE (avanzado)*. Ya no hace falta para jugar.

## Personalizar

MENÚ → PERSONALIZAR: color primario y secundario, color del visor, casco (Halcón, Bastión, Espectro), hombreras (Estándar, Pesadas, Ligeras), mochila (Celdas, Antena) y emblema (6). Arrastra sobre el soldado para girarlo. Se guarda en el dispositivo y lo ven los demás jugadores.

## Ajustes y rendimiento

Calidad **Bajo** (por defecto en táctil), **Medio** y **Alto**: cambian escala de render, sombras (estáticas en Bajo + sombra de mancha), brillo, tamaño de texturas y relieve. También: sensibilidad, invertir Y, FOV, volumen, ayuda de puntería y FPS. Cambiar la calidad reinicia la página.

## Generar el APK (GitHub Actions)

El APK **solo se compila en CI** (no hace falta Android Studio). Sube el proyecto a GitHub y, en cada push a `main` (o a mano desde *Actions → APK → Run workflow*), el workflow:

1. `npm ci`, `npm test`, `npm run test:lan` y `npm run build`;
2. `npx cap add android` + `npx cap sync android` (registra el plugin `plugins/lan`);
3. `./gradlew assembleDebug` (Java 21 Temurin; el SDK de Android ya viene en `ubuntu-latest`);
4. crea la **Release `prueba-N`** con el archivo `ArenaVector.apk`.

Descarga el APK desde *Releases* en el móvil y permite instalar apps de origen desconocido.

## Licencias y créditos

Babylon.js (Apache-2.0), PeerJS (MIT), Express, Vite y Capacitor. Diseño, arte procedural y sonidos sintetizados originales del proyecto.
