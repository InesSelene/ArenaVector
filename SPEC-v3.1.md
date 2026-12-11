# Arena Vector v3.1 — cambios pedidos por Ines tras probar el APK prueba-1 (escrito por Opus)

Mensaje de Ines: "mejora el HUD, organízalo; mejora la forma de disparar; la IA del enemigo está quieta; el server no lo necesito local, necesito anfitrión con Wi-Fi y los demás se unen".

## 1. Bots quietos (BUG, prioridad 1)
- En el APK (calidad Baja, táctil) los bots no se mueven. Reproducir en el smoke test con `?touch` y calidad Baja, y también escritorio: registrar posiciones de cada bot cada segundo durante 20 s; un bot vivo debe recorrer > 15 m en 20 s. Encontrar la causa real (p. ej. dt, colisiones del mover, waypoints dentro de geometría, scan/visible, think, estado 'stuck', bots que nacen dentro de un bloque, frame rate bajo) y arreglarla.
- Mejorar la IA: patrulla por waypoints válidos (comprobar que cada waypoint está libre en el mapa; añadir waypoints en plataformas y conectarlos por rampas/puente como grafo simple con A* o BFS), persecución del último punto visto, buscar cobertura cuando el escudo < 30 %, esquivar lateral y saltar a veces, recoger armas del suelo, lanzar granada a veces, reacción con retraso humano (0.25–0.5 s), dificultad en Ajustes (Fácil/Normal/Difícil: precisión y reacción). Los bots también funcionan en partidas de red si el anfitrión los activa ("Bots en la sala: 0–6").

## 2. Disparo (sensación)
- Retroceso por arma con patrón (vertical + deriva lateral) que se recupera; la vista sube y vuelve. Dispersión que crece con disparo continuo, al moverse y en el aire; menor al apuntar y agachado (añadir agacharse: C / botón).
- Retroalimentación: fogonazo con luz breve (sin crear luces nuevas: usar emisivo + glow), casquillos expulsados (partículas baratas), impactos con chispas y marca en la pared (decal pool de 32), sonido de impacto distinto en carne/escudo/metal, marcador de impacto distinto para escudo (azul) / vida (blanco) / cabeza (rojo) / baja (X grande), vibración corta en el móvil.
- Ayuda de puntería en táctil (Ajustes: Off/Baja/Alta): fricción y magnetismo suaves; opción "disparo automático al apuntar a un enemigo" (Off por defecto).
- Táctil: el botón FUEGO se puede arrastrar para apuntar mientras se dispara (mantener); opción de fuego también en lado izquierdo (Ajustes). Sensibilidad separada para mirar y para apuntar con mira.
- Disparo por "tick" acumulado para que la cadencia no dependa de los FPS.

## 3. HUD organizado
Rejilla clara con zonas fijas y sin solapes, iguales en escritorio y móvil (escaladas):
- Arriba centro: marcador (tú / líder / límite) + tiempo.
- Arriba izquierda: escudo (barra segmentada grande) + vida debajo (fina), números pequeños.
- Arriba derecha: feed de bajas (máx 4) + botones pausa/marcador en móvil.
- Abajo izquierda (escritorio) / zona del joystick libre (móvil): radar circular a la izquierda arriba de las barras en móvil.
- Abajo derecha: arma actual (icono + munición grande + reserva + barra de cargador), arma secundaria pequeña, granadas.
- Centro: retícula, marcadores de impacto, aviso de recarga/sin munición, aviso RECOGER justo debajo de la retícula (compacto).
- Móvil: botones táctiles en arco alrededor de FUEGO, tamaños consistentes, sin tapar munición ni radar; respetar safe-area. Opción en Ajustes para mover/escalar botones (al menos escala de botones 80–130 %) .
- Estilo consistente: un solo panel translúcido, tipografía Chakra Petch, colores del juego.

## 4. Multijugador: anfitrión = un teléfono en la Wi-Fi, los demás se unen. Sin PC, sin servidor Node.
Implementar transporte LAN nativo con un plugin Capacitor PROPIO en el repo (paquete local, p. ej. `plugins/lan`, referenciado desde package.json como "file:plugins/lan"):
- Java en Android, sin librerías externas. Separar núcleo puro Java (sin dependencias de Android: `LanHostCore`, `LanClientCore`, `LanDiscoveryCore`) del envoltorio Capacitor (`LanPlugin`), para poder compilar y probar el núcleo aquí con `javac` + un test en Java (hay JDK en el contenedor) que levante host + 2 clientes en 127.0.0.1, intercambie mensajes y mida que funciona.
- Host: servidor TCP en puerto 27961 (TCP_NODELAY, mensajes JSON delimitados por "\n", límite 64 KB por mensaje, hasta 7 clientes), y baliza UDP broadcast cada 1 s en puerto 27962 con {game:"arenavector", v:1, name, players, max, port}. Adquirir `WifiManager.MulticastLock` para recibir broadcast. Mostrar la IP del anfitrión.
- Cliente: escuchar balizas UDP 27962 y emitir evento `room` (ip, name, players, max); conectar por TCP a ip:27961; también unirse escribiendo la IP a mano.
- API JS del plugin: `startHost({name,max})`, `stopHost()`, `startDiscovery()`, `stopDiscovery()`, `connect({host,port})`, `disconnect()`, `send({data, to?})` (host: a uno o a todos), eventos `message {from,data}`, `peerJoin {id}`, `peerLeave {id}`, `room {...}`, `status {...}`. Permisos en el AndroidManifest: INTERNET, ACCESS_WIFI_STATE, ACCESS_NETWORK_STATE, CHANGE_WIFI_MULTICAST_STATE.
- En el juego: `engine/Net.js` pasa a tener transportes intercambiables con la misma interfaz: `LanTransport` (plugin, por defecto en el APK), `PeerTransport` (PeerJS nube, para jugar por internet con código), y para el navegador de escritorio un `WsTransport` opcional al servidor Node existente (mantenerlo para pruebas). La lógica de juego (host autoritativo) no cambia.
- Menú MULTIJUGADOR rediseñado: "CREAR PARTIDA (soy anfitrión)" → nombre, máx jugadores, bots, límite → sala de espera con lista de jugadores e IP visible; "BUSCAR PARTIDAS EN MI WI-FI" → lista automática de salas encontradas (se actualiza sola) → UNIRSE; "Unirse por IP"; "Jugar por internet (código)". Quitar el campo "Servidor" como paso obligatorio.
- Si el anfitrión sale, la partida termina con aviso (migración de anfitrión no requerida).
- Prueba: el núcleo Java con test local; el flujo JS con un transporte simulado en el smoke test (dos navegadores) para verificar la lógica de sala con el mismo protocolo.

## Entrega
- Mantener todo lo de v3. Actualizar README (cómo jugar por Wi-Fi: un teléfono crea la partida, los demás pulsan Buscar).
- Pasar `npm test`, test Java del núcleo LAN, build, y smoke test (incluida la comprobación de movimiento de bots). Revisar capturas de HUD en escritorio 1280x720 y móvil 844x390 dpr 2 y corregir solapes.
- Commit(s) en /home/user/av3 (rama master que rastrea origin/main). NO hacer push (lo hace Opus).
