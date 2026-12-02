#include "sr/timing.h"

namespace sr {

BuildClock buildClock(const Params& p, double frame) {
  BuildClock c;
  if (p.buildProgress) {
    const double dur = 100;
    c.popLen = std::max(3.0, dur * .22);
    c.span = std::max(0.0, dur - c.popLen);
    c.t = *p.buildProgress / 100 * (c.span + 2.0 * c.popLen);
    return c;
  }
  const double dur = std::max(1.0, p.buildDuration);
  c.popLen = std::max(3.0, dur * .22);
  c.span = std::max(0.0, dur - c.popLen);
  c.t = frame - p.buildStart;
  return c;
}

ResolveClock resolveClock(const Params& p, double frame) {
  ResolveClock c;
  if (p.resolveProgress) c.r = *p.resolveProgress / 100;
  else c.r = (frame - p.resolveStart) / std::max(1.0, p.resolveDuration);
  return c;
}

}  // namespace sr
