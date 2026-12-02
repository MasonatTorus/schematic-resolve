#include "sr/raster.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace sr {

namespace {

constexpr int kSub = 16;  // sub-scanlines per pixel

struct BBox {
  int x0, y0, x1, y1;  // half-open pixel box
  bool empty() const { return x1 <= x0 || y1 <= y0; }
};

BBox polyBox(const std::vector<Polyline>& polys, double pad, int w, int h) {
  double mnx = 1e300, mny = 1e300, mxx = -1e300, mxy = -1e300;
  for (auto& p : polys)
    for (auto& v : p.pts) {
      mnx = std::min(mnx, v.x); mny = std::min(mny, v.y);
      mxx = std::max(mxx, v.x); mxy = std::max(mxy, v.y);
    }
  BBox b;
  b.x0 = std::max(0, (int)std::floor(mnx - pad));
  b.y0 = std::max(0, (int)std::floor(mny - pad));
  b.x1 = std::min(w, (int)std::ceil(mxx + pad) + 1);
  b.y1 = std::min(h, (int)std::ceil(mxy + pad) + 1);
  if (mnx > mxx) b.x1 = b.x0;
  return b;
}

// Composite a coverage buffer (box-sized) into dst with source-over.
void compositeCov(const std::vector<float>& cov, const BBox& b, float alpha, AlphaPlane& dst) {
  const int bw = b.x1 - b.x0;
  for (int y = b.y0; y < b.y1; ++y) {
    float* d = dst.row(y);
    const float* c = cov.data() + (size_t)(y - b.y0) * bw;
    for (int x = 0; x < bw; ++x) {
      const float v = std::min(1.f, c[x]) * alpha;
      if (v > 0) d[b.x0 + x] = d[b.x0 + x] + v * (1.f - d[b.x0 + x]);
    }
  }
}

// Add coverage `wgt` for the horizontal span [xa, xb) (pixel coordinates
// relative to the box) into one row.
inline void addSpan(float* row, int bw, double xa, double xb, float wgt) {
  if (xb <= 0 || xa >= bw || xb <= xa) return;
  xa = std::max(0.0, xa);
  xb = std::min((double)bw, xb);
  int ia = (int)std::floor(xa), ib = (int)std::floor(xb);
  if (ia == ib) {
    row[ia] += (float)(xb - xa) * wgt;
    return;
  }
  row[ia] += (float)(ia + 1 - xa) * wgt;
  for (int i = ia + 1; i < ib; ++i) row[i] += wgt;
  if (ib < bw) row[ib] += (float)(xb - ib) * wgt;
}

void fillInto(const std::vector<Polyline>& polys, const BBox& b, RasterScratch& s) {
  const int bw = b.x1 - b.x0, bh = b.y1 - b.y0;
  s.cov.assign((size_t)bw * bh, 0.f);
  s.edges.clear();
  for (auto& p : polys) {
    const size_t n = p.pts.size();
    for (size_t i = 0; i < n; ++i) {
      const Vec2 a = p.pts[i], c = p.pts[(i + 1) % n];
      if (a.y == c.y) continue;
      if (a.y < c.y) s.edges.push_back({a.x, a.y, c.x, c.y, 1});
      else s.edges.push_back({c.x, c.y, a.x, a.y, -1});
    }
  }
  if (s.edges.empty()) return;
  std::sort(s.edges.begin(), s.edges.end(), [](const RasterScratch::Edge& e, const RasterScratch::Edge& f) { return e.y0 < f.y0; });
  const float wgt = 1.f / kSub;
  for (int y = 0; y < bh; ++y) {
    float* row = s.cov.data() + (size_t)y * bw;
    for (int k = 0; k < kSub; ++k) {
      const double sy = b.y0 + y + (k + 0.5) / kSub;
      s.xs.clear();
      for (auto& e : s.edges) {
        if (e.y0 > sy) break;
        if (sy >= e.y1) continue;
        const double x = e.x0 + (sy - e.y0) * (e.x1 - e.x0) / (e.y1 - e.y0);
        s.xs.emplace_back(x - b.x0, e.dir);
      }
      if (s.xs.size() < 2) continue;
      std::sort(s.xs.begin(), s.xs.end(), [](auto& p, auto& q) { return p.first < q.first; });
      int wind = 0;
      double start = 0;
      for (auto& [x, d] : s.xs) {
        const int before = wind;
        wind += d;
        if (before == 0 && wind != 0) start = x;
        else if (before != 0 && wind == 0) addSpan(row, bw, start, x, wgt);
      }
    }
  }
}

// Make a polygon's signed area positive so nonzero fill computes a union.
void orientPositive(std::vector<Vec2>& p) {
  double a = 0;
  for (size_t i = 0; i < p.size(); ++i) {
    const Vec2 &u = p[i], &v = p[(i + 1) % p.size()];
    a += u.x * v.y - v.x * u.y;
  }
  if (a < 0) std::reverse(p.begin(), p.end());
}

}  // namespace

void fillPolygons(const std::vector<Polyline>& polys, float alpha, AlphaPlane& dst, RasterScratch& s) {
  BBox b = polyBox(polys, 1, dst.w, dst.h);
  if (b.empty()) return;
  fillInto(polys, b, s);
  compositeCov(s.cov, b, alpha, dst);
}

void strokeRound(const std::vector<Polyline>& lines, double width, float alpha, AlphaPlane& dst, RasterScratch& s) {
  const double hw = width / 2;
  BBox b = polyBox(lines, hw + 1, dst.w, dst.h);
  if (b.empty()) return;
  const int bw = b.x1 - b.x0, bh = b.y1 - b.y0;
  s.dist.assign((size_t)bw * bh, std::numeric_limits<float>::infinity());
  auto seg = [&](Vec2 p, Vec2 q) {
    const int x0 = std::max(b.x0, (int)std::floor(std::min(p.x, q.x) - hw - 1));
    const int x1 = std::min(b.x1, (int)std::ceil(std::max(p.x, q.x) + hw + 1));
    const int y0 = std::max(b.y0, (int)std::floor(std::min(p.y, q.y) - hw - 1));
    const int y1 = std::min(b.y1, (int)std::ceil(std::max(p.y, q.y) + hw + 1));
    const double dx = q.x - p.x, dy = q.y - p.y, l2 = dx * dx + dy * dy;
    for (int y = y0; y < y1; ++y) {
      float* drow = s.dist.data() + (size_t)(y - b.y0) * bw - b.x0;
      const double py = y + 0.5;
      for (int x = x0; x < x1; ++x) {
        const double px = x + 0.5;
        double t = l2 > 0 ? ((px - p.x) * dx + (py - p.y) * dy) / l2 : 0;
        t = std::max(0.0, std::min(1.0, t));
        const double ex = p.x + t * dx - px, ey = p.y + t * dy - py;
        const float d = (float)std::sqrt(ex * ex + ey * ey);
        if (d < drow[x]) drow[x] = d;
      }
    }
  };
  for (auto& l : lines) {
    const size_t n = l.pts.size();
    if (n == 1) seg(l.pts[0], l.pts[0]);
    for (size_t i = 0; i + 1 < n; ++i) seg(l.pts[i], l.pts[i + 1]);
    if (l.closed && n > 2) seg(l.pts[n - 1], l.pts[0]);
  }
  s.cov.assign((size_t)bw * bh, 0.f);
  for (size_t i = 0; i < s.cov.size(); ++i) {
    const double d = s.dist[i];
    // Overlap of the stroke cross-section [d-hw, d+hw] with the pixel [-0.5, 0.5].
    const double c = std::min(0.5, d + hw) - std::max(-0.5, d - hw);
    s.cov[i] = c > 0 ? (float)std::min(1.0, c) : 0.f;
  }
  compositeCov(s.cov, b, alpha, dst);
}

void strokeButt(const std::vector<Polyline>& lines, double width, float alpha, AlphaPlane& dst, RasterScratch& s) {
  const double hw = width / 2;
  std::vector<Polyline> polys;
  auto quad = [&](Vec2 p, Vec2 q) {
    const double dx = q.x - p.x, dy = q.y - p.y, l = std::hypot(dx, dy);
    if (l <= 0) return;
    const double nx = -dy / l * hw, ny = dx / l * hw;
    Polyline r;
    r.closed = true;
    r.pts = {{p.x + nx, p.y + ny}, {q.x + nx, q.y + ny}, {q.x - nx, q.y - ny}, {p.x - nx, p.y - ny}};
    orientPositive(r.pts);
    polys.push_back(r);
  };
  auto join = [&](Vec2 a, Vec2 v, Vec2 c) {
    double d1x = v.x - a.x, d1y = v.y - a.y, d2x = c.x - v.x, d2y = c.y - v.y;
    const double l1 = std::hypot(d1x, d1y), l2 = std::hypot(d2x, d2y);
    if (l1 <= 0 || l2 <= 0) return;
    d1x /= l1; d1y /= l1; d2x /= l2; d2y /= l2;
    const double cross = d1x * d2y - d1y * d2x;
    if (std::fabs(cross) < 1e-12) return;
    const double side = cross > 0 ? -1 : 1;  // outer side
    const Vec2 A{v.x - d1y * hw * side, v.y + d1x * hw * side};
    const Vec2 B{v.x - d2y * hw * side, v.y + d2x * hw * side};
    const double cosT = d1x * d2x + d1y * d2y;  // cos of turn angle
    // miter ratio = 1 / sin(interior / 2), interior = pi - turn, so sin = sqrt((1 + cos turn) / 2)
    const double ratio = 1.0 / std::sqrt(std::max(1e-12, (1 + cosT) / 2));
    Polyline r;
    r.closed = true;
    if (ratio <= 10) {
      const double mx = (A.x + B.x) / 2 - v.x, my = (A.y + B.y) / 2 - v.y;
      const double ml = std::hypot(mx, my);
      const double len = hw * ratio;
      const Vec2 M{v.x + mx / ml * len, v.y + my / ml * len};
      r.pts = {v, A, M, B};
    } else {
      r.pts = {v, A, B};
    }
    orientPositive(r.pts);
    polys.push_back(r);
  };
  for (auto& l : lines) {
    const size_t n = l.pts.size();
    for (size_t i = 0; i + 1 < n; ++i) quad(l.pts[i], l.pts[i + 1]);
    for (size_t i = 1; i + 1 < n; ++i) join(l.pts[i - 1], l.pts[i], l.pts[i + 1]);
    if (l.closed && n > 2) {
      quad(l.pts[n - 1], l.pts[0]);
      join(l.pts[n - 2], l.pts[n - 1], l.pts[0]);
      join(l.pts[n - 1], l.pts[0], l.pts[1]);
    }
  }
  if (!polys.empty()) fillPolygons(polys, alpha, dst, s);
}

std::vector<Polyline> dashPolylines(const std::vector<Polyline>& lines, double on, double off) {
  std::vector<Polyline> out;
  if (on <= 0) return lines;
  for (auto& l0 : lines) {
    Polyline l = l0;
    if (l.closed && l.pts.size() > 2) l.pts.push_back(l.pts.front());
    bool drawing = true;
    double left = on;
    Polyline cur;
    cur.pts.push_back(l.pts[0]);
    for (size_t i = 0; i + 1 < l.pts.size(); ++i) {
      Vec2 p = l.pts[i];
      const Vec2 q = l.pts[i + 1];
      double segLen = std::hypot(q.x - p.x, q.y - p.y);
      while (segLen > 0) {
        if (segLen < left) {
          left -= segLen;
          if (drawing) cur.pts.push_back(q);
          segLen = 0;
        } else {
          const double t = left / segLen;
          const Vec2 m{p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t};
          if (drawing) {
            cur.pts.push_back(m);
            out.push_back(cur);
            cur.pts.clear();
          } else {
            cur.pts = {m};
          }
          segLen -= left;
          p = m;
          drawing = !drawing;
          left = drawing ? on : off;
          if (drawing) cur.pts = {m};
        }
      }
    }
    if (drawing && cur.pts.size() >= 2) out.push_back(cur);
  }
  return out;
}

std::vector<Polyline> transformPolylines(const std::vector<Polyline>& in, double scale, double tx, double ty) {
  std::vector<Polyline> out = in;
  for (auto& l : out)
    for (auto& p : l.pts) p = {p.x * scale + tx, p.y * scale + ty};
  return out;
}

}  // namespace sr
