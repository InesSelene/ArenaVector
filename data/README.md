# data/ — datos compartidos web → nativo

**Esta carpeta está generada. No se edita a mano**, salvo `data/native/` (kit de mapas del motor nativo, ver `native/README.md` N11; se regenera con `tools/mapkit/*.py`). La fuente de verdad es el código web (`client/src/game/`).

## Contenido

| Fichero | Origen |
|---|---|
| `weapons.json` | `WEAPONS`, `RC_PAT` y `START` de `client/src/game/weapons.js` (`version: 1`) |
| `maps/<id>.json` | `id, name, desc, size, ENV, SPAWNS, PICKS, PADS, WAYPOINTS, LINKS (si hay), navNodes(), PREVIEW` de cada mapa en `client/src/game/maps/` |
| `maps/<id>.glb` | Geometría del mapa (con UV, sin texturas embebidas ni cielo) exportada con el exportador glTF2 de Babylon; los materiales se describen en `mats` del `.json` |
| `maps/<id>_sky.png` | Textura del cielo (equirectangular) que pinta la web; `sky {file, rotY}` en el `.json` |
| `textures/*.png` | Las 7 texturas procedurales compartidas (suelo, pared, metal, ribete, caja, armadura, traje) a 256 px; cada entrada de `mats` indica `tex`, `u`, `v` |
| `manifest.json` | Lista de ficheros con tamaños y `dataVersion`/`protocol` (= 1); `dataVersion` 2 desde las texturas |

El `.json` de cada mapa añade `mats` (base, emit, alpha, unlit, spec, tex, u, v, pulse) y `AMB` (`daySeconds`, `weatherSeconds`, pesos y definición de los climas de `ambience.js`).

Convenciones del `.glb`: sistema derecho (la `z` de Babylon va invertida; los `.json` conservan las coordenadas de Babylon y el motor nativo las convierte con `z = -z`). Las mallas cuyo nombre empieza por `col_` tienen colisión; las `vis_` son solo visuales. Los colores base van en espacio lineal (glTF).

## Regenerar

```
npm install
npm run export:data
```

Levanta Vite con `root` en la raíz del repo y un Chromium sin cabeza (Playwright; debe estar disponible el módulo `playwright`, o definir `NODE_PATH`). El arnés está en `tools/export/`; `babylonjs-serializers` es devDependency solo de esta herramienta y no entra en el bundle del juego.

## Reglas para el código web

- Las estadísticas (armas, etc.) deben ser **datos planos** (números, cadenas, listas, objetos). Si aparece una función en una tabla exportada, el exportador falla a propósito: la lógica no se porta sola.
- Un mapa nuevo debe exportar los mismos nombres que los actuales (`id, name, desc, size, ENV, SPAWNS, PICKS, PADS, WAYPOINTS, PREVIEW, navNodes(), build()`) y registrarse en `MAPS` de `maps/index.js`: el exportador lo recoge solo.
- Tras cambiar armas o mapas, ejecutar `npm run export:data` y confirmar `data/`. Si cambia el formato (no solo los valores), subir `dataVersion` en `tools/export-data.mjs`.

## Armas (`data/weapons/`): generadas por el motor nativo

Desde N9 las armas **no salen de la web**: las genera `tools/weapongen/` (Python 3 + numpy, sin navegador) con un diseño propio del nativo (estilo realista y común a las 8 armas: receptor anodizado, rail con dientes en todas, miras y accesorios montados sobre el rail con abrazaderas, polímero en empuñaduras y culatas, acentos emisivos pequeños y una franja del color del equipo).

```
python3 tools/weapongen/gen.py [arma ...]          # data/weapons/*.glb, */att_*.glb, lod/*.glb y attachments.json
python3 tools/weapongen/preview.py out.png [arma ...] [--att optic=acog,muzzle=supp,...]   # lámina lateral y 3/4 sin GPU
```

`npm run export:data` llama al generador (ya no exporta armas desde Babylon). Lo que el generador lee de `data/`: `weapons.json` (color `col` de los emisivos) y `attachments.json` (`allowed`/`defaults`: qué opciones tiene cada arma). Diseño de cada arma y de cada pieza: `tools/weapongen/weapons.py`; primitivas (cajas achaflanadas, perfiles laterales extruidos con bisel, cilindros, tubos, toros, raíles): `geom.py`.

- Un `.glb` por arma (`rifle, pistol, smg, carbine, shotgun, rail, launcher, arc`), configuración de fábrica. Origen en el arma, `z` hacia el cañón, `y` arriba, `x` a la derecha; triángulos en sentido antihorario con la normal hacia fuera (el motor invierte el sentido al cargar, como siempre).
- Materiales (máx. 8 por arma, solo color base/emisivo, sin texturas): `wAnod` (anodizado), `wSteel` (acero), `wPoly` (polímero), `wLite` (acero claro), `wVoid` (huecos), `tcPrev` (color de equipo: lo sustituye el motor), `gEm<arma>` (emisivo con el `col` del arma), `wGlass` (cristal de las miras), `gShell` (cartuchos de la escopeta).
- Nodos con nombre: `muzzle`, `grip`, `fore`, `charge`, `optic_eye` (ojo de la mira en ADS). Piezas animables como hijos de `mag` (cargador / cartucho / celda / tambor / depósito de calor), `bolt` (palanca de carga; en la escopeta el guardamanos de bombeo; en el arco las dos aletas, que el motor separa escalando x) y `slide` (corredera de la pistola, con sus miras). El nodo `mag` está en el punto de giro del cargador.
- Cristales de las miras: una sola cara mirando hacia delante, para que desde el ojo no tapen la vista (el motor dibuja las armas con descarte de caras traseras). El ocular del ACOG mide 0,0285 m de radio a 0,15 m del ojo (el HUD dibuja su aro con esa proporción).
- `weapons/lod/<arma>.glb`: versión ligera (≤ 1.200 triángulos, mismos nodos y materiales) para bots, jugadores remotos y armas del suelo.

## Accesorios de armas (`data/weapons/attachments.json` y `data/weapons/<arma>/att_*.glb`)

El generador construye cada arma por grupos (cuerpo, cañón, culata, mira, empuñadura, cargador, cerrojo, corredera), cada uno en su propio nodo, así que sabe exactamente qué triángulos ocupa cada pieza de fábrica:

- `weapons/<arma>/att_<ranura>_<id>.glb`: triángulos **añadidos**, ya colocados en el espacio del arma (mismo origen, ejes y materiales por nombre que `weapons/<arma>.glb`; nodos `part`, `mag`, `bolt`, `slide` según a qué pieza animable pertenezcan; sin texturas). Solo se escriben opciones que añaden geometría.
- `weapons/attachments.json` (`version: 1`): por arma `weapons.<arma> = { factoryTris, defaults, slots, pairs }`.
  - `factoryTris`: nº de triángulos de `weapons/<arma>.glb` (el motor comprueba que coincide con el .glb cargado).
  - `slots.<ranura>.<id>` (`optic, muzzle, barrel, mag, grip, stock`): `{ file?, hide, d, tris, followBarrel? }`. `file` = pieza añadida (relativa a `data/weapons/`); `hide` = lista de rangos `[inicio, cuenta]` de **triángulos de fábrica** que la opción oculta o sustituye (mira de fábrica, cargador de serie, cañón...), numerados en el orden en que el cargador recorre el .glb de fábrica (nodos por índice, primitivas en orden, triángulos de 3 en 3); `d` = desplazamiento de los nodos con nombre (`muzzle, grip, fore, charge, optic_eye, mag`) respecto a fábrica; `tris` = triángulos del arma completa con solo esa opción (lo da el generador, la prueba `modelos_glb` lo comprueba); `followBarrel` (dispositivos de boca) = la pieza se desplaza con el `d.muzzle` del cañón elegido. La opción por defecto de cada ranura es `{hide: [], d: {}}`.
  - `pairs`: `{a: "ranura:id", b: "ranura:id", file?, hide, d, tris}`. Parejas de opciones que tocan las mismas piezas (la diferencia de la pareja entera sustituye a las dos sueltas). El diseño nativo evita que dos opciones compartan pieza, así que hoy la lista está vacía; el motor lo sigue admitiendo.
- Composición (el nativo, `composeWeapon` en `native/engine/model.cpp`): fábrica menos la unión de los `hide`, más las piezas de cada opción activa (de pareja si hay, si no sueltas), sumando los `d`. La prueba `modelos_glb` compone todas las combinaciones y comprueba los triángulos de cada opción contra `tris`.
- Los materiales nuevos (p. ej. `wRingM` en la mira réflex de pistola/escopeta) se añaden a la paleta de 8 del arma; si ya está llena se usa el color más parecido.

## Emblemas (`data/ui/emblems.png`, `emblems.json` e iconos `emb_<i>`)

`AVEXPORT.emblems()` (`tools/export/entry.js`) dibuja los 10 emblemas de `client/src/game/soldier.js` (`drawEmblem`) en un atlas de 5 x 2 celdas de 128 px, **blanco sobre transparente** (el alfa es la máscara; el color `ec` del jugador se aplica en el motor). `emblems.json`: `{cell, cols, rows, width, height, bg: '#05090c', emblems: [{id, name, x, y, u0, v0, u1, v1}]}`. En el pecho la web pinta el emblema sobre un fondo `bg`: color final = mezcla(bg, ec, alfa), emisivo, sobre el plano de 0,13 m del material `E` de `soldier.glb`. Para ese plano `soldier.glb` conserva `TEXCOORD_0` (int16 normalizado x `extras.uvScale`; solo en las piezas `chest*|E|*`) y su sentido de caras es el contrario al del resto de piezas. Las mismas máscaras están en `ui/icons.png` como `emb_0..emb_9` (celdas de 128 px) para la placa del menú y las casillas de Personalizar.

## Soldado (`data/soldier.glb`)

Generado por `tools/export/soldier-native.mjs` a partir de `client/public/models/soldier.glb` (el de la web): se recortan los LOD a 0 y 1 (0 = pocos triangulos, 1 = detalle), se quita el arma integrada y se conserva el esqueleto de 16 huesos (`root, hips, torso, head, hip_L/R, knee_L/R, shoulder_L/R, upperarm_L/R, forearm_L/R, hand_L/R`), piel rigida (1 hueso por vertice) y la cuantizacion KHR_mesh_quantization (posiciones int16 por `asset.extras.posScale`). Nodos de malla `pieza|ranura|lod` (piezas `base, chest0-3, helmet0-4, knee0-2, pack0-2, shoulderL0-3, shoulderR0-3`; ranuras = indice de material: A, A2, D, Su, G, Vz, E). No lleva animaciones: el movimiento es procedural (`native/game/soldier_rig.*`). Tamano: 617 KB.
