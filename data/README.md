# data/ — datos compartidos web → nativo

**Esta carpeta está generada. No se edita a mano.** La fuente de verdad es el código web (`client/src/game/`).

## Contenido

| Fichero | Origen |
|---|---|
| `weapons.json` | `WEAPONS`, `RC_PAT` y `START` de `client/src/game/weapons.js` (`version: 1`) |
| `maps/<id>.json` | `id, name, desc, size, ENV, SPAWNS, PICKS, PADS, WAYPOINTS, LINKS (si hay), navNodes(), PREVIEW` de cada mapa en `client/src/game/maps/` |
| `maps/<id>.glb` | Geometría del mapa construida con `loadMap()` y exportada con el exportador glTF2 de Babylon (sin cielo, sin texturas: color medio de la textura como color base) |
| `manifest.json` | Lista de ficheros con tamaños y `dataVersion`/`protocol` (= 1) |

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
