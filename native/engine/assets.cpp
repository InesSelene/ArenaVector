#include "assets.h"

#include <cstdio>

namespace av {

static AssetReader g_reader;
static std::string g_base = "data";

void assetSetReader(AssetReader r) { g_reader = std::move(r); }
void assetSetBaseDir(const std::string& dir) { g_base = dir; g_reader = nullptr; }

bool assetRead(const std::string& rel, std::vector<uint8_t>& out) {
  if (g_reader) return g_reader(rel, out);
  std::string path = g_base + "/" + rel;
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  std::fseek(f, 0, SEEK_END);
  long n = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  if (n < 0) { std::fclose(f); return false; }
  out.resize((size_t)n);
  size_t got = n ? std::fread(out.data(), 1, (size_t)n, f) : 0;
  std::fclose(f);
  return got == (size_t)n;
}

bool assetReadText(const std::string& rel, std::string& out) {
  std::vector<uint8_t> b;
  if (!assetRead(rel, b)) return false;
  out.assign((const char*)b.data(), b.size());
  return true;
}

}  // namespace av
