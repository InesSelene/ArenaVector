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
                   Textures, Geometry, Net (PeerJS), Lobby (REST), UI, Storage
  src/game/        el juego: Game, weapons, soldier, viewmodel, map, pickups, bots, rules, hud,
                   menu, customize, fx
server/            Node.js >= 20: Express + PeerServer propio + API de salas (node:test)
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
node tools/smoke.mjs     # humo en Chrome (necesita npm run build y /usr/bin/google-chrome); capturas en /tmp/av3shots
```

## Jugar online por Wi-Fi con los móviles

1. En un ordenador de la casa: `npm run build && npm start`. Anota la IP que imprime (p. ej. `192.168.1.20`).
2. **Sin instalar nada**: en los móviles abre `http://192.168.1.20:9000` en el navegador. El servidor ya está seleccionado.
   **Con el APK**: abre Arena Vector → MULTIJUGADOR → en *Servidor* escribe `192.168.1.20:9000` → *Probar conexión*. Se recuerda para la próxima vez.
3. Una persona pulsa **CREAR SALA** (nombre, jugadores 2–8, límite de bajas); las demás ven la sala en la lista y pulsan sobre ella (o escriben el **código de 5 letras**).
4. En la sala de espera el anfitrión pulsa **EMPEZAR**. También se puede entrar con la partida en curso.

Todos deben estar en la misma red Wi-Fi. La señalización WebRTC la hace el propio servidor Node (`/peerjs`); la partida va de móvil a móvil (el anfitrión es la autoridad). Si no tienes servidor, marca *Nube de PeerJS (código)*: se usa el servicio público de PeerJS y un código de 5 letras (requiere internet).

> El APK permite HTTP en claro (`server.cleartext: true`, `androidScheme: https`) para poder hablar con un servidor Node de la red local.

## Personalizar

MENÚ → PERSONALIZAR: color primario y secundario, color del visor, casco (Halcón, Bastión, Espectro), hombreras (Estándar, Pesadas, Ligeras), mochila (Celdas, Antena) y emblema (6). Arrastra sobre el soldado para girarlo. Se guarda en el dispositivo y lo ven los demás jugadores.

## Ajustes y rendimiento

Calidad **Bajo** (por defecto en táctil), **Medio** y **Alto**: cambian escala de render, sombras (estáticas en Bajo + sombra de mancha), brillo, tamaño de texturas y relieve. También: sensibilidad, invertir Y, FOV, volumen, ayuda de puntería y FPS. Cambiar la calidad reinicia la página.

## Generar el APK (GitHub Actions)

El APK **solo se compila en CI** (no hace falta Android Studio). Sube el proyecto a GitHub y, en cada push a `main` (o a mano desde *Actions → APK → Run workflow*), el workflow:

1. `npm ci`, pruebas y `npm run build`;
2. `npx cap add android` + `npx cap sync android`;
3. `./gradlew assembleDebug` (Java 21 Temurin; el SDK de Android ya viene en `ubuntu-latest`);
4. crea la **Release `prueba-N`** con el archivo `ArenaVector.apk`.

Descarga el APK desde *Releases* en el móvil y permite instalar apps de origen desconocido.

## Licencias y créditos

Babylon.js (Apache-2.0), PeerJS (MIT), Express, Vite y Capacitor. Diseño, arte procedural y sonidos sintetizados originales del proyecto.
