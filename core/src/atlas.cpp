#include "sr/atlas.h"

#include <algorithm>
#include <cmath>

namespace sr {

void drawSymbolVector(const Library& lib, const Symbol& sym, int variant, const std::string& tagPrefix,
                      double k, double cx, double cy, double strokePx, float alpha, AlphaPlane& dst,
                      RasterScratch& scratch) {
  // Curves flattened to a quarter pixel.
  const double tol = 0.25 / std::max(k, 1e-6);
  auto toPx = [&](const std::vector<Polyline>& u) { return transformPolylines(u, k, cx, cy); };
  auto drawRun = [&](const TextRun& run) {
    double w = 0;
    auto strokes = letteringStrokes(lib, run, &w);
    strokeRound(toPx(strokes), w * k, alpha, dst, scratch);
  };
  for (const DrawOp& op : sym.ops) {
    switch (op.kind) {
      case DrawOp::Stroke: {
        auto lines = flattenPath(op.path, tol);
        if (op.dashOn > 0) lines = dashPolylines(lines, op.dashOn, op.dashOff);
        strokeRound(toPx(lines), strokePx, alpha, dst, scratch);
        break;
      }
      case DrawOp::Fill:
        fillPolygons(toPx(flattenPath(op.path, tol)), alpha, dst, scratch);
        break;
      case DrawOp::Text:
        drawRun({op.text, op.x, op.y, op.size});
        break;
      case DrawOp::Tag:
        for (auto& r : tagRuns(lib, variant, op.tagLine, tagPrefix)) drawRun(r);
        break;
    }
  }
}

double measureCoverage(const Library& lib, const Symbol& sym, double lineWeight, const std::string& tagPrefix) {
  AlphaPlane m(64, 64);
  RasterScratch s;
  drawSymbolVector(lib, sym, 0, tagPrefix, 56, 32, 32, lineWeight * 56 / 18, 1.f, m, s);
  double a = 0;
  for (float v : m.a) a += v;
  return a / (64.0 * 64.0);
}

static bool familyOn(const Params& p, Family f) {
  switch (f) {
    case Family::Lines: return p.famLines;
    case Family::Instruments: return p.famInstruments;
    case Family::Valves: return p.famValves;
    case Family::Equipment: return p.famEquipment;
  }
  return false;
}

std::vector<RankedSymbol> rankSymbols(const Library& lib, const Params& p) {
  std::vector<RankedSymbol> out;
  for (size_t i = 0; i < lib.symbols.size(); ++i)
    if (familyOn(p, lib.symbols[i].family))
      out.push_back({(int)i, measureCoverage(lib, lib.symbols[i], p.lineWeight, p.tagPrefix)});
  std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.coverage < b.coverage; });
  return out;
}

std::vector<RankedSymbol> rankSymbolsWith(const Library& lib, const Params& p,
                                          const std::vector<std::pair<std::string, double>>& coverages) {
  std::vector<RankedSymbol> out;
  for (size_t i = 0; i < lib.symbols.size(); ++i) {
    if (!familyOn(p, lib.symbols[i].family)) continue;
    for (auto& c : coverages)
      if (c.first == lib.symbols[i].id) out.push_back({(int)i, c.second});
  }
  std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.coverage < b.coverage; });
  return out;
}

std::shared_ptr<const Atlas> buildAtlas(const Library& lib, const Params& p) {
  auto at = std::make_shared<Atlas>();
  // Always at full resolution (Cell Size in layer pixels at 100%): reduced
  // renders sample the box-filtered mips, so thin strokes keep their
  // full-resolution coverage instead of being re-rasterised below a pixel.
  at->cellPx = p.cellSize;
  at->scaleMax = std::max(1.0, p.largestSymbol / 100) * 1.25;
  at->k = at->cellPx * at->scaleMax;
  at->logicalSize = (int)std::ceil(at->k) + 4;
  at->centre = at->logicalSize / 2.0;
  int n = 1;
  while (n < at->logicalSize) n <<= 1;
  const double strokePx = p.lineWeight * at->scaleMax;
  RasterScratch scratch;
  at->sprites.resize(lib.symbols.size());
  for (size_t si = 0; si < lib.symbols.size(); ++si) {
    const Symbol& sym = lib.symbols[si];
    for (int v = 0; v < sym.variants; ++v) {
      Sprite sp;
      AlphaPlane base(n, n);
      drawSymbolVector(lib, sym, v, p.tagPrefix, at->k, at->centre, at->centre, strokePx, 1.f, base, scratch);
      sp.mips.push_back(std::move(base));
      while (sp.mips.back().w > 1) {
        const AlphaPlane& prev = sp.mips.back();
        AlphaPlane next(prev.w / 2, prev.h / 2);
        for (int y = 0; y < next.h; ++y)
          for (int x = 0; x < next.w; ++x) {
            const float* r0 = prev.row(2 * y);
            const float* r1 = prev.row(2 * y + 1);
            next.row(y)[x] = 0.25f * (r0[2 * x] + r0[2 * x + 1] + r1[2 * x] + r1[2 * x + 1]);
          }
        sp.mips.push_back(std::move(next));
      }
      at->sprites[si].push_back(std::move(sp));
    }
  }
  return at;
}

float sampleSprite(const Sprite& s, int lvl, double u, double v) {
  lvl = std::min(lvl, (int)s.mips.size() - 1);
  const AlphaPlane& m = s.mips[lvl];
  const double sc = 1.0 / (1 << lvl);
  const double x = u * sc - 0.5, y = v * sc - 0.5;
  const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
  const float fx = (float)(x - x0), fy = (float)(y - y0);
  auto at = [&](int xx, int yy) -> float {
    if (xx < 0 || yy < 0 || xx >= m.w || yy >= m.h) return 0.f;
    return m.row(yy)[xx];
  };
  const float a = at(x0, y0), b = at(x0 + 1, y0), c = at(x0, y0 + 1), d = at(x0 + 1, y0 + 1);
  return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

}  // namespace sr
