#include "sr/render.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

#include "sr/hash.h"
#include "sr/raster.h"

namespace sr {

namespace {

inline float cl(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

void fillPaper(ImageF& out, const Look& look, const Params& p) {
  const double t = p.paperTexture / 100;
  const double ds = p.downsample;
  const double cellN = 48.0;  // mottle period in layer pixels at 100%
  auto mott = [&](int X, int Y) { return hashUnit(p.seed, (uint32_t)(X * 73856093) ^ (uint32_t)(Y * 19349663), Purpose::PaperGrain); };
  for (int y = 0; y < out.h; ++y)
    for (int x = 0; x < out.w; ++x) {
      float* d = out.at(x, y);
      float f = 1.f;
      if (t > 0) {
        const double fx = (x + 0.5) / ds, fy = (y + 0.5) / ds;  // layer pixels at 100%
        const int gx = (int)std::floor(fx), gy = (int)std::floor(fy);
        const double grain = hashUnit(p.seed, (uint32_t)gx * 2654435761u + (uint32_t)gy * 40503u, Purpose::PaperGrain);
        const double mx = fx / cellN, my = fy / cellN;
        const int x0 = (int)std::floor(mx), y0 = (int)std::floor(my);
        const double ux = smooth01(mx - x0), uy = smooth01(my - y0);
        const double m = lerp(lerp(mott(x0, y0), mott(x0 + 1, y0), ux), lerp(mott(x0, y0 + 1), mott(x0 + 1, y0 + 1), ux), uy);
        f = (float)(1 + t * (0.10 * (grain - .5) + 0.16 * (m - .5)));
      }
      d[0] = cl(look.paper.r * f);
      d[1] = cl(look.paper.g * f);
      d[2] = cl(look.paper.b * f);
      d[3] = 1.f;
    }
}

inline float gray(const float* s) { return .2126f * s[0] + .7152f * s[1] + .0722f * s[2]; }

// Partial route of a link drawn to fraction p of its length.
std::vector<Vec2> partialRoute(const Link& l, double p) {
  double left = l.len * p;
  std::vector<Vec2> pts{l.P[0]};
  for (int k = 1; k < l.n && left > 0; ++k) {
    const Vec2 a = l.P[k - 1], b = l.P[k];
    const double s = l.seg[k - 1];
    const double u = std::min(1.0, left / s);
    pts.push_back({a.x + (b.x - a.x) * u, a.y + (b.y - a.y) * u});
    left -= s;
  }
  return pts;
}

void drawLinks(const Layout& L, const Params& p, const BuildClock& bc, const ResolveClock& rc, AlphaPlane& A,
               RasterScratch& s) {
  if (L.links.empty()) return;
  const double cs = L.cs, ds = p.downsample, ov = p.overlap / 100;
  const bool cellMode = p.resolveMode != ResolveMode::Crossfade;
  const double procW = p.processLineWeight * ds;
  const double sigW = std::max(.4, p.processLineWeight * .6) * ds;
  for (const Link& l : L.links) {
    const double lp = linkDrawP(bc, L.cells[l.a].arrive, L.cells[l.b].arrive);
    if (lp <= 0) continue;
    double a = 1;
    if (rc.r > 0) {
      if (cellMode) {
        auto fa = [&](const LayoutCell& c) { return clamp01(stencilAlpha(cellResolveP(rc.r, c.arriveResolve), ov)); };
        a = std::min(fa(L.cells[l.a]), fa(L.cells[l.b]));
      } else {
        a = clamp01(stencilAlpha(rc.r, ov));
      }
    }
    if (a <= .01) continue;
    const float fa = (float)a;
    std::vector<Polyline> route(1);
    route[0].pts = partialRoute(l, lp);
    if (route[0].pts.size() < 2) continue;
    const double w = l.style == LinkStyle::Process ? procW : sigW;
    if (l.style == LinkStyle::Electrical) strokeButt(dashPolylines(route, cs * .22, cs * .14), w, fa, A, s);
    else strokeButt(route, w, fa, A, s);
    if (l.style == LinkStyle::Pneumatic) {  // pairs of 45-degree slashes along the drawn part
      std::vector<Polyline> ticks;
      const double step = cs * .8, hl = cs * .12;
      double acc = step * .5;
      const auto& pts = route[0].pts;
      for (size_t k = 1; k < pts.size(); ++k) {
        const Vec2 a0 = pts[k - 1], a1 = pts[k];
        const double sl = jsHypot(a1.x - a0.x, a1.y - a0.y);
        if (!(sl > 0)) continue;
        const double ux = (a1.x - a0.x) / sl, uy = (a1.y - a0.y) / sl;
        for (; acc < sl; acc += step)
          for (double o : {-.07, .07}) {
            const double px = a0.x + ux * (acc + o * cs), py = a0.y + uy * (acc + o * cs);
            const double ax = (ux + (-uy)) * .7071, ay = (uy + ux) * .7071;
            Polyline t;
            t.pts = {{px - ax * hl, py - ay * hl}, {px + ax * hl, py + ay * hl}};
            ticks.push_back(t);
          }
        acc -= sl;
      }
      if (!ticks.empty()) strokeButt(ticks, w, fa, A, s);
    }
    if (l.arrow && lp >= 1) {
      int k = 0;
      for (int i = 0; i < l.n - 1; ++i)
        if (l.seg[i] > l.seg[k]) k = i;
      const Vec2 a0 = l.P[k], a1 = l.P[k + 1];
      const double mx = (a0.x + a1.x) / 2, my = (a0.y + a1.y) / 2, an = std::atan2(a1.y - a0.y, a1.x - a0.x);
      const double z = std::max(3 * ds, cs * .2) * .6;
      Polyline tri;
      tri.closed = true;
      tri.pts = {{mx + std::cos(an) * z, my + std::sin(an) * z},
                 {mx + std::cos(an + 2.5) * z, my + std::sin(an + 2.5) * z},
                 {mx + std::cos(an - 2.5) * z, my + std::sin(an - 2.5) * z}};
      fillPolygons({tri}, fa, A, s);
    }
  }
}

void blitSprite(const Sprite& sp, const Atlas& at, double cx, double cy, double rot, double s, float alpha,
                AlphaPlane& A) {
  const double co = std::cos(rot), si = std::sin(rot);
  const double R = at.centre * s * 1.41421357 + 1;
  const int x0 = std::max(0, (int)std::floor(cx - R)), x1 = std::min(A.w, (int)std::ceil(cx + R));
  const int y0 = std::max(0, (int)std::floor(cy - R)), y1 = std::min(A.h, (int)std::ceil(cy + R));
  int lvl = 0;
  if (s < 1) lvl = (int)std::floor(std::log2(1 / s));
  const double inv = 1 / s;
  for (int y = y0; y < y1; ++y) {
    float* row = A.row(y);
    const double dy = y + 0.5 - cy;
    for (int x = x0; x < x1; ++x) {
      const double dx = x + 0.5 - cx;
      const double u = (co * dx + si * dy) * inv + at.centre;
      const double v = (-si * dx + co * dy) * inv + at.centre;
      const float c = sampleSprite(sp, lvl, u, v);
      if (c <= 0) continue;
      const float va = c * alpha;
      row[x] = row[x] + va * (1.f - row[x]);
    }
  }
}

void drawKey(const Layout& L, const Library& lib, const Params& p, const Look& look, ImageF& out) {
  const auto& r = L.ranking;
  if (r.empty()) return;
  const double ds = p.downsample, cw = 64 * ds, ch = 64 * ds, m = 16 * ds;
  const int n = (int)r.size(), cols = std::min(n, 10), rows = (n + cols - 1) / cols;
  const double x0 = m, y0 = out.h - m - rows * ch;
  AlphaPlane A(out.w, out.h);
  RasterScratch s;
  for (int i = 0; i < n; ++i) {
    const double cx = x0 + (i % cols + .5) * cw, cy = y0 + (i / cols + .5) * ch;
    drawSymbolVector(lib, lib.symbols[r[i].symbol], i, p.tagPrefix, 48 * ds, cx, cy,
                     std::max(1.3, p.lineWeight) * ds, 1.f, A, s);
  }
  for (int y = std::max(0, (int)y0); y < std::min(out.h, (int)std::ceil(y0 + rows * ch)); ++y)
    for (int x = std::max(0, (int)x0); x < std::min(out.w, (int)std::ceil(x0 + cols * cw)); ++x) {
      float* d = out.at(x, y);
      const float a = A.row(y)[x];
      d[0] = look.paper.r * (1 - a) + look.ink.r * a;
      d[1] = look.paper.g * (1 - a) + look.ink.g * a;
      d[2] = look.paper.b * (1 - a) + look.ink.b * a;
      d[3] = 1;
    }
}

}  // namespace

void toneInkPixel(const Look& look, const float in[3], float o[3]) {
  float r = in[0], g = in[1], b = in[2];
  if (look.lightInk) {
    // grayscale(.2) brightness(1.35) contrast(1.25), then screen the ink at 35%
    const float a = 1 - .2f;
    const float R = (.2126f + .7874f * a) * r + (.7152f - .7152f * a) * g + (.0722f - .0722f * a) * b;
    const float G = (.2126f - .2126f * a) * r + (.7152f + .2848f * a) * g + (.0722f - .0722f * a) * b;
    const float B = (.2126f - .2126f * a) * r + (.7152f - .7152f * a) * g + (.0722f + .9278f * a) * b;
    r = cl(R); g = cl(G); b = cl(B);
    r = cl(r * 1.35f); g = cl(g * 1.35f); b = cl(b * 1.35f);
    r = cl((r - .5f) * 1.25f + .5f); g = cl((g - .5f) * 1.25f + .5f); b = cl((b - .5f) * 1.25f + .5f);
    o[0] = r + .35f * (look.ink.r - r * look.ink.r);
    o[1] = g + .35f * (look.ink.g - g * look.ink.g);
    o[2] = b + .35f * (look.ink.b - b * look.ink.b);
  } else {
    // contrast(1.45) brightness(.72), then multiply the ink at 35%
    r = cl((r - .5f) * 1.45f + .5f); g = cl((g - .5f) * 1.45f + .5f); b = cl((b - .5f) * 1.45f + .5f);
    r = cl(r * .72f); g = cl(g * .72f); b = cl(b * .72f);
    o[0] = r * (1 - .35f + .35f * look.ink.r);
    o[1] = g * (1 - .35f + .35f * look.ink.g);
    o[2] = b * (1 - .35f + .35f * look.ink.b);
  }
}

void drawFrame(const Layout& L, const Atlas& at, const Library& lib, const ImageF& src, const Params& p,
               double frame, ImageF& out) {
  const int W = src.w, H = src.h;
  if (out.w != W || out.h != H) out = ImageF(W, H);
  const Look look = p.resolvedLook();
  const BuildClock bc = buildClock(p, frame);
  const ResolveClock rc = resolveClock(p, frame);
  const double ov = p.overlap / 100;
  const bool cellMode = p.resolveMode != ResolveMode::Crossfade;

  // 1. Paper, texture, source ghost.
  fillPaper(out, look, p);
  const double gA = p.sourceGhost / 100 * (1 - clamp01(rc.r * 3));
  if (gA > 0) {
    const float ga = (float)gA;
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        const float* sp = src.at(x, y);
        float* d = out.at(x, y);
        const float g = gray(sp), a = ga * sp[3];
        for (int c = 0; c < 3; ++c)
          d[c] = look.lightInk ? d[c] + a * g * (1 - d[c])   // screen
                               : d[c] * (1 - a + a * g);      // multiply
      }
  }

  // 2. Resolve layer.
  if (rc.r > 0) {
    if (!cellMode) {
      const float a = (float)sourceAlpha(rc.r, ov);
      if (a > 0)
        for (size_t i = 0; i < out.px.size(); ++i) out.px[i] += (src.px[i] - out.px[i]) * a;
    } else {
      const double cs = L.cs;
      for (int i = 0; i < (int)L.cells.size(); ++i) {
        const double a = sourceAlpha(cellResolveP(rc.r, L.cells[i].arriveResolve), ov);
        if (a <= 0) continue;
        const int q = i % L.cols, r = i / L.cols;
        const double xa = q * cs, xb = std::min((double)W, xa + cs), ya = r * cs, yb = std::min((double)H, ya + cs);
        for (int y = (int)std::floor(ya); y < (int)std::ceil(yb); ++y) {
          const double cy = std::min(yb, y + 1.0) - std::max(ya, (double)y);
          for (int x = (int)std::floor(xa); x < (int)std::ceil(xb); ++x) {
            const double cx = std::min(xb, x + 1.0) - std::max(xa, (double)x);
            const float w = (float)(a * cx * cy);
            const float* sp = src.at(x, y);
            float* d = out.at(x, y);
            for (int c = 0; c < 4; ++c) d[c] += (sp[c] - d[c]) * w;
          }
        }
      }
    }
  }

  // 3. Stencil layer: links, then symbols.
  AlphaPlane A(W, H);
  RasterScratch scratch;
  drawLinks(L, p, bc, rc, A, scratch);
  const double pop = p.popOvershoot / 100;
  for (int i = 0; i < (int)L.cells.size(); ++i) {
    const LayoutCell& c = L.cells[i];
    if (c.sym < 0) continue;
    const double bp = cellBuildP(bc, c.arrive);
    if (bp <= 0) continue;
    double a = buildAlpha(bp);
    const double s = buildScale(bp, pop) * c.hs / at.scaleMax * p.downsample;  // atlas is full resolution
    if (rc.r > 0) a *= clamp01(stencilAlpha(cellMode ? cellResolveP(rc.r, c.arriveResolve) : rc.r, ov));
    if (a <= .01 || s <= .001) continue;
    const auto& variants = at.sprites[c.sym];
    blitSprite(variants[c.variant % variants.size()], at, L.cx(i), L.cy(i), c.rot, s, (float)a, A);
  }

  // 4-5. Ink the stencil (photo through it, or flat) and composite.
  const bool photo = p.stencilInk == StencilInk::Photo;
  for (int y = 0; y < H; ++y) {
    const float* ar = A.row(y);
    for (int x = 0; x < W; ++x) {
      const float a = ar[x];
      if (a <= 0) continue;
      float col[3] = {look.ink.r, look.ink.g, look.ink.b};
      if (photo) toneInkPixel(look, src.at(x, y), col);
      float* d = out.at(x, y);
      for (int c = 0; c < 3; ++c) d[c] = d[c] * (1 - a) + col[c] * a;
      d[3] = d[3] * (1 - a) + a;
    }
  }

  if (p.showKey) drawKey(L, lib, p, look, out);
}

namespace {
// 64-bit hash of a byte run, four independent lanes of 8 bytes (a cache key,
// not cryptographic; about 1 ms for a 1080p float frame).
struct ByteHasher {
  uint64_t lane[4] = {0x9e3779b97f4a7c15ull, 0xc2b2ae3d27d4eb4full, 0x165667b19e3779f9ull, 0x27d4eb2f165667c5ull};
  static uint64_t mix(uint64_t h, uint64_t w) {
    h ^= w;
    h *= 0xff51afd7ed558ccdull;
    return h ^ (h >> 32);
  }
  void add(const uint8_t* b, size_t n) {
    size_t i = 0;
    for (; i + 32 <= n; i += 32)
      for (int k = 0; k < 4; ++k) {
        uint64_t w;
        std::memcpy(&w, b + i + 8 * k, 8);
        lane[k] = mix(lane[k], w);
      }
    for (; i < n; ++i) lane[0] = mix(lane[0], b[i]);
    lane[1] = mix(lane[1], n);
  }
  uint64_t done(uint64_t extra) const {
    uint64_t h = extra;
    for (uint64_t l : lane) h = mix(h * 1099511628211ull, l);
    return h;
  }
};
}  // namespace

uint64_t hashSource(const ImageF& src) {
  ByteHasher hs;
  hs.add((const uint8_t*)src.px.data(), src.px.size() * sizeof(float));
  return hs.done((uint64_t)src.w << 32 | (uint32_t)src.h);
}

uint64_t hashPixels(const PixelView& v) {
  ByteHasher hs;
  const size_t bpp = v.depth == PixelDepth::U8 ? 4 : v.depth == PixelDepth::U16 ? 8 : 16;
  for (int y = 0; y < v.h; ++y) hs.add((const uint8_t*)v.data + y * v.rowBytes, bpp * v.w);
  uint64_t extra = (uint64_t)v.w << 32 | (uint32_t)v.h;
  extra = extra * 31 + (uint64_t)v.depth * 7 + (uint64_t)v.order * 3 + (v.linear ? 1 : 0) + (v.premultiplied ? 2 : 0);
  float g = v.linearGamma, m = v.maxValue;
  uint32_t gb, mb;
  std::memcpy(&gb, &g, 4);
  std::memcpy(&mb, &m, 4);
  return hs.done(extra ^ ((uint64_t)gb << 32 | mb));
}

// ---------------------------------------------------------------- Engine

Engine::Engine(const Library& lib, size_t maxLayouts) : lib_(lib), maxLayouts_(maxLayouts) {}

void Engine::setCoverageOverride(std::vector<std::pair<std::string, double>> cov) {
  std::unique_lock<std::shared_mutex> lk(mu_);
  covOverride_ = std::move(cov);
  layouts_.clear();
  rankings_.clear();
}

std::vector<RankedSymbol> Engine::ranking(const Params& p) {
  uint64_t key;
  {
    Params k;
    k.lineWeight = p.lineWeight;
    k.tagPrefix = p.tagPrefix;
    k.famLines = p.famLines; k.famInstruments = p.famInstruments;
    k.famValves = p.famValves; k.famEquipment = p.famEquipment;
    key = layoutParamHash(k);
  }
  {
    std::shared_lock<std::shared_mutex> lk(mu_);
    auto it = rankings_.find(key);
    if (it != rankings_.end()) return it->second;
  }
  std::vector<RankedSymbol> r;
  {
    std::shared_lock<std::shared_mutex> lk(mu_);
    if (!covOverride_.empty()) r = rankSymbolsWith(lib_, p, covOverride_);
  }
  if (r.empty()) r = rankSymbols(lib_, p);
  std::unique_lock<std::shared_mutex> lk(mu_);
  rankings_.emplace(key, r);
  return r;
}

std::shared_ptr<const LumaGrid> Engine::grid(uint64_t sourceId, int w, int h, const Params& p, const ImageF* img,
                                             const std::function<ImageF()>* load) {
  uint64_t key = sourceId;
  for (double v : {p.cellSize, p.downsample, (double)w, (double)h}) {
    uint64_t b;
    std::memcpy(&b, &v, 8);
    key = (key ^ b) * 1099511628211ull;
  }
  {
    std::shared_lock<std::shared_mutex> lk(mu_);
    auto it = grids_.find(key);
    if (it != grids_.end()) {
      it->second->lastUse.store(++tick_);
      return it->second->grid;
    }
  }
  ImageF loaded;
  if (!img) {
    loaded = (*load)();
    img = &loaded;
  }
  const ImageF& src = *img;
  std::shared_ptr<const LumaGrid> g;
  if (p.downsample == 1.0) {
    g = std::make_shared<LumaGrid>(sampleLuma(src, p.cellPx()));
  } else {
    // Reduced resolution: the full-resolution cell grid (see layout()).
    const int fw = (int)std::lround(src.w / p.downsample), fh = (int)std::lround(src.h / p.downsample);
    g = std::make_shared<LumaGrid>(sampleLumaReduced(src, p.cellSize, p.downsample, fw, fh));
  }
  std::unique_lock<std::shared_mutex> lk(mu_);
  auto it = grids_.find(key);
  if (it != grids_.end()) return it->second->grid;
  if (grids_.size() >= 32) {
    auto victim = grids_.begin();
    for (auto i = grids_.begin(); i != grids_.end(); ++i)
      if (i->second->lastUse.load() < victim->second->lastUse.load()) victim = i;
    grids_.erase(victim);
  }
  auto e = std::make_unique<GridEntry>();
  e->grid = g;
  e->lastUse.store(++tick_);
  grids_.emplace(key, std::move(e));
  return g;
}

std::shared_ptr<const Layout> Engine::layout(const ImageF& src, uint64_t sourceId, const Params& p,
                                             const std::vector<SourceFrame>& neighbours) {
  // Neighbours identical to the current frame (a still) change nothing, so
  // they are dropped and the still shares its cache entry with no smoothing.
  std::vector<SourceFrame> nb;
  for (const auto& n : neighbours)
    if ((n.image || n.load) && n.id != sourceId && n.width() == src.w && n.height() == src.h) nb.push_back(n);
  uint64_t key = layoutParamHash(p) * 1099511628211ull ^ sourceId ^ ((uint64_t)src.w << 20 | (uint64_t)src.h);
  {
    // The temporal mean is order-independent: combine neighbour ids commutatively.
    uint64_t mix = 0;
    for (const auto& n : nb) mix += (n.id ^ 0x9e3779b97f4a7c15ull) * 0xff51afd7ed558ccdull;
    if (!nb.empty()) key = (key ^ mix) * 1099511628211ull;
  }
  {
    std::shared_lock<std::shared_mutex> lk(mu_);
    auto it = layouts_.find(key);
    if (it != layouts_.end()) {
      it->second->lastUse.store(++tick_);
      return it->second->layout;
    }
  }
  auto rank = ranking(p);
  std::shared_ptr<const LumaGrid> g = grid(sourceId, src.w, src.h, p, &src, nullptr);
  double band = 0;
  if (!nb.empty()) {
    std::vector<std::shared_ptr<const LumaGrid>> held;
    std::vector<const LumaGrid*> ptrs;
    for (const auto& n : nb) {
      held.push_back(grid(n.id, src.w, src.h, p, n.image, &n.load));
      ptrs.push_back(held.back().get());
    }
    // Moving footage only when some neighbour differs from this frame on the
    // grid; otherwise (a still re-rendered by the host) nothing changes.
    bool moving = false;
    for (const LumaGrid* q : ptrs) moving = moving || q->lum != g->lum;
    if (moving) {
      g = std::make_shared<LumaGrid>(stabiliseLuma(*g, ptrs));
      band = kToneBand;
    }
  }
  std::shared_ptr<Layout> lay;
  if (p.downsample == 1.0) {
    lay = std::make_shared<Layout>(buildLayout(*g, src.w, src.h, p, lib_, rank, band));
  } else {
    // Reduced resolution: solve on the full-resolution cell grid (positions
    // and choices as the full render), then scale the geometry to render pixels.
    const int fw = (int)std::lround(src.w / p.downsample), fh = (int)std::lround(src.h / p.downsample);
    Params pf = p;
    pf.downsample = 1.0;
    lay = std::make_shared<Layout>(buildLayout(*g, fw, fh, pf, lib_, rank, band));
    scaleLayout(*lay, p.downsample, src.w, src.h);
  }
  std::unique_lock<std::shared_mutex> lk(mu_);
  auto it = layouts_.find(key);
  if (it != layouts_.end()) return it->second->layout;  // another thread won
  if (layouts_.size() >= maxLayouts_) {
    auto victim = layouts_.begin();
    for (auto i = layouts_.begin(); i != layouts_.end(); ++i)
      if (i->second->lastUse.load() < victim->second->lastUse.load()) victim = i;
    layouts_.erase(victim);
  }
  auto e = std::make_unique<LayoutEntry>();
  e->layout = lay;
  e->lastUse.store(++tick_);
  layouts_.emplace(key, std::move(e));
  return lay;
}

std::shared_ptr<const Atlas> Engine::atlas(const Params& p) {
  const uint64_t key = atlasParamHash(p);
  {
    std::shared_lock<std::shared_mutex> lk(mu_);
    auto it = atlases_.find(key);
    if (it != atlases_.end()) return it->second;
  }
  auto at = buildAtlas(lib_, p);
  std::unique_lock<std::shared_mutex> lk(mu_);
  auto it = atlases_.find(key);
  if (it != atlases_.end()) return it->second;
  if (atlases_.size() >= 8) atlases_.clear();
  atlases_.emplace(key, at);
  return at;
}

Params clampCellCount(const Params& p, int w, int h, bool* clamped) {
  Params q = p;
  bool c = false;
  for (int guard = 0; guard < 64; ++guard) {
    const double cs = q.cellPx();
    const double cells = std::ceil(w / cs) * std::ceil(h / cs);
    if (cells <= kMaxCells) break;
    q.cellSize = std::max(q.cellSize * 1.01, std::sqrt((double)w * h / kMaxCells) / q.downsample);
    c = true;
  }
  if (clamped) *clamped = c;
  return q;
}

bool Engine::render(const ImageF& src, uint64_t sourceId, const Params& p0, double frame, ImageF& out,
                    const std::vector<SourceFrame>& neighbours) {
  bool clamped = false;
  const Params p = clampCellCount(p0, src.w, src.h, &clamped);
  auto lay = layout(src, sourceId, p, neighbours);
  auto at = atlas(p);
  drawFrame(*lay, *at, lib_, src, p, frame, out);
  return clamped;
}

void Engine::purge() {
  std::unique_lock<std::shared_mutex> lk(mu_);
  layouts_.clear();
  atlases_.clear();
  rankings_.clear();
  grids_.clear();
}

size_t Engine::cachedLayouts() const {
  std::shared_lock<std::shared_mutex> lk(mu_);
  return layouts_.size();
}

}  // namespace sr
