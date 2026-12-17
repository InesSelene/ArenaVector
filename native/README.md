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

## Siguientes pasos

- **N3 bots**: navegación con `navNodes`, visibilidad por rayos, dificultad.
- **N4 LAN**: protocolo compatible con `plugins/lan` (TCP 27961, JSON por líneas, baliza UDP 27962) para jugar nativo↔web en la red local.
- **N5 internet nativo↔nativo**: STUN + MQTT para el emparejamiento.
