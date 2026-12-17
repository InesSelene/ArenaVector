# Arena Vector nativo

Motor propio en C++20 para Android de gama baja (2 GB de RAM, armeabi-v7a **y** arm64-v8a). La versión web es el banco de pruebas de diseño; los datos (armas, mapas) se exportan a `data/` (ver `data/README.md`) y este motor los consume.

## Estructura

- `engine/`: independiente de la plataforma. Render GLES 3.0 / GL 3.3 core, matemáticas, carga de glTF (cgltf) y JSON (nlohmann), colisión contra triángulos con rejilla, controlador en primera persona, entrada abstracta.
- `game/`: carga `weapons.json` y el mapa (por defecto Kepler), aparece en `SPAWNS[0]`, caminar/mirar/saltar, mira central.
- `platform/pc/`: SDL2 (ventana, teclado y ratón, `--shot`).
- `platform/android/`: NativeActivity (EGL GLES3, táctil: joystick izquierdo, arrastrar a la derecha para mirar, botón de salto; ciclo de vida pausa/reanudar/ventana destruida).
- `tests/`: prueba de datos (ctest).

Calidad: Baja/Media/Alta = escala de render 0.6/0.8/1.0 (FBO reducido + blit). Android arranca en Baja; en PC F1/F2/F3 o `--quality`.

## Compilar y probar en PC

```
sudo apt install libsdl2-dev cmake g++     # (y xvfb para pruebas sin pantalla)
cmake -S native -B build-native && cmake --build build-native -j
ctest --test-dir build-native
./build-native/arena_pc                      # WASD, ratón, espacio, Esc; F1-F3 calidad
xvfb-run -s "-screen 0 1280x720x24" ./build-native/arena_pc --shot /tmp/k.png --frames 60 [--map glacier] [--quality baja]
```

`--shot` también admite `--pos x,y,z --yaw g --pitch g` (coordenadas de Babylon, como en los `.json`) para cámaras de depuración. Las dependencias (cgltf, nlohmann/json, stb) se descargan con FetchContent con versión fijada.

## APK en CI

`.github/workflows/native.yml`: job `pc` (compila, ctest, captura) y job `android` (NDK, `libarenavector.so` para las dos ABI, APK **sin Gradle**: `aapt2 link` + `zip` + `zipalign` + `apksigner`). Sube `ArenaVectorNativo.apk` como artefacto y, en `main`, publica la release `nativo-N`. Paquete `com.inesselene.arenavector.nativo`: convive con el APK web. Firma: con los secretos `NATIVE_KEYSTORE_BASE64` y `NATIVE_KEYSTORE_PASSWORD` (alias `arenavector`) la clave es fija y se puede actualizar encima; sin ellos se genera una de depuración nueva en cada ejecución.

## Hecho (N0 + esqueleto)

Exportación de datos, render del mapa estático con niebla y luces del `ENV`, colisión y movimiento en primera persona, entrada táctil y de PC, escala de render.

## Hecho (N2 disparo)
- Armas desde `data/weapons.json` (`engine/weapon.*`): auto, semi, ráfaga, carga (riel), haz con calor (arco), proyectil con daño en área (Nova), perdigones (escopeta), recarga, retroceso `RC_PAT`, dispersión, apuntar (zoom `adsZoom`).
- Disparo por rayo contra el mapa (rejilla de aceleración en `collision.cpp`) y muñecos de prueba con vida en los spawns; marcas de impacto, fogonazo y trazadoras (`game/fx.*`).
- Arma en pantalla procedural por arma (`game/viewmodel.*`): se sustituirá por los .glb del hilo de armas.
- Recogida de armas en los puntos `PICKS` (E en PC, RECOGER en Android) y HUD (`game/hud.*`): munición, retícula, calor/carga, marcador de impacto.
- Android: joystick a la izquierda; FUEGO (arrastrar sobre él también mira), MIRA (alterna), RECARGA, CAMBIO, RECOGER y SALTO a la derecha.
- PC: clic izq. disparar, der. apuntar, R recargar, Q/rueda cambiar, E recoger. Pruebas de captura: `--weapon rifle --fire 30 --ads --reload N --touch`.

## Hecho (N3: aspecto, clima y bots)

**Aspecto** (`engine/renderer.*`): `data/maps/<id>.json` lleva una tabla `mats` (color base, emisivo, alfa, textura, repeticion UV, pulso de lava) y `data/textures/*.png` las 7 texturas procedurales de la web a 256 px (stb_image, mipmaps al cargar). Shader con hemisferica + sol + niebla del `ENV`, emisivo sin luz, vidrio con alfa, cielo equirectangular (`<id>_sky.png`) y una sombra direccional estatica (Baja: sin sombras; Media: 1024 con 1 muestra; Alta: 2048 con 4 muestras; se dibuja una sola vez; los objetos dinamicos reciben sombra pero no la proyectan).

**Dia/noche y clima** (`game/ambience.*`, `game/weather.*`): port de `client/src/game/maps/ambience.js`. Ciclo de 300 s, tramos de clima de 70 s con transiciones de 8 s, clima aleatorio por mapa con los pesos de la web (lluvia, nieve, ceniza, niebla), sin opciones de usuario. Vision nocturna automatica con histeresis cuando oscurece (velo verde y vineta, "VISION NOCTURNA"). Particulas sin estado (posicion = f(tiempo, camara)), un solo VBO dinamico: 140/260/420 por calidad. En PC: `--time 0..1` (0 mediodia, 0.5 medianoche) y `--weather rain|snow|ash|fog|clear`.

**Bots** (`game/nav.*`, `game/game_bots.cpp`, `game/bots.h`): port de `nav.js` (grafo de `navNodes` + armas, aristas validadas con rayos, pads y LINKS, A* con buferes reservados) y de `bots.js` con la dificultad "Veterano" fija (sin selector): patrulla, persecucion, combate y cobertura, reaccion, imprecision, flanqueo, recogida de armas, reserva infinita como en la web. No se porto la granada (el nativo no tiene). Todos contra todos: 5 bots por defecto (`--bots N`, maximo 7), marcador de bajas, reaparicion; `--dummies` vuelve a los munecos inmoviles (pruebas). Soldados procedurales con el color del equipo.

**Vida y escudo** (`game/rules.h`, port de `rules.js`): escudo 100 + vida 100, regeneracion tras 4 s sin dano (escudo +40/s y luego vida +12/s), autodano al 50 %, reaparicion a los 3,5 s. HUD con barras, vineta roja, indicador de direccion del dano, pantalla "ELIMINADO", marcador y registro de bajas.

**Pruebas** (`ctest`): `datos_y_colision`, `armas_y_disparo`, `bots_y_reglas` (regeneracion de escudo, camino A* entre todos los pares de spawns de los 4 mapas, simulacion en la que un bot mata al jugador quieto). Capturas: `--shot out.png --frames N --map id --time T --weather W --bots N [--lookbot]` (`--lookbot` coloca la camara delante de un bot).

Herramienta de referencia web: `NODE_PATH=/opt/node22/lib/node_modules node tools/web-shot.mjs out.png mapa x,y,z yawGrados pitchGrados [fase semilla t]` saca la misma vista con el motor web para comparar.

## Siguientes pasos

- Fin de partida por limite de bajas (15 en la web), granadas de los bots, sombras de objetos dinamicos.
- **N4 LAN**: protocolo compatible con `plugins/lan` (TCP 27961, JSON por líneas, baliza UDP 27962) para jugar nativo↔web en la red local.
- **N5 internet nativo↔nativo**: STUN + MQTT para el emparejamiento.
