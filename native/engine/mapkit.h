// Kit de mapas nativo: piezas, niveles, coberturas, luces y puntos de aparición escritos a mano para el motor nativo,
// sin pasar por la web. Fichero data/native/maps/<id>.json (coordenadas de Babylon como los demás .json: el kit invierte z).
//
// Dos usos:
//  - Capa sobre un mapa exportado (kepler, foundry...): añade piezas con o sin colisión, nodos de navegación, puntos de
//    aparición y armas, materiales nuevos y luces de punto.
//  - Mapa 100 % nativo: el .json lleva además "base" con los campos de un mapa exportado (id, name, desc, size, ENV,
//    SPAWNS, PICKS, PADS, navNodes, mats, sky, AMB) y no hay .glb: toda la geometría sale de las piezas.
//
// Piezas ("props", cada una un objeto; "m" = material, "col" = colisión (por defecto sí), "ry" = giro en grados):
//   {"box":[x,y,z,w,h,d]}              caja con la base en y
//   {"cyl":[x,y,z,diam,h], "top":d2, "seg":n}   cilindro (o cono truncado) con la base en y
//   {"wall":[x0,z0,x1,z1,y,h,grosor]}  muro/barandilla a lo largo de un segmento
//   {"ramp":[x0,z0,x1,z1,y0,y1,ancho]} rampa de (x0,z0,y0) a (x1,z1,y1) con cuerpo macizo debajo
//   {"stairs":[x0,z0,x1,z1,y0,y1,ancho], "n":pasos}  escalera (colisión como rampa, dibujo en peldaños)
//   {"light":[x,y,z,radio], "c":"#rrggbb", "i":intensidad, "lamp":true}  luz de punto (+ lámpara emisiva opcional)
//   {"mirror":"x"|"z"|"xz"}             repite las piezas ANTERIORES de este bloque en espejo (mapas simétricos)
// Además: "nav" (nodos extra), "spawns" (sustituye SPAWNS si "spawnsReplace": true; si no, se añaden), "picks" (se añaden).
#pragma once
#include <string>
#include <vector>

#include "data.h"
#include "gltf_loader.h"

namespace av {

/// ¿Existe data/native/maps/<id>.json?
bool mapKitExists(const std::string& id);
/// Mapa 100 % nativo: rellena `map` con el bloque "base" (sin .glb). false si el fichero no tiene "base".
bool mapKitLoadBase(const std::string& id, MapData& map, std::string& err);
/// Aplica la capa nativa (si existe) sobre un mapa ya cargado: geometría al `scene`, el resto a `map`.
/// Devuelve false solo si el fichero existe y está mal; sin fichero no hace nada y devuelve true.
bool mapKitApply(const std::string& id, MapData& map, GltfScene& scene, std::string& err);
/// Ids de los mapas 100 % nativos (data/native/maps.json -> "maps"), para añadirlos a la lista del menú.
void mapKitIds(std::vector<std::string>& out);

}  // namespace av
