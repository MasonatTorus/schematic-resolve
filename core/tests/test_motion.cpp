// Moving footage (spec, Motion footage): a synthetic clip of a static picture
// with per-frame noise and a moving edge. Static areas must not flicker
// between symbols; the moving edge must still update every frame; each frame
// must be a pure function of its inputs (any render order, any thread).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <thread>

#include "sr/hash.h"
#include "sr/render.h"
#include "test.h"

using namespace sr;

namespace {

constexpr int kW = 480, kH = 270;
constexpr int kBandTop = 90, kBandBottom = 180;  // rows the moving bar crosses
constexpr int kFrames = 48;

// Deterministic Gaussian-ish noise from a hash: frame, position, layer.
double gauss(uint32_t f, uint32_t i, uint32_t layer) {
  double s = 0;
  for (uint32_t k = 0; k < 4; ++k) s += hash3(0x5eed + layer, i, f * 8 + k) / 4294967296.0;
  return (s - 2) * std::sqrt(3.0);  // sum of 4 uniforms, unit variance
}

// The noise-free picture at frame f (a still part plus the moving bar).
double clean(int x, int y, int f) {
  // Smooth gradients and flat patches so tones sit everywhere, including on
  // the layout's decision boundaries.
  double v = .15 + .7 * x / (kW - 1.0);
  v += .12 * std::sin(y * .045) * std::cos(x * .03);
  if (x > 300 && x < 420 && y > 20 && y < 70) v = .42;
  if (x > 40 && x < 160 && y > 200 && y < 250) v = .73;
  v += .04 * (hash3(7, (uint32_t)(y * kW + x), 1) / 4294967296.0 - .5);  // fixed grain
  // A dark bar moving right 6 px per frame inside the band, with a soft edge.
  if (y >= kBandTop && y < kBandBottom) {
    const double left = 20 + 6.0 * f, d = x - left;
    if (d > 0 && d < 90) v = .08 + .02 * std::sin(y * .2);
  }
  return std::min(1.0, std::max(0.0, v));
}

// Frame f as footage: the picture plus temporal noise that is block-correlated
// (as compressed video) and per pixel.
ImageF frameAt(int f) {
  ImageF im(kW, kH);
  for (int y = 0; y < kH; ++y)
    for (int x = 0; x < kW; ++x) {
      double v = clean(x, y, f);
      v += .025 * gauss((uint32_t)(f + 1000), (uint32_t)((y / 4) * 1000 + x / 4), 2);
      v += .03 * gauss((uint32_t)(f + 1000), (uint32_t)(y * kW + x), 3);
      const float g = (float)std::min(1.0, std::max(0.0, v));
      float* p = im.at(x, y);
      p[0] = p[1] = p[2] = g;
      p[3] = 1;
    }
  return im;
}

struct Clip {
  std::vector<ImageF> img;  // frames -4 .. kFrames+4
  std::vector<uint64_t> id;
  const ImageF& at(int f) const { return img[f + 4]; }
  uint64_t idAt(int f) const { return id[f + 4]; }
};

const Clip& clip() {
  static Clip c = [] {
    Clip c;
    for (int f = -4; f < kFrames + 5; ++f) {
      c.img.push_back(frameAt(f));
      c.id.push_back(hashSource(c.img.back()));
    }
    return c;
  }();
  return c;
}

Params clipParams() {
  Params p;
  p.cellSize = 10;  // 48 x 27 cells
  return p;
}

std::vector<SourceFrame> neighbours(int f, const std::vector<int>& offsets) {
  std::vector<SourceFrame> n;
  for (int o : offsets) n.push_back({&clip().at(f + o), clip().idAt(f + o)});
  return n;
}

struct Flicker {
  double staticShare = 0;  // static-area cells whose symbol changes frame to frame
  double movingShare = 0;  // cells whose clean picture changed that also changed symbol
};

bool staticRow(int r, double cs) {
  // Rows clear of the band by a cell (the Sobel reaches one cell).
  return (r + 2) * cs <= kBandTop || (r - 1) * cs >= kBandBottom;
}

Flicker measure(const std::vector<int>& offsets) {
  Engine engine;
  const Params p = clipParams();
  std::vector<std::shared_ptr<const Layout>> lay;
  for (int f = 0; f < kFrames; ++f)
    lay.push_back(engine.layout(clip().at(f), clip().idAt(f), p, neighbours(f, offsets)));
  size_t sN = 0, sChanged = 0, mN = 0, mChanged = 0;
  const Layout& L0 = *lay[0];
  for (int f = 0; f + 1 < kFrames; ++f) {
    const Layout &A = *lay[f], &B = *lay[f + 1];
    for (int i = 0; i < (int)A.cells.size(); ++i) {
      const bool changed = A.cells[i].sym != B.cells[i].sym || A.cells[i].rot != B.cells[i].rot;
      const int q = i % L0.cols, r = i / L0.cols;
      if (staticRow(r, L0.cs)) {
        ++sN;
        sChanged += changed;
        continue;
      }
      // Cells the bar's leading or trailing edge crossed between f and f+1.
      const double x0 = q * L0.cs, x1 = x0 + L0.cs;
      const double cy = r * L0.cs + L0.cs / 2;
      if (cy < kBandTop + 5 || cy > kBandBottom - 5) continue;
      bool crossed = false;
      for (double e : {20 + 6.0 * f, 110 + 6.0 * f})
        if (x0 < e + 6 && x1 > e) crossed = true;
      if (!crossed) continue;
      ++mN;
      mChanged += changed;
    }
  }
  Flicker fl;
  fl.staticShare = sN ? (double)sChanged / sN : 0;
  fl.movingShare = mN ? (double)mChanged / mN : 0;
  return fl;
}

}  // namespace

TEST(motion_static_areas_do_not_flicker) {
  struct Variant {
    const char* name;
    std::vector<int> offsets;
  };
  const std::vector<int> chosen(std::begin(kTemporalOffsets), std::end(kTemporalOffsets));
  const std::vector<Variant> variants = {
      {"current frame only (before)", {}},
      {"t-1, t+1", {-1, 1}},
      {"t-2..t+2 (shipped)", chosen},
      {"t-4..t+4, 8 neighbours", {-4, -3, -2, -1, 1, 2, 3, 4}},
  };
  std::vector<Flicker> res;
  for (const auto& v : variants) {
    res.push_back(measure(v.offsets));
    std::printf("    %-30s static cells changing symbol %.2f%%/frame, moving-edge cells updating %.1f%%\n", v.name,
                res.back().staticShare * 100, res.back().movingShare * 100);
  }
  const Flicker &before = res[0], &after = res[2];
  CHECK_MSG(before.staticShare > 0.02, "the clip must flicker without smoothing: " << before.staticShare);
  CHECK_MSG(after.staticShare <= before.staticShare / 3, "static flicker " << before.staticShare << " -> " << after.staticShare);
  // The picture still changes where it changes.
  CHECK_MSG(after.movingShare >= before.movingShare * 0.9, "moving " << before.movingShare << " -> " << after.movingShare);
}

TEST(motion_frames_are_pure_functions_of_their_inputs) {
  const Params p = clipParams();
  const std::vector<int> off(std::begin(kTemporalOffsets), std::end(kTemporalOffsets));
  // Reference: in order, one engine.
  Engine a;
  std::vector<uint64_t> ref;
  ImageF out;
  for (int f = 0; f < kFrames; ++f) {
    a.render(clip().at(f), clip().idAt(f), p, 60, out, neighbours(f, off));
    ref.push_back(hashImage8(out));
  }
  // Shuffled order over 8 threads sharing one engine (Multi-Frame Rendering).
  std::vector<int> order(kFrames);
  for (int f = 0; f < kFrames; ++f) order[f] = f;
  std::shuffle(order.begin(), order.end(), std::mt19937(12345));
  Engine b(Library::builtin(), 8);  // small cache: entries are evicted and rebuilt
  std::vector<uint64_t> got(kFrames, 0);
  std::vector<std::thread> th;
  for (int t = 0; t < 8; ++t)
    th.emplace_back([&, t] {
      ImageF o;
      for (int k = t; k < kFrames; k += 8) {
        const int f = order[k];
        b.render(clip().at(f), clip().idAt(f), p, 60, o, neighbours(f, off));
        got[f] = hashImage8(o);
      }
    });
  for (auto& t : th) t.join();
  int same = 0;
  for (int f = 0; f < kFrames; ++f) same += got[f] == ref[f];
  CHECK_MSG(same == kFrames, same << " of " << kFrames << " frames identical");
  // Neighbours given in another order give the same frame.
  std::vector<int> rev(off.rbegin(), off.rend());
  Engine c;
  c.render(clip().at(10), clip().idAt(10), p, 60, out, neighbours(10, rev));
  CHECK(hashImage8(out) == ref[10]);
}

TEST(motion_still_source_is_unchanged_by_neighbours) {
  // A still: every neighbour is the same frame, so the layout is the
  // unsmoothed one (same cache entry, same bits).
  Engine e;
  const Params p = clipParams();
  const ImageF& s = clip().at(5);
  const uint64_t id = clip().idAt(5);
  auto plain = e.layout(s, id, p);
  std::vector<SourceFrame> same(4, SourceFrame{&s, id});
  CHECK(e.layout(s, id, p, same).get() == plain.get());
  // Distinct copies of identical pixels (a host that re-renders a still) give
  // the same choices bit for bit.
  ImageF copy = s;
  Engine e2;
  std::vector<SourceFrame> copies(4, SourceFrame{&copy, id ^ 1});
  auto sm = e2.layout(s, id, p, copies);
  bool eq = sm->cells.size() == plain->cells.size() && sm->links.size() == plain->links.size();
  for (size_t i = 0; eq && i < sm->cells.size(); ++i)
    eq = sm->cells[i].sym == plain->cells[i].sym && sm->cells[i].lum == plain->cells[i].lum &&
         sm->cells[i].rot == plain->cells[i].rot;
  CHECK(eq);
}

TEST(motion_neighbours_load_only_when_not_sampled) {
  // Hosts pass neighbours as a size and a loader: the engine converts a frame
  // only the first time it needs that frame's grid, and the result equals
  // passing the images.
  const Params p = clipParams();
  const std::vector<int> off(std::begin(kTemporalOffsets), std::end(kTemporalOffsets));
  Engine e;
  int loads = 0;
  auto lazy = [&](int f) {
    std::vector<SourceFrame> n;
    for (int o : off) {
      SourceFrame s;
      s.id = clip().idAt(f + o);
      s.w = kW;
      s.h = kH;
      s.load = [&loads, f, o]() {
        ++loads;
        return clip().at(f + o);
      };
      n.push_back(s);
    }
    return n;
  };
  Engine ref;
  bool same = true;
  for (int f = 4; f < 14; ++f) {
    auto a = e.layout(clip().at(f), clip().idAt(f), p, lazy(f));
    auto b = ref.layout(clip().at(f), clip().idAt(f), p, neighbours(f, off));
    for (size_t i = 0; i < a->cells.size(); ++i) same = same && a->cells[i].sym == b->cells[i].sym && a->cells[i].lum == b->cells[i].lum;
  }
  CHECK(same);
  // Ten frames in order: the first loads its four neighbours, every later
  // frame one (t+2); t-2, t-1 and t+1 were sampled already (as neighbour or
  // as current frame).
  CHECK_MSG(loads == 4 + 9, loads << " loads");
}
