# Arena Vector v3.3 — Menú, HUD y armadura (estilo shooter de arena clásico, diseño ORIGINAL)

Petición de Ines: menú al estilo Halo Reach, HUD al estilo Halo, personalización de armaduras como Halo Infinite.
Todo debe ser original: sin logotipos, nombres, iconos ni assets de Halo. Solo el *estilo* (paneles de acero, listas
verticales, barra de escudo arriba, rastreador de movimiento, munición en marcas de bala, piezas de armadura intercambiables).
Prioridad móvil (táctil, 844x390 horizontal) sin perder escritorio. Rendimiento: el HUD no puede añadir trabajo por fotograma
apreciable (canvas redibujados con limitador, `txt()`/`sty()` para no tocar el DOM si no cambia).

Otros hilos trabajan a la vez: armas/armero/sonidos (weapons.js, viewmodel.js, Audio.js), mapas/calidad (maps/, Renderer.js),
animación (soldier.js animateSoldier). NO tocar weapons.js, viewmodel.js, maps/, Renderer.js, ni `animateSoldier`/`setSoldierWeapon`.
Cambios mínimos en Game.js y Audio.js (solo lo indicado).

## 1. Armadura (client/src/game/soldier.js — solo listas, sanitize, emblemas, materiales y buildSoldier)
Ampliar el loadout (se envía ya completo por red en `hello`/`join`/`welcome`/`loadout`; solo hay que sanear los campos nuevos):
- `helmet`: 5 → añadir `Centurión` (cresta longitudinal alta, visor plano ancho, mentonera saliente) y `Vigía` (cúpula redonda, visor-ranura estrecha horizontal, telémetro/monóculo a un lado con luz G).
- `chest` (nuevo, 4): `Estándar` (lo actual), `Asalto` (2–3 portacargadores A2 en el pecho + correa), `Blindado` (placa frontal más gruesa y ancha, gorguera alta, placas laterales), `Explorador` (placa estrecha, kit de radio/cuchillo pequeño, cinturón de bolsas).
- `shoulder` (hombro DERECHO, 4) y `shoulderL` (nuevo, IZQUIERDO, 4): `Estándar`, `Pesadas`, `Ligeras`, `Tácticas` (nueva: placa media + linterna/bolsa). Si falta `shoulderL` en un loadout antiguo, usa el valor de `shoulder`.
- `knee` (nuevo, 3): `Estándar` (actual), `Pesadas` (rodillera grande + espinillera), `Tácticas` (rodillera fina con ribete G).
- `pack`: 3 → añadir `Propulsor` (dos toberas con anillo G y aletas).
- `emblem`: 10 → añadir 4 dibujos originales en `drawEmblem`: `Ala`, `Rayo`, `Blasón` (escudo heráldico simple), `Luna`.
- `ec` (nuevo): color del emblema (hex de COLORS o VISORS; por defecto el del visor).
- `fin` (nuevo, 3): acabado `Mate` (spec baja), `Satinado` (actual), `Metálico` (spec alta, pow alto). Los materiales `teamMat/team2Mat` reciben el acabado (clave de caché incluye el acabado). Exportar `FINISHES`, `CHESTS`, `KNEES`.
- `sanitizeLoadout` acepta todos los campos y limita índices; `defaultLoadout` los incluye.
- Mantener el número de materiales y la fusión (`mergeChildren`) como ahora: las piezas nuevas usan A, A2, D, Su, G, Vz.
- Bots (Game.js, línea `const lo = sanitizeLoadout({...})` de los bots): rellenar también chest/shoulderL/knee/fin con variedad.

## 2. Personalizar (client/src/game/customize.js + CSS) — "ARMADURA"
- Panel derecho estilo taquilla: columna de categorías (pestañas verticales): CASCO, PECHO, HOMBRO IZQ., HOMBRO DER., RODILLAS, MOCHILA, EMBLEMA, COLORES, NOMBRE.
  En la parte superior del panel el título "ARMADURA" y debajo el nombre de la categoría.
- Contenido: rejilla de fichas (min 44 px de alto) con el nombre de la pieza; la elegida resaltada con barra de acento. Cada ficha `button[data-part][data-i]`.
  COLORES: primario, secundario, visor (muestras `button[data-color=c1|c2|visor]`), acabado. EMBLEMA: fichas con icono canvas + color del emblema.
- Al cambiar de categoría la cámara de vitrina enfoca: CASCO → cabeza (radio ~1.6, target.y más alto); PECHO/HOMBROS/MOCHILA → torso; RODILLAS → piernas; resto → cuerpo entero. Transición suave (lerp en el bucle o con requestAnimationFrame propio que termina).
- Botones abajo: ALEATORIO, RESTABLECER y `LISTO` (`.btn.pri`, vuelve al menú).
- Reconstrucción del soldado de vitrina con debounce (~120 ms) para no reconstruir en cada toque rápido.
- Guardado como ahora (`settings.lo` en Storage) y en partida `game.sendLoadout()` si existe modo red (ver si ya se llama; si no, llamar al cerrar).
- Sonidos de UI (ver 5).
- Móvil 844x390: panel a la derecha, ~55 % del ancho, sin desbordar; pestañas en fila desplazable horizontal arriba si no caben en columna.

## 3. Menú principal estilo "Reach" (client/src/game/menu.js, style.css)
- Pantalla `main` nueva (mantener ids `bPractice`, `bMap` [texto "MAPA: NOMBRE"], `bMulti`, `bCust`, `bSet`):
  - Barra superior: "ARENA VECTOR" pequeño + "MENÚ PRINCIPAL" a la izquierda; a la derecha tarjeta del jugador: emblema (canvas con `drawEmblem`, colores del loadout), nombre editable (input `#nm`), etiqueta "SOLDADO · KEPLER".
  - Izquierda: lista vertical de opciones grandes en mayúsculas, losas de acero oscuro semitransparente, ~min(380px,44vw) de ancho:
    JUGAR PRÁCTICA (`bPractice`), MULTIJUGADOR (`bMulti`), MAPA: X (`bMap`), ARMADURA (`bCust`), ARMERO (`bArmory`: llama `game.openArmory()` si existe; si no `UI.toast('El armero llega pronto')`), AJUSTES (`bSet`).
    La opción enfocada: fondo claro/acento con barra lateral brillante y flecha ▸; el resto atenuadas. Foco con ratón (hover), teclado (↑/↓/W/S, Enter/Espacio) y táctil (tocar = seleccionar).
  - Panel de descripción bajo la lista con la descripción de la opción enfocada (una línea).
  - Barra inferior con ayudas: escritorio "↑↓ Navegar · Enter Seleccionar · Esc Atrás"; móvil oculta.
  - Fondo: la vitrina 3D del soldado (ya existe, a la derecha) + capa CSS: degradado oscuro a la izquierda, viñeta, líneas finas horizontales tenues (scanlines muy suaves), franja de luz en el horizonte. Sin imágenes externas.
- Estilo global de todas las pantallas (`.card`, `.btn`, `h2`, inputs, `.ch`, pausa): paneles de acero (degradado gris azulado oscuro), esquinas casi rectas (2–4 px), cabecera con línea de acento, botones rectangulares con texto a la izquierda y biselado sutil, foco/hover con acento. Debe seguir cumpliendo 44 px de toque y `@media (max-height:520px)`.
- Navegación: Esc (o botón atrás de Android `backbutton`/`popstate` si es sencillo) en cualquier pantalla de menú vuelve a la anterior lógica (`main` por defecto; en submenús multi → multi). No interferir con la partida (solo cuando `UI.current` es una pantalla de menú y el juego no está en `play`).
- Exponer `game.backToMain = () => { game.camFor('main'); UI.show('main'); }` para el hilo del armero.

## 4. HUD estilo Reach (client/src/game/hud.js + CSS) — mantener API pública y ids
Mantener todos los métodos que usa Game.js (`frame`, `hitMarker`, `hurtFrom`, `killFeed`, `feed`, `tip`, `setCenter`, `setPrompt`, `drawReticle`, `show`, `mount`, propiedades `warn`, `rbar`, `prompt`...). NO cambiar la lógica de `drawReticle` ni de `#scope` (otro hilo toca miras).
Ids que comprueba la prueba de solapes: `vitals`, `topc`, `feed`, `radar`, `wpn`, `warn`, `prompt`.
- `#vitals` ARRIBA-CENTRO: barra de escudo ancha (≈20em escritorio, ≈17em móvil) con forma de cápsula/trapecio (clip-path), relleno cian con brillo, 1 sola barra continua (no 10 segmentos) con marcas finas cada 10 %; al bajar de 30 % parpadea en rojo (animación CSS con clase). Debajo, vida en 8 pips pequeños (blanco; rojo si <35). Sin números grandes (como mucho un número pequeño a la derecha).
- `#wpn` ARRIBA-IZQUIERDA: icono del arma, número de cargador grande + reserva, debajo un canvas de "marcas de bala" (una raya vertical por bala, filas de hasta 30, máx 60 marcas; si el cargador es mayor se agrupan) que se redibuja SOLO cuando cambian (k, a, mag). Armas de calor (`W.heat`): barra de calor en lugar de marcas. Segunda arma pequeña y granadas como iconos (2 rombos/hexágonos dibujados en CSS) con contador. Nombre del arma.
- `#radar` rastreador de movimiento ABAJO-IZQUIERDA en escritorio; en móvil, a la izquierda bajo `#wpn` (la zona del joystick es abajo izquierda). Canvas redondo: anillos, cuña de visión frontal tenue, barrido (anillo que se expande cada 1,5 s), puntos rojos de enemigos (más grandes si disparan), etiqueta "25 m". Redibujar a 10 Hz como ahora.
- `#topc` marcador: escritorio ABAJO-DERECHA: tiempo arriba y dos barras (TÚ y LÍDER, con nombre) con números, estilo Reach. Móvil: ARRIBA-DERECHA a la izquierda de los botones ≡/II (`right: calc(var(--sr) + 108px)`), compacto en una línea.
- `#feed` escritorio arriba-derecha; móvil bajo `#topc` a la derecha (sin tocar los botones táctiles ni el escudo).
- Marco de visor: capa `#visor` con esquinas oscurecidas muy suaves y 4 ménsulas finas cian en las esquinas (CSS puro, `pointer-events:none`, opacidad baja).
- La prueba `hudLayout` (tools/smoke.mjs) exige que ninguno de los ids anteriores se solape entre sí ni con los botones táctiles visibles y que nada salga de pantalla, en 1280x720 y en 844x390 táctil. Ajusta posiciones hasta que pase.

## 5. Sonidos de UI (client/src/engine/Audio.js — solo añadir casos al switch de `play`)
`ui_move` (tic corto agudo), `ui_ok` (dos tonos ascendentes, metálico), `ui_back` (tono descendente), `ui_tab` (clic suave). Llamar `game.audio.resume()` antes del primer sonido tras gesto del usuario. Volumen bajo.

## 6. Pruebas
- `npm run build` sin errores.
- `CHROME=/usr/bin/google-chrome node tools/smoke.mjs` — actualizar las partes de personalizar a la nueva estructura (`[data-part]`, `[data-color]`) manteniendo las comprobaciones equivalentes (guardar casco/hombro/mochila/emblema, colores) y añadir: pecho/rodillas/hombro izq. se guardan; el menú se navega con teclado (↓ cambia el foco; Enter abre); Esc vuelve a `main`. Todas las comprobaciones deben pasar (las de red pueden tardar).
- Capturas en /tmp/av3shots para revisar menú, armadura (3 categorías), HUD escritorio y móvil.

## 7. Revisión v3.3b — ajustar el menú a la referencia de Ines (video de Halo Reach)
Ines mandó un video del menú real de Halo Reach. Hoja de fotogramas: /tmp/vid/reach_ref_sheet.jpg (mírala con Read).
Lo que caracteriza ese estilo (copiar SOLO el estilo, nada de textos, logos, iconos ni imágenes de Halo):
- Mucho espacio vacío, tipografía PEQUEÑA y fina en mayúsculas, nada de losas gruesas. Paleta fría azul acero/gris (#0d1a24…#1d3346), texto gris claro (#c9d3da), acento blanco/cian pálido.
- Cabecera de pantalla: icono pequeño (rombo/chevrón propio) + título grande condensado en mayúsculas con espaciado (p. ej. "MENÚ PRINCIPAL", "MULTIJUGADOR", "AJUSTES"), con una línea fina debajo.
- Texto vertical girado 90° a la izquierda del contenido con la ruta ("MENÚ PRINCIPAL", "MULTIJUGADOR"), gris tenue, letras grandes y muy translúcidas.
- Listas: filas finas a la izquierda; dos columnas cuando hay valor (etiqueta a la izquierda, valor a la derecha alineado; p. ej. MAPA ··· ESTACIÓN KEPLER, BOTS ··· NORMAL). Fila seleccionada = barra horizontal gris clara translúcida (degradado que se desvanece a la derecha) con texto blanco y "›" al final. Sin bordes gruesos.
- Debajo de la lista: una línea de descripción de la opción seleccionada.
- Arriba de la lista: recuadro de vista previa pequeño (usa la vista superior del mapa ya dibujada en canvas, `drawPreview`) con borde fino.
- Arriba a la derecha: panel "MI EQUIPO" pequeño (fila con emblema + nombre del jugador, "En el menú", 1/8).
- Abajo: placa del jugador a lo ancho (como una franja fina): emblema a la izquierda, "Nombre - ETIQUETA" (etiqueta de 4 letras derivada del nombre, mayúsculas), debajo rango "Soldado · Nivel N" (nivel = 1 + floor(bajas totales guardadas/25); guarda bajas totales en Storage 'stats' al terminar cada partida si es sencillo, si no deja Nivel 1) y a la derecha un número de créditos (= bajas totales × 10) con "cR". Bajo la placa, ayudas de botones pequeñas: escritorio "Enter Seleccionar · Esc Atrás"; en móvil se ocultan.
- Pantalla de TÍTULO inicial (`title`, se muestra al arrancar antes de `main`): "ARENA VECTOR" enorme, letras muy espaciadas, fino, con brillo suave, centrado algo arriba sobre la escena 3D; abajo a la izquierda un mini menú de 2 filas ("JUGAR PRÁCTICA" y "MENÚ PRINCIPAL", la segunda seleccionada); abajo a la derecha versión "v3.3". Tocar/Enter en MENÚ PRINCIPAL → `main`. La prueba de humo espera `UI.current === 'main'` al arrancar: actualiza la prueba (pasar por el título con un clic) o arranca en `main` cuando la URL tenga `?skiptitle`; elige lo más limpio y deja la prueba en verde.
- Fondo: sobre la escena 3D, capa de tinte azul frío (degradado oscuro de izquierda a derecha + viñeta + leve niebla), para que se parezca a esos cielos fríos. El soldado de vitrina sigue a la derecha.
- Aplica el mismo lenguaje a TODAS las pantallas de menú (multijugador, crear, buscar, IP, internet, servidor Node, sala, mapas, ajustes, pausa, armadura): cabecera con icono + título, texto vertical de ruta, paneles sin caja pesada (fondo azul oscuro translúcido muy suave, sin borde redondeado), botones como filas de lista finas (el `.btn.pri` se distingue con la barra clara). Mantén todos los ids y que los objetivos táctiles midan ≥ 44 px de alto en móvil (la fila puede ser fina visualmente pero con altura de toque 44 px).
- Menú principal (ids iguales): JUGAR PRÁCTICA, MULTIJUGADOR, MAPA (fila con valor = nombre del mapa; el texto del botón `bMap` debe seguir conteniendo el nombre del mapa en MAYÚSCULAS), ARMADURA, ARMERO, AJUSTES.
- Sonidos de UI ya existen: úsalos igual.
- Móvil 844x390: todo legible (texto mínimo 13 px), nada se solapa con el soldado más de lo razonable, la placa del jugador abajo no tapa la lista.
