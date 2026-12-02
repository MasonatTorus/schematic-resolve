// Layout: the half of each frame that depends only on the source and the
// static parameters (spec, Render pipeline, steps 1-7). Cached by the engine.
#pragma once
#include <cstdint>
#include <vector>

#include "sr/atlas.h"
#include "sr/image.h"
#include "sr/library.h"
#include "sr/math.h"
#include "sr/params.h"

namespace sr {

struct LumaGrid {
  int cols = 0, rows = 0;
  double cs = 0;              // cell size in pixels
  std::vector<float> lum;     // mean Rec. 709 luminance per cell, display-referred
};

// Step 1: mean luminance per cell (every pixel, Rec. 709 weights).
LumaGrid sampleLuma(const ImageF& src, double cellPx);

// Step 1 for a reduced-resolution source (After Effects Half, Quarter...):
// the grid of the full-resolution frame (fullW x fullH, cells of `cellSize`
// full-resolution pixels), each cell the area-weighted mean of the supplied
// pixels over the cell's full-resolution footprint scaled by `downsample`.
// With a box-filtered source this equals the full-resolution sampling.
LumaGrid sampleLumaReduced(const ImageF& src, double cellSize, double downsample, int fullW, int fullH);

// Moving footage (spec, Motion footage): the luminances a frame's layout
// decides on, stabilised over neighbouring source frames so static areas do
// not flicker between two symbols, while every frame stays a pure function
// of its inputs (no state carried between frames). Per cell, each neighbour
// counts in a weighted temporal mean only as far as it agrees with the
// current frame (a bilateral filter in time): where the picture changes the
// current frame wins, where it is static the noise averages out. Neighbours
// must be sampled on the same grid. With identical neighbours (a still) the
// result is exactly `cur`.
LumaGrid stabiliseLuma(const LumaGrid& cur, const std::vector<const LumaGrid*>& nbrs);

// Fixed frame offsets the host checks out for stabiliseLuma (pre-render), so
// the same frame always sees the same neighbours whatever the render order.
constexpr int kTemporalOffsets[] = {-2, -1, 1, 2};
// Luminance difference at which a neighbour stops counting (picture change).
constexpr double kMotionThreshold = 0.06;
// Moving footage decides on tone in bands of this width (the spec's +-0.03
// hysteresis), edges aligned on the Blank Threshold: a static cell changes
// symbol only when its smoothed tone crosses a band edge, not whenever
// noise moves it across one of the closely spaced symbol coverages.
constexpr double kToneBand = 0.06;

struct LayoutCell {
  float lum = 0;
  double tone = 0;
  float gx = 0, gy = 0, mag = 0;  // 3x3 Sobel on the cell grid
  bool edge = false;
  int sym = -1;           // index into Library::symbols, -1 = blank paper
  int variant = 0;        // 0..11; drawn variant is variant % symbol variants
  double rot = 0;         // radians
  double hs = 1;          // halftone scale
  double jitter = 0;      // 0..1, seeded
  double arrive = 0;      // build arrival 0..1
  double arriveResolve = 0;  // resolve arrival 0..1
};

enum class LinkStyle { Process = 0, Electrical = 1, Pneumatic = 2 };

struct Link {
  int a = 0, b = 0;       // cell indices
  int n = 2;              // 2 (straight) or 3 (elbow) points
  Vec2 P[3];
  double seg[2] = {0, 0};
  double len = 0;
  LinkStyle style = LinkStyle::Process;
  bool arrow = false;
  int kind = 0;           // 0 right, 1 down, 2 elbow
};

struct Layout {
  int width = 0, height = 0;
  int cols = 0, rows = 0;
  double cs = 0;
  std::vector<LayoutCell> cells;
  std::vector<Link> links;
  std::vector<RankedSymbol> ranking;
  double cx(int i) const { return (i % cols) * cs + cs / 2; }
  double cy(int i) const { return (i / cols) * cs + cs / 2; }
};

// Steps 2-7 from a sampled grid and a symbol ranking.
// `toneBand` > 0 quantises each cell's tone to bands of that width before any
// decision (moving footage, kToneBand); 0 = continuous tone (stills).
Layout buildLayout(const LumaGrid& grid, int width, int height, const Params& p, const Library& lib,
                   const std::vector<RankedSymbol>& ranking, double toneBand = 0);

// Scale a layout solved at full resolution to render pixels (cell size,
// link geometry); the cells and their choices are unchanged.
void scaleLayout(Layout& L, double s, int width, int height);

// Arrival value for an order (exposed for tests).
double arrivalFor(Order o, double cxNorm, double cyNorm, double tone, double jitter, double aspect);

// JavaScript's Math.hypot for two arguments (V8's scaled, compensated sum), so
// link geometry matches the prototype to the last bit.
double jsHypot(double a, double b);

}  // namespace sr
