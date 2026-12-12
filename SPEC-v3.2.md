# Arena Vector v3.2 — miras, personajes y mapas

Request from Ines: "mejora como se ven las miras y mejora los personajes crea variedad de mapas".
Everything stays procedural and in code, original (no Halo names, maps or designs), and mobile-first.
Watch draw calls: merge meshes per material as the code already does.

## A. Sights and reticles (files: weapons.js, viewmodel.js, hud.js, ui css)

Current problem:
- In ADS, the weapon's sight cylinder or block covers the centre of the screen.
- The HUD reticle is a tiny dashed cross.

1. Give each weapon a real optic in `buildWeapon`, with a `g.optic = {type, eye:[y,z]}` that marks the exact eye point:
   - rifle and smg: an open holographic sight (thin frame, transparent glass with a slight tint, and a glowing emissive reticle drawn on a small plane).
   - carbine: a 2x compact optic (tube with a lens). In ADS the view zooms and a lens-ring overlay is drawn.
   - pistol: iron sights (rear notch and front post with luminous dots).
   - shotgun: a ghost ring (rear ring and front post).
   - rail: a long scope. ADS uses the full-screen scope overlay (it exists already). Make that overlay nicer: mil-dot lines, a distance scale, a dark vignette, and a subtle blue lens tint.
   - launcher: a folding ladder sight.
   - arc: an emitter frame with an energy ring.
2. The ADS pose places `optic.eye` exactly on the camera axis, so the reticle on the glass lines up with screen centre and nothing blocks the view.
   - The optic's glass and reticle meshes go in renderingGroup 1 with alpha.
   - The weapon body must sit below the line of sight.
   - Hide the HUD reticle while in ADS on weapons with an optic.
   - Keep a little ADS sway and a breathing motion.
3. Redraw the HUD hip-fire reticles (`drawReticle`):
   - Use crisp lines with a dark outline, about 1.5x larger and readable on a phone.
   - Spread opens with bloom and movement.
   - Turn red over an enemy.
   - Show a hitmarker when you hit.
   - A charge ring for rail and the arc's heat ring stay as they are if they already exist.
   - Add one reticle colour option in Ajustes if that is cheap.
4. First-person arms:
   - Remove the checker texture (a material with no texture, or with the wrong texture).
   - Use the suit and armour materials from the soldier, with a glove, a forearm armour plate and a wrist piece.

## B. Characters (files: soldier.js, customize.js)

The soldiers look blocky and low in detail. Keep the existing skeleton, joints and animation API so that bots, network and customize keep working.

1. Smoother anatomy:
   - Tapered limbs (capsules or lathes, not boxes).
   - Visible joints at knees and elbows.
   - A torso with a chest plate, an abdomen, a belt and pouches.
   - Gloves and boots with soles.
   - A neck seal.
2. Armour layers in team/primary colour on a dark suit underlayer:
   - Shoulder pads per style (estándar, pesadas, ligeras).
   - Thigh and shin plates.
   - Forearm guards.
   - Panel lines and edge highlights done with a second trim material.
3. Helmets (Halcón, Bastión, Espectro):
   - Each one gets a distinct, more detailed silhouette: visor with reflection, a rim, vents, an antenna or sensor.
   - Visor colour uses the customization value.
4. Backpack (celdas, antena):
   - More detail.
   - A small emissive status light.
5. Animation polish:
   - Idle breathing.
   - Arms hold the weapon with both hands, with the off hand on the foregrip.
   - Slight torso lean while running.
   - Crouch.
   - Death fall.
6. Budget:
   - At most about 6 materials per soldier after merging.
   - On "Baja" quality, use lower tessellation.
7. The customize screen preview must show the new model.

## C. Map variety (files: map.js → maps/, nav.js, Game.js, menu.js, pickups.js, bots.js)

1. Refactor into `client/src/game/maps/`:
   - `index.js` exports `MAPS = {kepler, ...}` and `getMap(id)`.
   - Each map module exports: `id`, `name`, `desc`, `size`, `build(scene, renderer, TX)` (returns the same object shape that `buildMap` returns today), `SPAWNS`, `PICKS`, `PADS`, `WAYPOINTS`, and `navNodes()` (hand nodes; nav.js keeps generating and validating edges by raycast).
   - Kepler becomes `maps/kepler.js` with no behaviour change.
2. Add 3 new original maps, each with its own palette, sky and lighting. Mixed verticality, 2–3 routes between spawns, and cover:
   - **Fundición Ígnea**: an industrial foundry at night.
     - Orange lava channels (emissive, damaging if you fall in, or simply kill-planes).
     - Catwalks and big crucibles.
     - Medium size, about 80x60.
   - **Domo Glaciar**: an ice research dome.
     - Pale blue-white palette with snow mounds and ice pillars.
     - A frozen lake in the middle with low cover.
     - A ring corridor.
     - Open sightlines for the rail.
     - About 90x90, roughly circular.
   - **Jardín Orbital**: an orbital greenhouse.
     - Green and white, with hydroponic planters as cover.
     - Glass ceiling showing the planet, two levels joined by lifts or jump pads.
     - Compact for close combat, about 64x64.
3. Each map gets its own sky (DynamicTexture as in Kepler), fog colour, and ambient and directional light settings.
4. Map selection:
   - Map selector in PRÁCTICA and in CREAR PARTIDA: cards with name, short description and a small preview (canvas top-down drawing is enough), plus an "Aleatorio" option.
   - The host sends the map id in `welcome` / room info, and clients build the same map.
   - Shown in the room list where it is cheap.
   - Remember the last choice in Storage.
5. Bots must navigate every map:
   - Every nav graph must be connected (log isolated nodes in dev).
   - Spawns must not be inside geometry.
   - Pickups must sit on the floor.

## D. Tests

- `npm test`, `npm run test:lan`, `npm run build`, and `node tools/smoke.mjs` must all pass.
- Extend smoke to:
  - Load each map in practice.
  - Check bots move more than 10 m in 15 s on each map.
  - Take a screenshot of ADS for each weapon, and of the soldier.
- Screenshots go to /tmp/av3shots/v32_*.png.
