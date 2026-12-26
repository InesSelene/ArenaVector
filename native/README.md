# Arena Vector nativo

Motor propio en C++20 para Android de gama baja (2 GB de RAM, armeabi-v7a **y** arm64-v8a). La versión web es el banco de pruebas de diseño; los datos (armas, mapas) se exportan a `data/` (ver `data/README.md`) y este motor los consume.

## Estructura

- `engine/`: independiente de la plataforma. Render GLES 3.0 / GL 3.3 core, matemáticas, carga de glTF (cgltf) y JSON (nlohmann), colisión contra triángulos con rejilla, controlador en primera persona, entrada abstracta.
- `game/`: carga `weapons.json` y el mapa (por defecto Kepler), aparece en `SPAWNS[0]`, caminar/mirar/saltar, mira central.
- `platform/pc/`: SDL2 (ventana, teclado y ratón, `--shot`).
- `platform/android/`: NativeActivity (EGL GLES3, táctil: joystick izquierdo, arrastrar a la derecha para mirar, botón de salto; ciclo de vida pausa/reanudar/ventana destruida).
- `net/`: red Wi-Fi (sockets POSIX, protocolo de `plugins/lan`).
- `tests/`: pruebas (ctest).

Calidad: Baja/Media/Alta/Ultra = escala de render 0.65/0.8/1.0/1.0 (FBO reducido + blit). Android arranca en Baja; en PC F1/F2/F3 o `--quality`.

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
- Arma en pantalla: desde N5 usa los `.glb` de `data/weapons/` (ver «N5 modelos»); los modelos procedurales de `game/viewmodel.cpp` quedan como reserva si falta un glb.
- Recogida de armas en los puntos `PICKS` (E en PC, RECOGER en Android) y HUD (`game/hud.*`): munición, retícula, calor/carga, marcador de impacto.
- Android: joystick a la izquierda; FUEGO (arrastrar sobre él también mira), MIRA (alterna), RECARGA, CAMBIO, RECOGER y SALTO a la derecha.
- PC: clic izq. disparar, der. apuntar, R recargar, Q/rueda cambiar, E recoger. Pruebas de captura: `--weapon rifle --fire 30 --ads --reload N --touch`.

## Hecho (N3: aspecto, clima y bots)

**Aspecto** (`engine/renderer.*`): `data/maps/<id>.json` lleva una tabla `mats` (color base, emisivo, alfa, textura, repeticion UV, pulso de lava) y `data/textures/*.png` las 7 texturas procedurales de la web a 256 px (stb_image, mipmaps al cargar). Shader con hemisferica + sol + niebla del `ENV`, emisivo sin luz, vidrio con alfa, cielo equirectangular (`<id>_sky.png`) y una sombra direccional estatica (Baja: sin sombras; Media: 1024 con 1 muestra; Alta: 2048 con 4 muestras; se dibuja una sola vez; los objetos dinamicos reciben sombra pero no la proyectan).

**Dia/noche y clima** (`game/ambience.*`, `game/weather.*`): port de `client/src/game/maps/ambience.js`. Ciclo de 300 s, tramos de clima de 70 s con transiciones de 8 s, clima aleatorio por mapa con los pesos de la web (lluvia, nieve, ceniza, niebla), sin opciones de usuario. Vision nocturna automatica con histeresis cuando oscurece (velo verde y vineta, "VISION NOCTURNA"). Particulas sin estado (posicion = f(tiempo, camara)), un solo VBO dinamico: 140/260/420 por calidad. En PC: `--time 0..1` (0 mediodia, 0.5 medianoche) y `--weather rain|snow|ash|fog|clear`.

**Bots** (`game/nav.*`, `game/game_bots.cpp`, `game/bots.h`): port de `nav.js` (grafo de `navNodes` + armas, aristas validadas con rayos, pads y LINKS, A* con buferes reservados) y de `bots.js` con la dificultad "Veterano" fija (sin selector): patrulla, persecucion, combate y cobertura, reaccion, imprecision, flanqueo, recogida de armas, reserva infinita como en la web. Granadas: ver N5. Todos contra todos: 5 bots por defecto (`--bots N`, maximo 7), marcador de bajas, reaparicion; `--dummies` vuelve a los munecos inmoviles (pruebas). Soldados procedurales con el color del equipo.

**Vida y escudo** (`game/rules.h`, port de `rules.js`): escudo 100 + vida 100, regeneracion tras 4 s sin dano (escudo +40/s y luego vida +12/s), autodano al 50 %, reaparicion a los 3,5 s. HUD con barras, vineta roja, indicador de direccion del dano, pantalla "ELIMINADO", marcador y registro de bajas.

**Pruebas** (`ctest`): `datos_y_colision`, `armas_y_disparo`, `bots_y_reglas` (regeneracion de escudo, camino A* entre todos los pares de spawns de los 4 mapas, simulacion en la que un bot mata al jugador quieto). Capturas: `--shot out.png --frames N --map id --time T --weather W --bots N [--lookbot]` (`--lookbot` coloca la camara delante de un bot).

Herramienta de referencia web: `NODE_PATH=/opt/node22/lib/node_modules node tools/web-shot.mjs out.png mapa x,y,z yawGrados pitchGrados [fase semilla t]` saca la misma vista con el motor web para comparar.

## Hecho (N5: bots letales, granadas y modelos)

**Bots tryhard** (`game/bots.h`, `BotDiff`): entre Veterano y Leyenda de la web (reaccion 0,13-0,2 s, dispersion x0,22, giro 12, dano x1,2, 35 % a la cabeza). Prueba `bots_y_reglas`: un bot mata a un jugador quieto a 22-28 m en menos de 8 s en los 4 mapas (media 3-6 s). `botSafe` mira 3 rayos al suelo (evita lava).

**Granadas** (`game/game_grenade.cpp`): port de grenade.js: mecha 1,8 s, gravedad 19, lanzamiento `dir*17 + (0,3.5,0)`, radio 6, dano `115*(1-d/6)+10` con linea de vision. PC: G; Android: boton GRANADA. 2 por vida; los bots tambien las lanzan (9-26 m, enfriamiento 14-22 s).

**N5 modelos** (`engine/model.*`, `game/soldier_rig.*`, `engine/renderer.*` `createModel/cloneModel/drawModel`): armas y soldado vienen de `data/weapons/<k>.glb` y `data/soldier.glb` (`npm run export:data`). Los datos se mantienen en el sistema izquierdo de Babylon y se dibujan con una matriz que ya incluye el espejo en z (se invierte el sentido de los triangulos al cargar). Un solo programa (`kModVS` + `kObjFS`) con piel rigida de 16 huesos (`uBones[16]`), paleta de 8 colores por ranura de material (`uPal`) y tinte de golpe. Cada bot es 1 dibujo (soldado, IBO propio con casco/pecho/hombreras/rodilleras/mochila segun su indice, VBO compartido) + 1 dibujo del arma que lleva; LOD 0 (pocos triangulos) en calidad Baja, LOD 1 en el resto. La animacion (andar, apuntar, recargar, caer al morir, IK de brazos `solveArm`) es un port de `soldier.js`/`soldierModel.js` sin asignaciones por fotograma. Arma en pantalla con los mismos desplazamientos que `viewmodel.js` (SC 0,52; ADS lleva `optic_eye` al centro), cargador y cerrojo animados en la recarga, manos de guante, ocular del ACOG (`ringPx` en el HUD) y telescopio del riel. Prueba `modelos_glb`.

**N5 partida y menus** (`game/menu.cpp`, `game/settings.*`): `Game::Screen` (Playing, Menu, Maps, Settings, Paused, Results). La partida termina al llegar a 15 bajas (`kKillLimit`, rules.js): pantalla de resultados con tabla ordenada, REVANCHA y MENU. Menu: JUGAR, MAPA (4 mapas + ALEATORIO) y AJUSTES (calidad Baja/Media/Alta, sensibilidad, limite FPS 30/60/MAX); botones grandes con la fuente y los cuadrados del HUD; en menus la simulacion esta parada y la camara gira despacio. Los ajustes se guardan en `ajustes.txt` (`SDL_GetPrefPath` en PC, `internalDataPath` en Android; por defecto Android = Baja). Atras/Esc: pausa, vuelve de un submenu o, en el menu principal, sale. En Android el boton atras llega por `AKEYCODE_BACK` y la app pasa a pausa al ir a segundo plano; el limite de FPS se aplica con `eglSwapInterval` (30 = 2). Entrada de menus: `InputState::uiTap/uiX/uiY/backPress`.
Capturas PC nuevas: `--menu --maps --settings --pause --results`, `--play` (salta el menu), `--grenade F`, `--lineup` (bots en fila). PC interactivo arranca en el menu.

## Hecho (N5b: iconos táctiles)

`tools/export/icons.mjs` rasteriza `client/public/icons/*.svg` (Chromium del exportador, sin dependencias nuevas) en `data/ui/icons.png` (atlas 512x384, celdas de 128) + `data/ui/icons.json` (UV por icono); `npm run export:data` lo regenera y también se puede lanzar suelto (`NODE_PATH=... node tools/export/icons.mjs`). El HUD dibuja cuadros con textura (`Renderer::hudSprite`, mismo programa y lote que los cuadrados lisos: u < 0 = sin textura). Botones táctiles (`game/touch_layout.cpp`, disposición copiada de `#tcl` de style.css: FUEGO grande abajo a la derecha y el resto en arco; escala = alto/400): FUEGO, SALTO, RECARGA, MIRA (interruptor), ARMA, GRANADA, GOLPE (cuchillo: 50 de daño a 2,4 m, 0,55 s), AGACHAR (interruptor: cámara -0,55 m, -45 % de velocidad, sin salto), RECOGER (solo cerca de un arma) y PAUSA arriba a la derecha; aspecto neón (disco azul, aro cian, icono blanco). Márgenes seguros: `InputState::insets`; en Android se leen por JNI (`getRootWindowInsets().getDisplayCutout()`, API 28+) y se pide `layoutInDisplayCutoutMode = SHORT_EDGES`; si no hay datos, margen del 3 % a los lados. El joystick flotante nace en el 42 % izquierdo con un círculo de ayuda. PC: `--touch [--insets l,t,r,b]`, teclas V (golpe) y C/Ctrl (agacharse).

## Hecho (N5c: personalización y armero)

`npm run export:data` escribe también `data/customize.json` (paletas de color y visor, nombres de casco/pecho/hombros/rodillas/mochila/emblema/acabado y atuendo por defecto, de `soldier.js`) y `data/attachments.json` (CATALOG, ALLOWED, DEFAULTS y modificadores de `attachments.js`, datos planos). Las piezas de armadura ya viajan como nodos con nombre en `soldier.glb` (`helmet0-4`, `chest0-3`, `shoulderR/L0-3`, `knee0-2`, `pack0-2`).
- `game/loadout.*`: `Loadout` (colores 0xRRGGBB + índices), JSON idéntico al `lo` del protocolo LAN, saneado como `sanitizeLoadout`, `randomLoadout` (cada bot sale con su atuendo aleatorio). `Game::fillPal` mapea primario/secundario/visor/emblema a la paleta del soldado; cada soldado (bots, jugadores de red y vista previa) tiene su IBO según su atuendo (`rebuildBotModels` solo reconstruye lo que cambia).
- `game/attachments.*`: port de `applyAttachments`/`statBars`. El jugador usa `playerWeapons()` (copia de `weapons()` con sus accesorios, actualizada en el sitio para no invalidar punteros); los bots usan las armas de fábrica. Efectos nativos: daño, alcance, dispersión, retroceso, cadencia, cargador, recarga, velocidad de apuntado (`adsK`), movilidad (`moveK`, y apuntar -25 %), zoom/telescopio (`scope` oculta el modelo y dibuja el ocular), silenciador/sin fogonazo.
- Menú: JUGAR, **PERSONALIZAR**, **ARMERO**, MULTIJUGADOR, AJUSTES, MAPA. PERSONALIZAR: soldado que gira en el centro, categorías a la izquierda (casco, pecho, hombro izq./der., rodillas, mochila, emblema, colores), opciones o muestras de color a la derecha, ALEATORIO / RESTABLECER / LISTO. ARMERO: lista de armas, el arma gira en el centro, ranuras y opciones a la derecha y barras de estadísticas (verde sube, rojo baja respecto a fábrica). Todo se guarda en `ajustes.txt` (`lo=` y `arm=` en JSON). Capturas: `--custom CAT` y `--armory ARMA RANURA`. Prueba: `personalizacion_armero`.
- Límites conocidos: el emblema se elige y se guarda (y viaja por la red) pero no se pinta en el modelo; el acabado (mate/satinado/metálico) tampoco cambia el sombreado; los accesorios afectan a las estadísticas y a la mira (zoom/telescopio) pero el modelo 3D del arma sigue siendo el de fábrica (no hay piezas de accesorio sueltas en los `.glb`).

## Hecho (N5d: multijugador por Wi-Fi)

`net/lan.*` (biblioteca `arena_net`, sockets POSIX no bloqueantes, sin hilos: todo avanza con `poll()` desde `Game::update`) habla el protocolo de `plugins/lan`: TCP 27961 con mensajes JSON de una línea (máx. 64 KB, hasta 12 clientes, `TCP_NODELAY`, `MSG_NOSIGNAL`) y baliza UDP 27962 cada segundo (`{"game":"arenavector","v":1,"name","players","max","port"}`) a 255.255.255.255 y a la difusión de cada interfaz. `LanHost` (acepta, lee, envía, baliza), `LanClient` (conexión no bloqueante con 6 s de espera) y `LanDiscovery` (lista de salas vistas en los últimos 3,5 s).

`game/game_net.cpp` es la capa de juego, con los mismos mensajes que `Game.js`: `hello`/`welcome`/`full`/`join`/`leave`/`begin`, `st` (20 Hz: posición en coordenadas de Babylon, yaw/cabeceo con el signo de la web, `a` aire, `c` agachado, `w` arma), `ps` (10 Hz: vida, escudo, muerto, bajas, muertes, tiempo), `shot`/`fx` (trazadoras), `kill`, `spawn`, `end` (15 bajas o 600 s), `reset` (a los 8 s), `dmg`, `gr`, `proj`, `loadout`, `fall`. El anfitrión (id `h`) es la autoridad: simula sus bots (`bot0`...), valida los impactos que declara cada cliente (tope `dmg*head*pellets*1,2`, x1,35 por accesorios; golpe 50 y a menos de 4,5 m), lleva vida/escudo/bajas/reaparición y reparte el estado. Los clientes (`p1`, `p2`...) predicen su propio movimiento y disparo y no aplican daño: los demás combatientes son entradas de `bots_` con `remote = true` (sin IA; posición suavizada hacia lo recibido, 14/s, como la web). Hasta 8 combatientes entre jugadores y bots. Menú **MULTIJUGADOR** (`game/menu_net.cpp`): CREAR PARTIDA (sala con IP y puerto, bots +/-, EMPEZAR), BUSCAR EN MI WI-FI (lista por baliza) y UNIRSE POR IP (teclado numérico en pantalla, recuerda la última IP). Durante la partida la pausa y los resultados no paran la simulación; tras los resultados la ronda siguiente empieza sola. PC: `--host N [--autobegin]`, `--join IP[:puerto]`, `--multi 0|1|3|4 [--ip texto]`, `--net-wait MS`.

Android: permisos `INTERNET`, `ACCESS_WIFI_STATE` y `CHANGE_WIFI_MULTICAST_STATE` en el manifiesto; mientras se buscan salas se mantiene un `WifiManager.MulticastLock` (JNI, `multicastLock` en `platform/android/main.cpp`, enganchado con `Game::setMulticastHook`). Prueba `red_lan`: sockets (hello/welcome, baliza y descubrimiento, línea de más de 64 KB) y dos `Game` en el mismo proceso por 127.0.0.1 (unión, bot del anfitrión visible en el cliente, posiciones sincronizadas en los dos sentidos, baja por disparo del cliente validada por el anfitrión, `ps`, reaparición con `spawn` y salida del cliente). También probado con dos procesos `arena_pc` (`--host 2 --autobegin` y `--join 127.0.0.1`).

Límites conocidos: no se sincronizan las armas del suelo (`pk`/`drop`/`pick`/`got`: cada jugador recoge las suyas y en red no se sueltan armas al morir), ni el ambiente (`amb`), ni `boom`/`reload`/`ads` (el cliente simula cohetes y granadas para verlos, pero solo el anfitrión reparte daño). No se ha probado con el APK web real (el formato de los mensajes sale de leer `plugins/lan` y `Game.js`); el bloqueo multicast y el reloj de Android solo están comprobados con cabeceras de pega.

## Hecho (N6: aspecto igual a la web)

- **Texto**: Chakra Petch (OFL, `tools/fonts/`) horneada en un atlas SDF (`data/ui/fonts.png/json`, 5 estilos, acentos del español, kerning) con `tools/fontbake` (`cmake --build build-native --target fontbake`). El HUD lo dibuja con `fwidth` y espaciado de letras como el CSS.
- **Kit de interfaz** `engine/ui.h/.cpp` (`av::ui`): texto, paneles redondeados/cortados, degradados, bordes, resplandores, discos, anillos, iconos y recorte, todo en el lote único del HUD; colores de `style.css`/`armory.css`.
- **HUD** (`game/hud.cpp`): panel de arma, radar con enemigos, escudo+salud, tiempo/marcador, botones y joystick con chevrones; medidas del DOM de `hud.js` con `s = alto/400`.
- **Armero**: taller de `armoryScene.js` exportado a `data/ui/workshop.glb` (8 materiales; colores fijados en `menu_custom.cpp`), siluetas `w_<arma>` en `icons.png`, estadísticas con deltas y descripciones de `attachments.json`.
- **Menús** (principal, mapa, ajustes, pausa, resultados, multijugador, personalizar) con filas, pestañas y cajas como `menu.js`/`customize.js`.
- `NODE_PATH=/opt/node22/lib/node_modules npm run export:data` regenera iconos, siluetas y taller. Comparativas web/nativo: `python3 tools/sidebyside.py web.png nativo.png salida.png`; referencias web con `tools/webref.mjs`.
- Peso añadido a los assets: fuentes ~415 KB, taller ~500 KB, iconos +16 KB (el APK los comprime).

## Hecho (N7: calidad de imagen y menu como la web)

- **Imagen** (`engine/renderer.*`): MSAA 4x en Media/Alta (FBO multimuestra + `glBlitFramebuffer`, si el equipo no lo admite se reintenta sin el); resplandor de emisivos en Alta (paso de brillo a 1/4, desenfoque separable de 9 toques, suma aditiva; el cielo se excluye con alfa 0); especular del sol por material (`spec` de `mats`, potencia 48); sombra dinamica de soldados en Alta (mapa de profundidad de 1024 con los modelos del fotograma anterior); anisotropico 4x/8x; texto SDF con supermuestreo de 4 toques cuando la letra es pequena. La web no aplica mapeo de tonos ni gamma, el nativo tampoco.
- **Menu**: camara y escena de `camFor('main')` (`Game::menuCamera`), soldado en `ENV.showcase` (`MapData::showcase`), velo e indicaciones de `#ui::before`, texto vertical (`ui::textUp`), fundido/deslizamiento de pantalla (`ui::setAlpha/setOffset`) y barra de seleccion animada. Personalizar usa la misma camara con las vistas de `customize.js`.
- Referencias web: `tools/webref2.mjs` (Playwright + Vite). Comparativas y diferencias: ver `igual2/diferencias.md` en la carpeta de salida.

## Hecho (N8, parte 1: huecos visuales)

- **Texturas y relieve**: `data/textures/*.png` ahora son de 512 px (como Medio/Alto de la web; +~100 KB en el APK, los PNG comprimen bien). Media/Alta las usan tal cual y generan el mapa de normales al cargar con el algoritmo de `Textures.js` (luminancia envolvente + diferencias centrales, intensidades por textura), así que los mapas de relieve no pesan nada en el APK. Baja reduce a 256 al cargar y no tiene relieve. El shader del mapa calcula el marco tangente por derivadas (nivel 0,7 como Babylon) y recalcula hemisférica, sol y especular con la normal perturbada. Cambiar la calidad en caliente recarga las texturas.
- **Sombras**: el mapa de sombras dinámico (soldados) se repinta cada 2 fotogramas en Alta y cada 3 en Media (`shadowEvery` de la web); los intermedios reutilizan el anterior. Media también tiene sombra de soldados (1024). Los soldados reciben sombra del mapa y de los demás (y la propia). El mapa estático (el sol y la geometría no se mueven) se dibuja una sola vez: repintarlo cada 2-3 fotogramas no cambiaría nada y costaría mucho en gama baja.
- **Resplandor** también en Media (a 1/8 de resolución y un solo desenfoque; Alta a 1/4 y dos). Baja no lo lleva.
- **Menú y Personalizar** usan el ambiente real (ciclo día/noche, clima y partículas, visión nocturna verde de noche), el mismo `amb_` que la partida, en vez de un día despejado fijo.

## Hecho (N8, parte 2: Armero y Personalizar como la web)

- **Armero** con la navegación de `armory.js`: barra superior (ATRÁS / EQUIPAMIENTO / EQUIPAR COMO PRINCIPAL|SECUNDARIA), vista de inicio con tres tarjetas (PRINCIPAL, SECUNDARIA, GRANADA; chips de accesorios, CAMBIAR y PERSONALIZAR), vista de elección de arma (rejilla con barras) y la mesa de trabajo (lista, arma, tarjeta). Atrás vuelve de la mesa/elección al inicio y del inicio al menú. Las armas elegidas se guardan (`wp=`/`ws=` en `ajustes.txt`) y son las que lleva el jugador al empezar (intercambio si la elegida ya estaba en la otra ranura, como `setSlot`). Capturas: `--armory home|pick|ARMA`.
- **Personalizar**: las pestañas van en una sola fila con desplazamiento automático a la elegida.
- Pendiente: variante de escritorio (>520 px de alto) de estos menús y del HUD, y el arrastre con el dedo de las pestañas.

## Hecho (N8, parte 3: Wi-Fi, huecos cerrados)

Mismos mensajes que `Game.js`: `pk {i,on}` (armas del mapa), `drop {id,w,a,r,p}` / `dropgone {id}` (soltadas; el anfitrión las crea al morir alguien o al cambiar arma y las difunde), `pick {kind,id,cw}` (cliente -> anfitrión, que valida a menos de 3,5 m, suelta el arma cambiada a 2,4 m y responde `got {w,a,r}`), `boom {id,p,r}` (explosión de cohete: el cliente ya no explota los suyos, solo pinta el `boom`), `reload {id,d}` y `ads {id,v}` (se ven en el soldado remoto), y el ambiente (`amb: {p,s,t}` en el `welcome`, más un mensaje `amb {p,s,t0}` al empezar porque el anfitrión nativo reinicia el reloj). El `welcome` lleva ahora el estado de `pk` y `drops`. Granadas (`gr`) ya iban. Prueba `red_lan` ampliada: ambiente, recogida con `got`/`pk`/`drop`, `reload` y `ads`. Sin probar en test: `boom` (solo el camino de código) y el ambiente contra un anfitrión web real.

## Hecho (N8, parte 4: Internet nativo↔nativo)

Menú MULTIJUGADOR > **POR INTERNET**: **CREAR SALA** (muestra un código de 6 dígitos; la sala sigue siendo también visible por Wi-Fi) y **UNIRSE CON CODIGO** (teclado numérico). Código en `net/inet.{h,cpp}`, sin hilos (todo avanza con `poll()`), probado en `tests/test_inet.cpp` (ctest `red_internet`).

- **Señalización**: cliente MQTT 3.1.1 mínimo (QoS 0) por TCP 1883 contra `broker.emqx.io` y, si falla, `broker.hivemq.com` (reserva por orden, 4-5 s por broker). Temas `arenavector/v1/room/<código>/in` (el anfitrión escucha; el cliente publica `{"t":"join","cid","ep"}`) y `.../out/<cid>` (el anfitrión responde `{"t":"ok","ep"}`).
- **NAT**: cada par abre su socket UDP, pregunta su dirección pública a STUN (`stun.l.google.com:19302`, Binding con XOR-MAPPED-ADDRESS) y ambos se envían sondas a la dirección del otro (hole punching).
- **Transporte**: flujo fiable y ordenado sobre el UDP (paquetes `P/D/A/F`, segmentos de 1000 B, ventana de 64, confirmación con mapa de recibidos y reenvío de lo que falta en cuanto se nota; el plazo se ajusta a la ida y vuelta medida, `F` al cerrar). Un puente por 127.0.0.1 enlaza ese flujo con el `LanHost` del anfitrión (una conexión por par) y con un puerto local al que se conecta el `LanClient` del cliente: el juego usa el mismo protocolo JSON de siempre sin cambios.
- **Pruebas**: `AV_MQTT="host:puerto,..."` y `AV_STUN="host:puerto"` sustituyen a los servidores públicos. El test levanta un broker MQTT falso y un STUN falso en 127.0.0.1 (el primer broker de la lista está cerrado para probar la reserva), crea sala, une un cliente, intercambia hello/welcome y 20 mensajes de 30 KB en orden por el puente y comprueba la baja. El contenedor bloquea el STUN/MQTT públicos, así que **no se ha probado contra los servidores reales ni con NAT reales**.
- **Fuera de alcance**: relé (TURN o servidor propio). Si el NAT es simétrico en alguno de los lados (muchas redes móviles 4G/5G con CGNAT) no hay conexión y se muestra el error. Otros límites: DNS bloqueante al empezar, dos salas con el mismo código aleatorio en el mismo broker se mezclarían (1 entre un millón), el broker público ve el código y las direcciones IP:puerto, y el tráfico del juego va sin cifrar.

## Hecho (N9: sonido, accesorios visibles y emblema)

- **Audio** (`engine/audio.h/.cpp`, port de `client/src/engine/Audio.js`): mezclador propio en float a 48 kHz estéreo con 32 voces (máx. 3 por muestra), cola de órdenes con mutex corto entre el juego y el hilo de audio (sin reservas en el callback), los 20 MP3 de `data/sfx/` decodificados al cargar con minimp3 (`third_party/minimp3`, CC0) y remuestreados, síntesis idéntica a la web (`tone`, `noise` con biquad RBJ, `punch`, eco compartido 0,13 s / 0,32, pasa-bajos maestro que cierra `ring(k)`, compresor y limitador final). `play(kind, vol, perfil)` cubre todos los sonidos de la web (disparo por arma con `snd` de `weapons.json`, boom, impactos, kill, recarga por etapas, UI...). Backends: PC con `SDL_OpenAudioDevice` (`platform/pc/audio_device.cpp`) y Android con OpenSL ES (`platform/android/audio_device.cpp`, cola de 4 buffers; pausa/reanuda con `APP_CMD_PAUSE/RESUME`). Sin dispositivo (xvfb/CI) queda en modo mudo sin fallar. Prueba `audio`.
- **Sonidos conectados** (`game/game_sound.cpp`): disparo propio, de bots y de jugadores remotos con el volumen por distancia de `volAt()`, impactos en pared/metal (1 de cada 2), golpe/cabeza/kill, daño, cambio de arma, etapas de recarga (cargador, cerrojo, cartucho, bomba, riel, vent del arco), cargador vacío, recogidas, plataforma de salto, granadas (pasador y rebote por velocidad), explosión con volumen por distancia y `ring`, menús (`ui_move/ok/back/tab`) y los eventos de red (disparo, boom, recarga). Ajustes: fila **VOLUMEN** (0-100, por defecto 80, clave `vol` en `ajustes.txt`, se aplica en caliente). `arena_pc --mute` desactiva el audio; con `--shot --wav out.wav` se renderiza el audio de la captura sin dispositivo.
- **Accesorios visibles** (`engine/model.cpp` `loadWeaponAtt` / `composeWeapon`, `Game::wmodelFor`): el generador de armas (desde N9 `tools/weapongen`) escribe `data/weapons/<arma>/att_<ranura>_<id>.glb` + `data/weapons/attachments.json` (piezas ocultas, desplazamiento de `muzzle/grip/fore/charge/optic_eye/mag`, parejas que interactúan); el nativo compone el arma (fábrica menos lo oculto, más las piezas) y la cachea (24 modelos, desalojo). Se dibujan en primera persona (también en ADS: el ojo de la mira se desplaza), en la mesa del Armero (se actualizan al elegir) y en el soldado de Personalizar. Bots y jugadores remotos llevan el arma de fábrica (el protocolo web solo sincroniza la clave del arma, no los accesorios). El aro del ACOG sigue la mira elegida. `arena_pc --att optic=acog,muzzle=supp,...` para capturas. La prueba `modelos_glb` compone TODAS las combinaciones (4689) y comprueba el nº de triángulos contra la web. Formato en `data/README.md`.
- **Emblema**: `tools/export/entry.js` dibuja los 10 emblemas con `drawEmblem` de `soldier.js` y se exportan como `data/ui/emblems.png` + `emblems.json` (atlas 5x2, blanco sobre transparente) y como iconos `emb_0..9` en `data/ui/icons.png`. El plano del emblema del pecho (material E del soldado, UV conservadas en `soldier.glb`) se dibuja con el atlas y el color `ec` (shader de modelos, textura en la unidad 3; `Renderer::setEmblem`). La placa del menú principal y las casillas de Personalizar (más la fila de colores del emblema) usan los iconos. `arena_pc --emblem N --ec RRGGBB` para capturas.

## Hecho (N10: personajes y menú)

- **Animación** (`game/soldier_rig.cpp`, al día con `soldier.js`): agachado (muslos adelante, rodillas flexionadas, cadera baja), golpe con giro del torso hacia el lado contrario al impacto (`Bot::hitSide`, `botHitSide`), caída según el tirador (de frente cae hacia atrás, por la espalda hacia delante, con giro lateral) y sin atravesar paredes: si no cabe hacia ese lado cae hacia el otro y, si tampoco, se desploma de rodillas (`botFall`, también en el cliente al recibir `kill`). Junto a una pared el arma se recoge y se levanta (rayo de 1,3 m cada 0,1 s). Respiración del torso y porte de arma nuevo (`Wp` 0,13/0,37/0,2: la mano izquierda llega al guardamanos sin cruzar el pecho). En el cliente, la bajada de vida en `ps` dispara la reacción al golpe.
- **Aspecto más realista** sin coste de geometría: las normales de cada pieza del soldado se inclinan hacia las esquinas de su caja (`roundSoldierNormals` en `engine/model.cpp`), así las placas se sombrean con los bordes redondeados. El shader de modelos (`kModFS`) ilumina por píxel; la armadura (ranuras 0/1) usa el especular del acabado de Personalizar (Mate 0,18/24, Satinado 0,6/80, Metálico 1/200, como `FIN` de la web; `Game::setSoldierLook`), con borde de luz del cielo (Fresnel) y oclusión suave hacia los pies. Las armas siguen como antes (`resetModelLook`).
- **Personalizar**: la fila de pestañas se arrastra con el dedo o el ratón (inercia al soltar); un toque sin mover elige la pestaña. Nueva entrada `InputState::uiHeld/uiRelease` (PC y Android, el primer dedo en menús se sigue).
- **Tabletas y escritorio**: `uiDesignH` (`engine/ui_scale.h`) escala menús, Personalizar, Armero, sala, HUD y botones táctiles por el ancho cuando la pantalla es más alta que 16:9 (4:3, 16:10, ventanas de PC altas): ya no se monta el perfil sobre el título ni los botones táctiles entre sí. En 16:9 o más ancho no cambia nada.
- Capturas: `--poses` (fila de soldados quietos: reposo, agachado, recarga, golpe, caída atrás, de rodillas) y `--drag x0,y0,x1,y1` (arrastre scriptado en menús). Prueba `modelos_glb` ampliada (agachado y de rodillas).

## Hecho (N11: mapas nativos, varios niveles y 6 vs 6)

- **Kit de mapas** (`engine/mapkit.*`): `data/native/maps/<id>.json` (escrito a mano, **no** lo genera la web) añade a un mapa exportado piezas con o sin colisión (`box`, `cyl`, `wall`, `ramp` con cuña maciza, `stairs` con rampa invisible de colisión), materiales nuevos, luces de punto (`light`, con lámpara emisiva opcional), nodos de navegación, apariciones y armas. Si el fichero trae los campos de un mapa (`ENV`, `SPAWNS`, `PICKS`...) y no existe `maps/<id>.glb`, el mapa entero sale del kit. `data/native/maps.json` lista los mapas 100 % nativos para el menú. Los `.json` se escriben con los generadores de `tools/mapkit/` (`python3 tools/mapkit/zenith.py`, `python3 tools/mapkit/overlays.py`).
- **Ciudadela Cénit** (`zenith`, nuevo, solo nativo): dos bases de tres niveles (suelo, cubierta a 4,5 m con rampas, torre a 8 m con escaleras), plataforma central con el riel, dos puentes altos sobre el campo, pasarelas laterales a 2,5 m y 16 apariciones. Cielo propio (`tools/mapkit/sky_zenith.py`).
- **Capas sobre los mapas web**: Kepler (pasarelas altas a 4 m en los dos laterales con rampas), Fundición (cuatro pasarelas de grúa a 3,4 m con rampa y escalera), Glaciar (anillo alto transitable a 3,55 m sobre los muros, 4 rampas), Jardín (dos puentes de galería a galería a 4,4 m con cruce sobre el estanque). Todos con 16 o más apariciones, más coberturas y luces.
- **Luces de punto** en el mapa, objetos y soldados: 4 huecos fijos (2 en Baja), las más cercanas al ojo con fundido por distancia, intensidad 0,5 de día y 1,7 de noche (`Renderer::setLightScale`), apagadas en el taller del Armero.
- **Bots**: vigilante de atascos largos (`botUnstick`: 4 s sin avanzar 1 m → replanifica y sale andando hacia un nodo libre), deslizamiento en bordes fuera de combate (`botSafe`), nunca se lanzan a la lava al saltar.
- **Pruebas**: `bots_movilidad` (ningún bot pasa 9 s quieto ni más del 4 % del tiempo en ningún mapa), `datos_y_colision` y `bots_y_reglas` recorren todos los mapas del menú (incluido el nativo), exigen 12+ apariciones con 0,9 m libres alrededor y camino entre todas.
- Límite: el APK web no conoce Ciudadela Cénit ni las capas nativas (el anfitrión nativo puede elegirla; con un cliente web, usar los 4 mapas clásicos).

## Hecho (6 contra 6)

Todas las partidas son de dos equipos de 6 (azul y rojo); los bots ocupan los puestos libres. Sustituye al todos contra todos de 15 bajas descrito más arriba.

- **Reglas** (`game/rules.h`): gana el equipo que llega a 75 bajas (`kTeamKillLimit`) o el que va por delante a los 10 minutos; puede haber empate. Sin fuego amigo: balas, cohetes y granadas ignoran a los compañeros (el autodaño sigue igual).
- **Reaparición** (`computeSides`, `spawnPosFor`): cada equipo empieza en una mitad del mapa (los dos puntos de aparición más alejados son las bases). Después se reaparece lejos y fuera de la vista de los enemigos, cerca de compañeros y sin solaparse. Un mapa nuevo solo necesita puntos suficientes a cada lado (6 o más).
- **Red** (`game/game_net.cpp`, `net/lan.*`, `net/inet.cpp`): hasta 12 personas. Quien entra sustituye a un bot de su equipo y quien sale deja un bot; la persona 13 recibe `full`. En la sala se puede cambiar de equipo y elegir cuántos bots hay.
- **Protocolo**: `hello.nv=2`; `tm` (equipo) en `welcome`/`players`/`join`; `ts` (marcador) en `welcome`/`ps`; `end.tw` (equipo ganador); mensaje `team`; y `sn`, que agrupa el estado de todos a 20 Hz (`[nid, x, y, z en cm, yaw, pitch en mrad, flags, arma]`). Un cliente sin `nv` sigue recibiendo `st` sueltos. Al entrar en un anfitrión sin `tm` se juega sin equipos.
- **Interfaz**: marcador azul/rojo, compañeros en el radar y con nombre, tabla por equipos, sala con dos columnas y pantalla de VICTORIA / DERROTA / EMPATE.
- **Rendimiento**: en Media y Alta los soldados a más de 25 m (más lejos al apuntar) usan el modelo de pocos triángulos.
- **Pruebas** (`tests/test_teams.cpp`): `equipos_reglas`, `equipos_red` (sala llena de 12 por 127.0.0.1, relevo de bots y rechazo de la persona 13) y `equipos_partida_<mapa>` (partida entera de bots en cada mapa). `red_internet` conecta 11 pares a la vez con broker y STUN falsos.
- Sin probar: teléfonos reales, NAT reales con 12 personas y mezcla con el APK web.

## Hecho (N12: calidad del multijugador)
- **Movimiento** (`game/interp.h`): `sn` y `st` llevan `ms` (hora del emisor). `NetClock` mide el retraso y su variación y `SnapBuf` dibuja a cada combatiente entre dos estados reales, 0,1 a 0,3 s en el pasado. El anfitrión reenvía a los demás la posición ya suavizada.
- **Conexión**: `ping`/`pong` cada segundo (`hello.nv=3`); ping en el HUD del cliente y en el marcador. Tras 1,5 s sin noticias avisa y a los 10 s cierra (`kSilenceLimit`), en los dos lados; el puesto lo ocupa un bot. El tiempo que esta máquina estuvo parada no cuenta.
- **Reaparición**: `spawn.n` numera las apariciones y `st.sq` la repite; el anfitrión descarta los estados anteriores.
- **Internet** (`Rudp`): los paquetes que llegan desordenados se guardan y `A` lleva un mapa de 64 bits con los recibidos.
- **Ritmo** (`game/game_match.cpp`): cuenta atrás de 3 s (`begin.cd`/`reset.cd`), 1,5 s de protección al reaparecer (se pierde al disparar), asistencias (≥ 40 de daño en 8 s; `kill.as` y columna 7 de `ps`), medallas, quién te eliminó y avisos del marcador.
- **Pruebas**: `red_calidad_suave|perdida|juego|reglas`. Capturas: `arena_pc --play --moment cuenta|baja|muerte|protegido`.

## Hecho (N14: errores y rendimiento)

- **Red**: ningún mensaje roto o malicioso cierra el juego (antes bastaba un paquete mal formado en la Wi-Fi). Los números y textos que llegan se leen siempre con `jnum`/`jint`/`jstr` (`net/lan.h`) y se envían con `jdump`; no usar `value()`/`get<>()` directos con datos de la red. Prueba `red_basura_*`.
- **Internet**: si se cae el servidor de salas la partida en curso sigue y el anfitrión se vuelve a registrar solo; el DNS se resuelve en otro hilo (no congela el juego).
- **Bots**: `botSetGoal` solo se salta el primer nodo del camino si puede ir andando al segundo (`Nav::walkable`). Antes se quedaban empujando la esquina de un pilar en Fundición. Prueba en `bots_movilidad`.
- **Movimiento suave**: la simulación va a 60 pasos por segundo y `Game::render` interpola entre los dos últimos (`savePrev`, `swapInterp`). Cualquier posición nueva que se dibuje y se mueva en `stepFixed` debe añadirse a `Prev`.
- **Dibujo**: el mapa se corta en celdas de 20 m por material y solo se dibujan las que entran en cuadro; igual los modelos (`Renderer::inView`). Un soldado fuera de cuadro pero cercano solo dibuja su sombra. `arena_pc --shot` imprime llamadas y triángulos.
- **Android**: se pide a la pantalla la frecuencia elegida (Android 11+) y un limitador propio la respeta en pantallas de 90/120 Hz; si el audio no puede reabrirse al cambiar de salida (Bluetooth) pasa a OpenSL ES; `ajustes.txt` se guarda de forma atómica.

## Siguientes pasos

- Internet con relé para NAT simétricos (hoy solo hole punching).
- Probar el audio OpenSL ES en un dispositivo Android real (solo validado por sintaxis; no hay NDK local).
- Sincronizar los accesorios por red para que bots y jugadores remotos dibujen los del jugador (requiere ampliar el protocolo web).

## Hecho (N9: armas y miras nativas)

- **Armas propias del nativo** (`tools/weapongen/`, Python + numpy): las 8 armas se diseñan y generan aquí, ya no se exportan desde la web. Estilo realista y uniforme: receptor anodizado, rail con dientes en todas, miras y accesorios montados en el rail con abrazaderas, guardamanos con ranuras y rail inferior, culatas y empuñaduras de polímero, tornillos, ventanas de expulsión, contador de munición y franja de equipo. Siluetas distintas: fusil tipo AR (mira holográfica), carabina de tirador (ACOG, cañón largo), subfusil compacto con carenado ventilado y culata de varillas, pistola de corredera con cortes de agarre, escopeta de bombeo con tubo cargador y portacartuchos, rifle de riel con bobinas emisivas y culata fija, lanzacohetes de tubo con tambor de 3 cohetes y emisor de arco con aletas y depósito de calor. Fábrica 900-4.600 triángulos; `data/weapons` pasa de 5,8 MB a ~2,3 MB. Formato y comandos en `data/README.md`; `preview.py` saca una lámina sin GPU.
- **LOD** `data/weapons/lod/<arma>.glb` (≤ 1.200 triángulos): bots, jugadores remotos y armas del suelo (`Game::wmodelLod`).
- **Miras**: alza con anillo (se ve a través), réflex de ventana abierta, holográfica con capucha, ACOG con tubos abiertos e interior negro y telescopio con anillas y torretas; los cristales tienen una sola cara para no tapar la vista. Retícula propia en el HUD al apuntar (`HudState::optic`): réflex = punto rojo con halo, holográfica = aro de 65 MOA con punto y marcas en el color del arma, ACOG = chevrón con marcas de caída, telescopio = cruz con puntos mil y postes; con alza solo un punto discreto. Aparece con la transición de apuntado y se balancea con el arma.
- **Animaciones** (`weaponPose` en `game/viewmodel.cpp`): recarga propia de cada arma con los mismos tiempos que los sonidos (`kRl` de `game_sound.cpp`): cargador que cae inclinado y entra con golpe de palma, pistola con la corredera bloqueada atrás si se vació y suelta al final, escopeta cartucho a cartucho por la ventana y bombeo, tambor del lanzacohetes que sale y gira, aletas del arco que se abren al ventilar. Al disparar: corredera/cerrojo atrás y la escopeta bombea. Durante la recarga el arma se acerca y gira para enseñar el pozo del cargador.
- Prueba `modelos_glb`: además comprueba el LOD (triángulos, puntos de agarre, piezas). Capturas: `arena_pc --shot ... --weapon W --att optic=...,muzzle=... [--ads] [--fire-from 40 --fire 62 --reload 70]`.

## Hecho (N13: gráficos realistas y fluidos)

Sustituye a lo que dicen los apartados anteriores sobre luz, texturas y cielo del nativo (la web no cambia).

- **Luz horneada** (`engine/lightdata.*`, `data/native/light/<id>.lit|_a.jpg|_b.jpg`): cielo visible con contacto en esquinas, rebote del sol, sol directo y luz de neones/lámparas/lava, más una rejilla de sondas para soldados y armas. Se genera en PC: `arena_bake <mapa>...` (`--fast` para pruebas; unos 5-8 min por mapa sin `--fast`). **Si cambia la geometría o los materiales de un mapa hay que volver a hornearlo**: la prueba `luz_horneada` falla si no corresponde, y el juego usa entonces una luz simple.
- **Shaders** (`engine/shaders.h`): luz lineal, GGX, reflejo del cielo borroso según la rugosidad, normal + rugosidad por textura, tono ACES dentro del propio material (el MSAA promedia colores ya comprimidos y no hace falta búfer HDR) y exposición que se adapta a la noche. `AV_HQ` (Media o más), `AV_PCF` (Alta o más) y `AV_ULTRA` se fijan al compilar: cambiar de calidad recompila cuatro programas. Baja usa 3 lecturas de textura por píxel (color y dos de luz) y tiene sombras del sol horneadas; antes no tenía ninguna.
- **Texturas y cielos** (`data/native/textures|skies`, generados con `tools/texgen/*.py`): `<n>_c.jpg` color, `<n>_n.jpg` normal XY + rugosidad. Las caras planas usan UV en metros del mundo, sin estirar. Follaje con hojas de geometría opaca (`addLeaves`).
- **Ultra** (`Quality::Ultra`): sombras 4096 y 2048 (soldados, cada fotograma), 8 muestras, anisotrópico 16x. En PC, `--quality ultra`.
- **Fluidez**: `Renderer::adaptResolution` baja la resolución de render (hasta el 60 %) cuando el fotograma no llega al objetivo y la recupera después; el HUD va siempre a resolución nativa. MSAA resuelto en la memoria de la GPU (`EXT_multisampled_render_to_texture`) y profundidad descartada. Ya no hay bucle de luces de punto por píxel.
- **Sombra de soldados**: el mapa dinámico sigue a la cámara (60 m) en vez de cubrir todo el mapa.
- **Menú**: el soldado posa en un sitio despejado del mapa (`clearShowcase`). La visión nocturna ya no tiñe la imagen de verde.

## Hecho (HUD cómodo para móvil)

- **Disposición** (`game/touch_layout.*`): ya no copia la web. FUEGO va donde descansa el pulgar derecho, con MIRA, SALTO, AGACHAR, RECARGA, GRANADA y GOLPE en anillo y ARMA/RECOGER en un segundo arco; el joystick en reposo es un aro tenue. Medidas en unidades de diseño (pantalla = 400 de alto).
- **Toques** (`game/touch_input.*`, sin dependencias de Android): gana el botón más cercano, se puede girar la cámara arrastrando desde cualquier botón de combate, el joystick sigue al dedo y no tiene salto en la zona muerta, SALTO pone de pie, y la sensibilidad es proporcional a la pantalla (no a los píxeles). Al morir se sueltan MIRA y AGACHAR.
- **Información** (`game/hud.cpp`): en táctil el radar va en la esquina y el arma en una tarjeta baja a su lado; el aro de RECARGA es el cargador, GRANADA lleva el número y ARMA muestra la silueta y las balas de la otra arma. En PC el panel no cambia.
- **Editor** (`game/menu_touch.cpp`, `Screen::HudEdit`): Ajustes o Pausa > CONTROLES. Posición y tamaño (70-150 %) de cada control, opacidad, FUEGO izquierdo y MIRA tocar/mantener; se guarda en `ajustes.txt` (`hud=`).
- Prueba `controles_tactiles`. Capturas: `--touch`, `--crouch`, `--hudedit N`, `--hudcfg "1;85;1;0"`.
