// Analytic anti-aliased rasterisation into single-channel coverage masks.
//
// - fill: nonzero winding, 16 sub-scanlines per pixel with exact horizontal
//   span coverage.
// - round strokes (symbols, lettering): union of capsules, coverage from the
//   distance to the nearest segment with a 1 px box filter. This is exactly a
//   canvas stroke with round caps and joins.
// - butt strokes (connecting lines): segment quads plus miter joins, filled.
//
// Every call computes the union coverage of its geometry (as one canvas
// stroke() or fill() does) and composites it into the target with
// source-over at the given alpha.
#pragma once
#include <vector>

#include "sr/library.h"
#include "sr/math.h"

namespace sr {

// A coverage/alpha plane.
struct AlphaPlane {
  int w = 0, h = 0;
  std::vector<float> a;
  AlphaPlane() = default;
  AlphaPlane(int w_, int h_) : w(w_), h(h_), a((size_t)w_ * h_, 0.f) {}
  float* row(int y) { return a.data() + (size_t)y * w; }
  const float* row(int y) const { return a.data() + (size_t)y * w; }
};

// Reusable scratch memory for one thread.
struct RasterScratch {
  std::vector<float> cov;
  std::vector<float> dist;
  struct Edge { double x0, y0, x1, y1; int dir; };
  std::vector<Edge> edges;
  std::vector<std::pair<double, int>> xs;
};

// Fill polygons (each treated as closed), nonzero rule.
void fillPolygons(const std::vector<Polyline>& polys, float alpha, AlphaPlane& dst, RasterScratch& s);
// Stroke with round caps and joins.
void strokeRound(const std::vector<Polyline>& lines, double width, float alpha, AlphaPlane& dst, RasterScratch& s);
// Stroke with butt caps and miter joins (miter limit 10, as canvas).
void strokeButt(const std::vector<Polyline>& lines, double width, float alpha, AlphaPlane& dst, RasterScratch& s);

// Split polylines into dashes (canvas setLineDash with a two-value pattern,
// phase restarting on each subpath).
std::vector<Polyline> dashPolylines(const std::vector<Polyline>& lines, double on, double off);

// Affine transform of polylines.
std::vector<Polyline> transformPolylines(const std::vector<Polyline>& in, double scale, double tx, double ty);

}  // namespace sr
