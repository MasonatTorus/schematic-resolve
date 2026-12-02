// Symbol atlas: every symbol (and each instrument tag variant) rasterised
// once at the largest size it will be drawn, with a box-filtered mip chain.
// Also measures each symbol's ink coverage, which ranks symbols light to dense.
#pragma once
#include <memory>
#include <vector>

#include "sr/library.h"
#include "sr/params.h"
#include "sr/raster.h"

namespace sr {

// Draw one symbol as vectors into `dst`: unit cell scaled by `k` pixels,
// centred at (cx, cy), strokes `strokePx` wide.
void drawSymbolVector(const Library& lib, const Symbol& sym, int variant, const std::string& tagPrefix,
                      double k, double cx, double cy, double strokePx, float alpha, AlphaPlane& dst,
                      RasterScratch& scratch);

// Ink coverage of a symbol on the spec's fixed 64 x 64 render (unit cell at
// 56 px, stroke = lineWeight * 56 / 18 as in the prototype), variant 0.
double measureCoverage(const Library& lib, const Symbol& sym, double lineWeight, const std::string& tagPrefix);

struct RankedSymbol {
  int symbol;       // index into Library::symbols
  double coverage;  // 0..1
};
// Enabled symbols sorted light to dense (stable).
std::vector<RankedSymbol> rankSymbols(const Library& lib, const Params& p);
// Rank with externally measured coverages (by symbol id), e.g. from the
// prototype's canvas, for golden comparisons.
std::vector<RankedSymbol> rankSymbolsWith(const Library& lib, const Params& p,
                                          const std::vector<std::pair<std::string, double>>& coverages);

struct Sprite {
  std::vector<AlphaPlane> mips;  // mips[0] is N x N, N a power of two
};

struct Atlas {
  double cellPx = 0;    // cell size at render resolution
  double scaleMax = 0;  // max(1, Largest/100) * 1.25, as the prototype
  double k = 0;         // pixels per unit cell in mip 0 (= cellPx * scaleMax)
  double centre = 0;    // sprite centre in mip-0 texel coordinates (= logical size / 2)
  int logicalSize = 0;  // ceil(k) + 4
  std::vector<std::vector<Sprite>> sprites;  // [symbol][variant]
};

std::shared_ptr<const Atlas> buildAtlas(const Library& lib, const Params& p);

// Bilinear sample of a sprite at mip level `lvl`, texel coordinates of mip 0.
float sampleSprite(const Sprite& s, int lvl, double u, double v);

}  // namespace sr
