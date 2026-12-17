# data/ — datos compartidos web → nativo

**Esta carpeta está generada. No se edita a mano.** La fuente de verdad es el código web (`client/src/game/`).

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

## Armas en primera persona (`data/weapons/<arma>.glb`)

Un `.glb` por arma (`rifle, pistol, smg, carbine, shotgun, rail, launcher, arc`), configuración de fábrica, generado desde `buildWeapon()` de `client/src/game/weapons.js`:

```
node tools/weapons/build-glb.mjs [arma ...]
```

(Vite + Chrome sin cabeza vía `puppeteer-core`; `CHROME=/ruta` si no está en `/usr/bin/google-chrome`.) `npm run export:data` los regenera tambien (`tools/export-data.mjs`, `dataVersion` 3).

- Origen en el arma, `z` hacia el cañón, `y` arriba (como el modelo web); el exportador de Babylon lo pasa a sistema derecho igual que los mapas.
- Mallas `mesh_<material>`: una por material (metal oscuro `wSteel`, anodizado `wAnod`, acero claro `wLite`, polímero `wPoly`, vacío `wVoid`, color de equipo `tcPrev`, emisivo `gEm<arma>`); solo color base/emisivo, sin texturas. El color de equipo (`tcPrev`) se debe sustituir en el motor por el del jugador.
- Nodos con nombre (posiciones locales al arma): `muzzle` (boca), `grip` (mano derecha), `fore` (mano izquierda), `charge` (cerrojo/carga), `optic_eye` (ojo de la mira en ADS). Piezas animables como nodos hijos con su propia malla: `mag` (cargador; en `shotgun`/`launcher`/`rail`/`arc` es el elemento de munición), `bolt` (palanca de carga), `slide` (corredera de la pistola), `fin` ×2 (aletas del arma de arco).
- Sin cristales ni retículas (solo primera persona dentro del juego web).

## Soldado (`data/soldier.glb`)

Generado por `tools/export/soldier-native.mjs` a partir de `client/public/models/soldier.glb` (el de la web): se recortan los LOD a 0 y 1 (0 = pocos triangulos, 1 = detalle), se quita el arma integrada y se conserva el esqueleto de 16 huesos (`root, hips, torso, head, hip_L/R, knee_L/R, shoulder_L/R, upperarm_L/R, forearm_L/R, hand_L/R`), piel rigida (1 hueso por vertice) y la cuantizacion KHR_mesh_quantization (posiciones int16 por `asset.extras.posScale`). Nodos de malla `pieza|ranura|lod` (piezas `base, chest0-3, helmet0-4, knee0-2, pack0-2, shoulderL0-3, shoulderR0-3`; ranuras = indice de material: A, A2, D, Su, G, Vz, E). No lleva animaciones: el movimiento es procedural (`native/game/soldier_rig.*`). Tamano: 617 KB.
