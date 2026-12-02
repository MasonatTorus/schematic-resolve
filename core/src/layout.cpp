#include "sr/layout.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "sr/hash.h"

namespace sr {

double jsHypot(double a, double b) {
  a = std::fabs(a);
  b = std::fabs(b);
  const double mx = std::max(a, b);
  if (mx == 0) return 0;
  if (std::isinf(mx)) return mx;
  double sum = 0, comp = 0;
  for (double v : {a, b}) {
    const double n = v / mx;
    const double summand = n * n - comp;
    const double prelim = sum + summand;
    comp = (prelim - sum) - summand;
    sum = prelim;
  }
  return std::sqrt(sum) * mx;
}

LumaGrid sampleLuma(const ImageF& src, double cs) {
  LumaGrid g;
  g.cs = cs;
  g.cols = (int)std::ceil(src.w / cs);
  g.rows = (int)std::ceil(src.h / cs);
  g.lum.assign((size_t)g.cols * g.rows, 0.f);
  // Exact integer codes only for display-referred 8-bit pixels: an 8-bit
  // linear host buffer was encoded on import, so its values are not on the
  // display code grid and rounding them again only adds error.
  const bool eight = src.sourceBits == 8 && !src.sourceLinear;
  for (int r = 0; r < g.rows; ++r) {
    const int ya = (int)std::ceil(r * cs), yb = std::min(src.h, (int)std::ceil(r * cs + cs));
    for (int q = 0; q < g.cols; ++q) {
      const int xa = (int)std::ceil(q * cs), xb = std::min(src.w, (int)std::ceil(q * cs + cs));
      double s = 0;
      int k = 0;
      for (int y = ya; y < yb; ++y)
        for (int x = xa; x < xb; ++x) {
          const float* p = src.at(x, y);
          // Sample the colour as composited on black (the prototype draws the
          // source over a black canvas), i.e. the premultiplied values.
          // Tone is always display-referred (decision 2026-12-01): linear
          // sources were already encoded on import, so 8, 16 and 32 bpc agree.
          if (eight) {
            const double R = std::round(p[0] * 255.0), G = std::round(p[1] * 255.0), B = std::round(p[2] * 255.0);
            s += (.2126 * R + .7152 * G + .0722 * B) / 255;
          } else {
            s += .2126 * p[0] + .7152 * p[1] + .0722 * p[2];
          }
          ++k;
        }
      double m = k ? s / k : 0;
      g.lum[(size_t)r * g.cols + q] = (float)m;
    }
  }
  return g;
}

LumaGrid sampleLumaReduced(const ImageF& src, double cs, double ds, int fullW, int fullH) {
  LumaGrid g;
  g.cs = cs;
  g.cols = (int)std::ceil(fullW / cs);
  g.rows = (int)std::ceil(fullH / cs);
  g.lum.assign((size_t)g.cols * g.rows, 0.f);
  // Exact integer codes only for display-referred 8-bit pixels: an 8-bit
  // linear host buffer was encoded on import, so its values are not on the
  // display code grid and rounding them again only adds error.
  const bool eight = src.sourceBits == 8 && !src.sourceLinear;
  auto luma = [&](const float* p) -> double {
    if (eight) {
      const double R = std::round(p[0] * 255.0), G = std::round(p[1] * 255.0), B = std::round(p[2] * 255.0);
      return (.2126 * R + .7152 * G + .0722 * B) / 255;
    }
    return .2126 * p[0] + .7152 * p[1] + .0722 * p[2];
  };
  for (int r = 0; r < g.rows; ++r) {
    // The full-resolution pixels this cell averages (as sampleLuma), mapped
    // into the supplied image.
    const double fa = std::ceil(r * cs), fb = std::min((double)fullH, std::ceil(r * cs + cs));
    const double ya = fa * ds, yb = std::min((double)src.h, fb * ds);
    for (int q = 0; q < g.cols; ++q) {
      const double ga = std::ceil(q * cs), gb = std::min((double)fullW, std::ceil(q * cs + cs));
      const double xa = ga * ds, xb = std::min((double)src.w, gb * ds);
      double s = 0, wsum = 0;
      for (int y = (int)std::floor(ya); y < (int)std::ceil(yb); ++y) {
        const double wy = std::min(yb, y + 1.0) - std::max(ya, (double)y);
        if (wy <= 0) continue;
        for (int x = (int)std::floor(xa); x < (int)std::ceil(xb); ++x) {
          const double wx = std::min(xb, x + 1.0) - std::max(xa, (double)x);
          if (wx <= 0) continue;
          s += luma(src.at(x, y)) * wx * wy;
          wsum += wx * wy;
        }
      }
      g.lum[(size_t)r * g.cols + q] = (float)(wsum > 0 ? s / wsum : 0);
    }
  }
  return g;
}

LumaGrid stabiliseLuma(const LumaGrid& cur, const std::vector<const LumaGrid*>& nbrs) {
  LumaGrid g = cur;
  const double T = kMotionThreshold;
  for (size_t i = 0; i < g.lum.size(); ++i) {
    const double l0 = cur.lum[i];
    double s = 0, wsum = 1;  // the current frame, weight 1
    for (const LumaGrid* n : nbrs) {
      if (!n || n->cols != cur.cols || n->rows != cur.rows) continue;
      const double d = (double)n->lum[i] - l0;
      const double u = d / T;
      if (u <= -1 || u >= 1) continue;
      const double w = (1 - u * u) * (1 - u * u);
      s += w * d;
      wsum += w;
    }
    // l0 + mean offset: exactly l0 when every neighbour agrees (a still).
    g.lum[i] = (float)(l0 + s / wsum);
  }
  return g;
}

void scaleLayout(Layout& L, double s, int width, int height) {
  L.width = width;
  L.height = height;
  L.cs *= s;
  for (Link& l : L.links) {
    for (int k = 0; k < l.n; ++k) l.P[k] = {l.P[k].x * s, l.P[k].y * s};
    l.seg[0] *= s;
    l.seg[1] *= s;
    l.len *= s;
  }
}

double arrivalFor(Order o, double cx, double cy, double tone, double j, double aspect) {
  switch (o) {
    case Order::SweepLR: return clamp01(cx * .88 + j * .12 + (cy - .5) * .04);
    case Order::SweepRL: return clamp01((1 - cx) * .88 + j * .12 + (cy - .5) * .04);
    case Order::TopDown: return clamp01(cy * .88 + j * .12 + (cx - .5) * .04);
    case Order::CentreOut: return clamp01(jsHypot(cx - .5, (cy - .5) * aspect) / .58 * .85 + j * .15);
    case Order::DarkestFirst: return clamp01((1 - tone) * .85 + j * .15);
    case Order::Random: return j;
  }
  return j;
}

Layout buildLayout(const LumaGrid& grid, int W, int H, const Params& p, const Library& lib,
                   const std::vector<RankedSymbol>& all, double toneBand) {
  Layout L;
  L.width = W;
  L.height = H;
  L.cols = grid.cols;
  L.rows = grid.rows;
  L.cs = grid.cs;
  L.ranking = all;
  const int cols = L.cols, rows = L.rows, n = cols * rows;
  const double cs = L.cs;
  const uint32_t seed = p.seed;
  const Look look = p.resolvedLook();
  const bool contour = p.drawBy == DrawBy::Contours;
  L.cells.resize(n);

  std::vector<RankedSymbol> inl;
  for (auto& r : all)
    if (lib.symbols[r.symbol].inLine) inl.push_back(r);
  const double maxCov = all.empty() ? 1 : all.back().coverage;

  auto at = [&](int q, int r) -> double {
    q = std::max(0, std::min(cols - 1, q));
    r = std::max(0, std::min(rows - 1, r));
    return grid.lum[(size_t)r * cols + q];
  };
  std::vector<float> mags(n);
  for (int r = 0; r < rows; ++r)
    for (int q = 0; q < cols; ++q) {
      const int i = r * cols + q;
      LayoutCell& c = L.cells[i];
      c.gx = (float)((at(q + 1, r - 1) + 2 * at(q + 1, r) + at(q + 1, r + 1)) -
                     (at(q - 1, r - 1) + 2 * at(q - 1, r) + at(q - 1, r + 1)));
      c.gy = (float)((at(q - 1, r + 1) + 2 * at(q, r + 1) + at(q + 1, r + 1)) -
                     (at(q - 1, r - 1) + 2 * at(q, r - 1) + at(q + 1, r - 1)));
      c.mag = (float)jsHypot(c.gx, c.gy);
      mags[i] = c.mag;
    }
  // Step 3: Edge Sensitivity is the share of cells that are contour cells
  // (up to 50%, or 100% in Contours).
  std::vector<float> sorted = mags;
  std::sort(sorted.begin(), sorted.end());
  const double share = p.edgeSensitivity / 100 * (contour ? 1 : .5);
  const double eThr = share <= 0 ? std::numeric_limits<double>::infinity()
                                 : (double)sorted[std::min(n - 1, (int)std::floor(n * (1 - share)))];

  const bool halftone = p.drawBy == DrawBy::Halftone;
  for (int r = 0; r < rows; ++r)
    for (int q = 0; q < cols; ++q) {
      const int i = r * cols + q;
      LayoutCell& c = L.cells[i];
      c.lum = grid.lum[i];
      double tone = look.lightInk ? (double)c.lum : 1 - (double)c.lum;
      tone = clamp01((tone - .5) * p.contrast / 100 + .5);
      if (toneBand > 0) {
        // Band centres, edges on the Blank Threshold so blank/ink stays where
        // the control puts it.
        const double o = p.blankThreshold / 100;
        tone = clamp01(o + (std::floor((tone - o) / toneBand) + .5) * toneBand);
      }
      c.tone = tone;
      c.edge = c.mag >= eThr && c.mag > 0 && !inl.empty();
      const bool want = contour ? c.edge : (tone > p.blankThreshold / 100 || c.edge);
      if (want && !all.empty()) {
        const auto& pool = c.edge ? inl : all;
        const double target = std::max(tone, c.edge ? .25 : 0.0) * maxCov;
        std::vector<std::pair<double, int>> ranked;  // (distance, pool index)
        ranked.reserve(pool.size());
        for (size_t k = 0; k < pool.size(); ++k) ranked.emplace_back(std::fabs(pool[k].coverage - target), (int)k);
        std::stable_sort(ranked.begin(), ranked.end(), [](auto& a, auto& b) { return a.first < b.first; });
        const bool runner = ranked.size() > 1 && hashUnit(seed, i, Purpose::RunnerUp) < .35;
        c.sym = pool[ranked[runner ? 1 : 0].second].symbol;
        if (c.edge) {
          double a = std::atan2((double)c.gy, (double)c.gx) + kPi / 2;
          if (p.rotation == Rotation::Orthogonal) a = jsRound(a / (kPi / 2)) * (kPi / 2);
          else if (p.rotation == Rotation::Diagonal45) a = jsRound(a / (kPi / 4)) * (kPi / 4);
          c.rot = a;
        } else if (lib.symbols[c.sym].family == Family::Valves && p.rotation != Rotation::Free &&
                   hashUnit(seed, i, Purpose::ValveRiser) < .3) {
          c.rot = kPi / 2;  // vertical valves on risers
        }
      }
      c.hs = halftone ? lerp(p.smallestSymbol / 100, p.largestSymbol / 100, std::pow(tone, .85)) : 1;
      c.variant = (int)std::floor(hashUnit(seed, i, Purpose::Variant) * 12);
      c.jitter = hashUnit(seed, i, Purpose::Jitter);
    }

  // Step 7: arrival order.
  const double aspect = (double)H / W;
  for (int i = 0; i < n; ++i) {
    LayoutCell& c = L.cells[i];
    const double cx = L.cx(i) / W, cy = L.cy(i) / H;
    c.arrive = arrivalFor(p.order, cx, cy, c.tone, c.jitter, aspect);
    c.arriveResolve = p.resolveMode == ResolveMode::Luma ? clamp01(c.lum * .85 + c.jitter * .15) : c.arrive;
  }

  // Step 6: links.
  if (p.connect != Connect::Off) {
    std::vector<uint8_t> deg(n, 0);
    const int maxDeg = 3;
    auto cellAt = [&](int q, int r) -> int {
      if (q < 0 || r < 0 || q >= cols || r >= rows) return -1;
      const int i = r * cols + q;
      return L.cells[i].sym >= 0 ? i : -1;
    };
    const double tol = lerp(1, .06, p.toneMatch / 100);
    auto okTone = [&](int a, int b) { return std::fabs(L.cells[a].tone - L.cells[b].tone) <= tol; };
    auto add = [&](int a, int b, const Vec2* pts, int np, int kind) {
      if (deg[a] >= maxDeg || deg[b] >= maxDeg) return;
      const double ga = cs * .36 * L.cells[a].hs, gb = cs * .36 * L.cells[b].hs;
      Link l;
      l.a = a; l.b = b; l.n = np; l.kind = kind;
      for (int k = 0; k < np; ++k) l.P[k] = pts[k];
      auto pull = [&](int i, int j, double g) {
        const double dx = l.P[j].x - l.P[i].x, dy = l.P[j].y - l.P[i].y;
        double len = jsHypot(dx, dy);
        if (len == 0) len = 1;
        l.P[i].x += dx / len * g;
        l.P[i].y += dy / len * g;
      };
      pull(0, 1, ga);
      pull(np - 1, np - 2, gb);
      l.len = 0;
      for (int k = 1; k < np; ++k) {
        l.seg[k - 1] = jsHypot(l.P[k].x - l.P[k - 1].x, l.P[k].y - l.P[k - 1].y);
        l.len += l.seg[k - 1];
      }
      if (l.len < cs * .15) return;
      const bool sig = lib.symbols[L.cells[a].sym].family == Family::Instruments ||
                       lib.symbols[L.cells[b].sym].family == Family::Instruments;
      if (!sig) l.style = LinkStyle::Process;
      else if (p.signalLines == SignalStyle::Mixed)
        l.style = hashUnit(seed, a, (Purpose)((uint32_t)Purpose::StyleRight + kind)) < .5 ? LinkStyle::Electrical
                                                                                        : LinkStyle::Pneumatic;
      else
        l.style = p.signalLines == SignalStyle::Electrical ? LinkStyle::Electrical : LinkStyle::Pneumatic;
      l.arrow = p.flowArrows && l.style == LinkStyle::Process && l.len > cs * 1.5 &&
                hashUnit(seed, a, (Purpose)((uint32_t)Purpose::ArrowRight + kind)) < .55;
      L.links.push_back(l);
      deg[a]++;
      deg[b]++;
    };
    const double den = p.density / 100;
    const int reach = (int)jsRound(p.reach);
    const bool straight = p.connect == Connect::Straight || p.connect == Connect::Both;
    const bool elbows = p.connect == Connect::Elbows || p.connect == Connect::Both;
    for (int ia = 0; ia < n; ++ia) {
      if (L.cells[ia].sym < 0) continue;
      const int q = ia % cols, r = ia / cols;
      const Vec2 ca{L.cx(ia), L.cy(ia)};
      if (straight) {
        for (int dir = 0; dir < 2; ++dir) {
          const int dx = dir == 0 ? 1 : 0, dy = dir == 0 ? 0 : 1;
          if (hashUnit(seed, ia, dir == 0 ? Purpose::LinkRight : Purpose::LinkDown) > den) continue;
          for (int k = 1; k <= reach; ++k) {
            const int b = cellAt(q + dx * k, r + dy * k);
            if (b >= 0) {
              if (okTone(ia, b)) {
                const Vec2 pts[2] = {ca, {L.cx(b), L.cy(b)}};
                add(ia, b, pts, 2, dir);
              }
              break;
            }
          }
        }
      }
      if (elbows && hashUnit(seed, ia, Purpose::ElbowGate) < den * (p.connect == Connect::Both ? .35 : .7)) {
        const int dx = 1 + (int)std::floor(hashUnit(seed, ia, Purpose::ElbowDx) * reach);
        const int dy = (hashUnit(seed, ia, Purpose::ElbowDySign) < .5 ? -1 : 1) *
                       (1 + (int)std::floor(hashUnit(seed, ia, Purpose::ElbowDy) * reach));
        const int b = cellAt(q + dx, r + dy);
        if (b >= 0 && okTone(ia, b)) {
          const Vec2 cb{L.cx(b), L.cy(b)};
          const Vec2 bend = hashUnit(seed, ia, Purpose::ElbowBend) < .5 ? Vec2{cb.x, ca.y} : Vec2{ca.x, cb.y};
          const Vec2 pts[3] = {ca, bend, cb};
          add(ia, b, pts, 3, 2);
        }
      }
    }
  }
  return L;
}

}  // namespace sr
