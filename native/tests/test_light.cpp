// La luz horneada de cada mapa corresponde a su geometría: si falla, hay que volver a ejecutar `arena_bake <mapa>` y subir data/native/light.
#include <cstdio>

#include "../engine/assets.h"
#include "../engine/data.h"
#include "../engine/lightdata.h"
#include "../engine/mapkit.h"

using namespace av;

int main() {
  assetSetBaseDir(ARENA_DATA_DIR);
  std::vector<std::string> ids;
  std::string err;
  if (!loadMapIds(ids, err)) { std::printf("%s\n", err.c_str()); return 1; }
  int bad = 0;
  for (const std::string& id : ids) {
    MapData m;
    GltfScene sc;
    LightData l;
    std::vector<uint8_t> img;
    if (!loadMapData(id, m, err) || !(m.nativeOnly || loadGlbAsset("maps/" + id + ".glb", sc, err)) || !mapKitApply(id, m, sc, err)) { std::printf("%s: %s\n", id.c_str(), err.c_str()); ++bad; continue; }
    const bool ok = lightLoad(id, sc, l) && assetRead("native/light/" + id + "_a.jpg", img) && assetRead("native/light/" + id + "_b.jpg", img);
    std::printf("%s luz horneada de %s\n", ok ? "ok   " : "FALLA", id.c_str());
    if (!ok) { ++bad; continue; }
    if (l.probes.size() != (size_t)l.dim[0] * (size_t)l.dim[1] * (size_t)l.dim[2] * 6) { std::printf("FALLA sondas de %s\n", id.c_str()); ++bad; }
  }
  return bad ? 1 : 0;
}
