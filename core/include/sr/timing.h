// The time model (spec, "Time model and determinism"). Every frame is a pure
// function of (source, parameters at that time, layer-relative frame).
#pragma once
#include "sr/math.h"
#include "sr/params.h"

namespace sr {

struct BuildClock {
  double t = 0;        // build time in frames since Build Start
  double popLen = 3;   // max(3, 0.22 x Build Duration)
  double span = 0;     // Build Duration - popLen
};

struct ResolveClock {
  double r = 0;        // resolve progress (unclamped)
};

// Build clock for a frame. With a Build Progress override the build runs on a
// virtual 100-frame duration, and 100% is the moment the last link finishes
// drawing (t = span + 2.0 popLen = 122), so 0-100% covers the whole build.
BuildClock buildClock(const Params& p, double frame);
ResolveClock resolveClock(const Params& p, double frame);

// Per-cell build progress p = (t - arrival x span) / popLen.
inline double cellBuildP(const BuildClock& c, double arrival) { return (c.t - arrival * c.span) / c.popLen; }
// Scale = mix(smoothstep(p), back-ease(p), Pop Overshoot).
inline double buildScale(double p, double overshoot01) { return lerp(smooth01(p), easeBack(p), overshoot01); }
inline double buildAlpha(double p) { return clamp01(2.5 * p); }

// Links start 0.6 popLen after the later end arrives and take 1.4 popLen.
inline double linkDrawP(const BuildClock& c, double arriveA, double arriveB) {
  const double linkLen = c.popLen * 1.4;
  return clamp01((c.t - (std::max(arriveA, arriveB) * c.span + c.popLen * .6)) / linkLen);
}

// Cell and Luma modes: r' = (r - arrival x 0.62) / 0.38.
inline double cellResolveP(double r, double arrival) { return (r - arrival * .62) / .38; }
// Source alpha = smoothstep(r' / (1 - Overlap)): the prototype's eased fade
// (decision 2026-12-01: the prototype fixes the look; spec to be updated).
inline double sourceAlpha(double rp, double overlap01) { return smooth01(rp / (1 - overlap01)); }
// Stencil alpha = 1 - smoothstep((r' - Overlap) / (1 - Overlap)).
inline double stencilAlpha(double rp, double overlap01) { return 1 - smooth01((rp - overlap01) / (1 - overlap01)); }

}  // namespace sr
