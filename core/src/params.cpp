#include "sr/params.h"

#include <cstring>

namespace sr {

RGB rgbFromHex(uint32_t hex) {
  return {((hex >> 16) & 255) / 255.f, ((hex >> 8) & 255) / 255.f, (hex & 255) / 255.f};
}

Look lookPreset(LookId id) {
  switch (id) {
    case LookId::DraftingInk: return {rgbFromHex(0xe9e3d3), rgbFromHex(0x1f1c17), false};
    case LookId::Blueprint: return {rgbFromHex(0x173a6b), rgbFromHex(0xe6eefc), true};
    case LookId::TorusOrange: return {rgbFromHex(0x141413), rgbFromHex(0xff6a26), true};
    case LookId::Redline: return {rgbFromHex(0xece8de), rgbFromHex(0xb3261e), false};
    case LookId::Custom: break;
  }
  return {rgbFromHex(0xe9e3d3), rgbFromHex(0x1f1c17), false};
}

Look Params::resolvedLook() const {
  if (look != LookId::Custom) return lookPreset(look);
  auto lum = [](RGB c) { return .2126 * c.r + .7152 * c.g + .0722 * c.b; };
  return {customPaper, customInk, lum(customInk) > lum(customPaper)};
}

namespace {
struct Hasher {
  uint64_t h = 1469598103934665603ull;
  void bytes(const void* p, size_t n) {
    const uint8_t* b = (const uint8_t*)p;
    for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
  }
  template <class T> void v(const T& x) { bytes(&x, sizeof x); }
  void s(const std::string& x) { size_t n = x.size(); v(n); bytes(x.data(), n); }
};
}  // namespace

uint64_t layoutParamHash(const Params& p) {
  Hasher h;
  h.v(p.drawBy); h.v(p.smallestSymbol); h.v(p.largestSymbol);
  h.v(p.cellSize); h.v(p.rotation); h.v(p.edgeSensitivity);
  h.v(p.famLines); h.v(p.famInstruments); h.v(p.famValves); h.v(p.famEquipment);
  h.v(p.contrast); h.v(p.blankThreshold); h.s(p.tagPrefix);
  h.v(p.resolvedLook().lightInk); h.v(p.lineWeight);
  h.v(p.connect); h.v(p.reach); h.v(p.density); h.v(p.toneMatch); h.v(p.signalLines); h.v(p.flowArrows);
  h.v(p.order); h.v(p.resolveMode); h.v(p.seed); h.v(p.downsample);
  return h.h;
}

uint64_t atlasParamHash(const Params& p) {
  Hasher h;
  // Resolution-independent: the atlas is always drawn at full resolution.
  h.v(p.lineWeight); h.v(p.cellSize); h.v(p.largestSymbol); h.s(p.tagPrefix);
  return h.h;
}

}  // namespace sr
