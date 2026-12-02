// Frame tests: against the prototype's browser frames (tolerance, since a
// canvas rasteriser and fonts differ), against the core's own checked-in
// golden frames (1/255), determinism across threads, and bit depths.
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <thread>

#include "golden_io.h"
#include "sr/image.h"
#include "sr/render.h"
#include "test.h"

using namespace sr;

namespace {

struct FrameCase {
  std::string look, phase;
  int frame;
};

std::vector<FrameCase> manifestFrames() {
  std::vector<FrameCase> out;
  std::ifstream f(srtest::dataDir() + "/MANIFEST.txt");
  std::string line;
  while (std::getline(f, line)) {
    std::istringstream is(line);
    std::string kw;
    FrameCase c;
    if (is >> kw >> c.look >> c.phase >> c.frame && kw == "frame") out.push_back(c);
  }
  return out;
}

LookId lookOf(const std::string& s) {
  return s == "ink" ? LookId::DraftingInk : s == "blue" ? LookId::Blueprint : s == "torus" ? LookId::TorusOrange : LookId::Redline;
}

ImageF loadOrThrow(const std::string& path) {
  ImageF img;
  std::string err;
  if (!loadImageFile(path, &img, &err)) throw std::runtime_error(err + " (" + path + ")");
  return img;
}

struct DiffStats {
  double mean = 0;     // mean absolute difference per channel, 0..255
  int maxDiff = 0;     // worst channel difference, 0..255
  double over8 = 0;    // share of pixels with any channel off by more than 8/255
  double over32 = 0;   // ... more than 32/255
  double blurMean = 0; // mean abs difference after a 4x4 box average (structure, not edges)
};

DiffStats diff(const ImageF& a, const ImageF& b, const std::string& diffPng = "") {
  DiffStats s;
  auto A = toRGBA8(a), B = toRGBA8(b);
  const size_t n = (size_t)a.w * a.h;
  double sum = 0;
  size_t o8 = 0, o32 = 0;
  ImageF vis(a.w, a.h);
  for (size_t i = 0; i < n; ++i) {
    int m = 0;
    for (int c = 0; c < 3; ++c) {
      const int d = std::abs((int)A[i * 4 + c] - (int)B[i * 4 + c]);
      sum += d;
      m = std::max(m, d);
    }
    s.maxDiff = std::max(s.maxDiff, m);
    o8 += m > 8;
    o32 += m > 32;
    float* v = vis.px.data() + i * 4;
    v[0] = v[1] = v[2] = std::min(1.f, m / 64.f);
    v[3] = 1;
  }
  s.mean = sum / (n * 3);
  s.over8 = (double)o8 / n;
  s.over32 = (double)o32 / n;
  double bsum = 0;
  size_t bn = 0;
  for (int y = 0; y + 4 <= a.h; y += 4)
    for (int x = 0; x + 4 <= a.w; x += 4)
      for (int c = 0; c < 3; ++c) {
        double sa = 0, sb = 0;
        for (int yy = 0; yy < 4; ++yy)
          for (int xx = 0; xx < 4; ++xx) {
            const size_t k = ((size_t)(y + yy) * a.w + x + xx) * 4 + c;
            sa += A[k];
            sb += B[k];
          }
        bsum += std::fabs(sa - sb) / 16;
        ++bn;
      }
  s.blurMean = bsum / bn;
  if (!diffPng.empty()) savePng8(diffPng, vis, nullptr);
  return s;
}

Params frameParams(const std::string& look) {
  Params p;
  p.look = lookOf(look);
  return p;
}

}  // namespace

TEST(frames_close_to_prototype_canvas) {
  // Same layout as the prototype (its canvas coverages, its decoded source),
  // so differences are rasterisation only: Chrome's Skia vs our analytic AA,
  // bilinear sprite scaling vs our mip-mapped atlas, and lettering faces.
  GoldenLayout g;
  CHECK(readGoldenLayout(srtest::dataDir() + "/layout_photo_default.txt", &g));
  Engine engine;
  engine.setCoverageOverride(g.cov);
  ImageF src = loadOrThrow(srtest::dataDir() + "/src_photo.png");
  const uint64_t id = hashSource(src);
  for (auto& fc : manifestFrames()) {
    ImageF proto = loadOrThrow(srtest::dataDir() + "/proto_" + fc.look + "_" + fc.phase + ".png");
    ImageF ours;
    engine.render(src, id, frameParams(fc.look), fc.frame, ours);
    const std::string base = srtest::outDir() + "/vsproto_" + fc.look + "_" + fc.phase;
    savePng8(base + ".png", ours, nullptr);
    DiffStats d = diff(ours, proto, base + "_diff.png");
    std::printf("    %-5s %-7s f%-3d mean %.2f/255  4x4-mean %.2f/255  >8: %.2f%%  >32: %.2f%%  max %d\n", fc.look.c_str(),
                fc.phase.c_str(), fc.frame, d.mean, d.blurMean, d.over8 * 100, d.over32 * 100, d.maxDiff);
    // Gates (see core/README.md, "Golden tolerances"): the picture must agree
    // at the scale of a symbol (4x4 mean within 4/255) and on average per
    // pixel within 6/255; individual anti-aliased edge pixels may differ.
    CHECK_MSG(d.blurMean <= 4.0, fc.look << "/" << fc.phase << " 4x4 mean " << d.blurMean);
    CHECK_MSG(d.mean <= 6.0, fc.look << "/" << fc.phase << " mean " << d.mean);
    if (fc.phase == "end") CHECK_MSG(d.maxDiff <= 1, "end frame must be the source");
  }
}

TEST(cpu_golden_frames) {
  // The core's own reference frames (production coverage measurement). These
  // are what the GPU path and the AE shell must reproduce.
  Engine engine;
  ImageF src = loadOrThrow(srtest::dataDir() + "/src_photo.png");
  const uint64_t id = hashSource(src);
  int compared = 0;
  for (auto& fc : manifestFrames()) {
    ImageF ours;
    engine.render(src, id, frameParams(fc.look), fc.frame, ours);
    const std::string path = srtest::dataDir() + "/cpu_" + fc.look + "_" + fc.phase + ".png";
    if (srtest::updateGoldens()) {
      CHECK(savePng8(path, ours, nullptr));
      continue;
    }
    ImageF ref = loadOrThrow(path);
    DiffStats d = diff(ours, ref);
    CHECK_MSG(d.maxDiff <= 1, fc.look << "/" << fc.phase << " max channel diff " << d.maxDiff << "/255");
    ++compared;
  }
  if (!srtest::updateGoldens()) CHECK(compared == 12);
}

TEST(determinism_100_renders_16_threads) {
  Engine engine;
  ImageF src = loadOrThrow(srtest::dataDir() + "/src_photo.png");
  const uint64_t id = hashSource(src);
  const int frames[] = {30, 65, 98};
  for (int f : frames) {
    Params p;
    p.paperTexture = 40;  // exercise every hashed path
    p.resolveMode = f == 98 ? ResolveMode::Luma : ResolveMode::CellDissolve;
    engine.purge();
    std::atomic<int> next{0};
    std::vector<uint64_t> hashes(100);
    std::vector<std::thread> pool;
    for (int t = 0; t < 16; ++t)
      pool.emplace_back([&] {
        // Each thread uses its own engine half the time, the shared one otherwise,
        // so both cold and warm caches are covered.
        Engine local;
        ImageF out;
        for (int k; (k = next++) < 100;) {
          if (k % 2) local.render(src, id, p, f, out);
          else engine.render(src, id, p, f, out);
          hashes[k] = hashImage8(out);
        }
      });
    for (auto& t : pool) t.join();
    std::set<uint64_t> unique(hashes.begin(), hashes.end());
    CHECK_MSG(unique.size() == 1, "frame " << f << ": " << unique.size() << " distinct hashes");
    std::printf("    frame %d: 100 renders on 16 threads, hash %016llx\n", f, (unsigned long long)hashes[0]);
  }
}

TEST(bit_depths_render_the_same_frames) {
  ImageF src8 = loadOrThrow(srtest::dataDir() + "/src_photo.png");
  const int W = src8.w, H = src8.h;
  auto bytes = toRGBA8(src8);
  // Same pixels as 16 bpc (AE range 0..32768, ARGB) and 32 bpc float (BGRA).
  std::vector<uint16_t> b16((size_t)W * H * 4);
  std::vector<float> b32((size_t)W * H * 4);
  for (size_t i = 0; i < (size_t)W * H; ++i) {
    const uint8_t* s = &bytes[i * 4];
    const uint16_t c16[4] = {(uint16_t)std::lround(s[3] / 255.0 * 32768), (uint16_t)std::lround(s[0] / 255.0 * 32768),
                             (uint16_t)std::lround(s[1] / 255.0 * 32768), (uint16_t)std::lround(s[2] / 255.0 * 32768)};
    for (int c = 0; c < 4; ++c) b16[i * 4 + c] = c16[c];
    b32[i * 4 + 0] = s[2] / 255.f; b32[i * 4 + 1] = s[1] / 255.f; b32[i * 4 + 2] = s[0] / 255.f; b32[i * 4 + 3] = s[3] / 255.f;
  }
  PixelView v16{b16.data(), W, H, (ptrdiff_t)W * 8, PixelDepth::U16, ChannelOrder::ARGB, 32768.f, true, false};
  PixelView v32{b32.data(), W, H, (ptrdiff_t)W * 16, PixelDepth::F32, ChannelOrder::BGRA, 1.f, true, false};
  ImageF s16 = importPixels(v16), s32 = importPixels(v32);
  Engine engine;
  for (int f : {30, 65, 98}) {
    Params p;
    ImageF o8, o16, o32;
    engine.render(src8, hashSource(src8), p, f, o8);
    engine.render(s16, hashSource(s16), p, f, o16);
    engine.render(s32, hashSource(s32), p, f, o32);
    // Export through the host formats and back.
    std::vector<uint16_t> e16((size_t)W * H * 4);
    PixelView ev16 = v16;
    ev16.data = e16.data();
    exportPixels(o16, ev16);
    ImageF r16 = importPixels(ev16);
    DiffStats d16 = diff(o8, r16), d32 = diff(o8, o32);
    std::printf("    frame %d: 16 bpc max diff %d/255, 32 bpc max diff %d/255\n", f, d16.maxDiff, d32.maxDiff);
    CHECK_MSG(d16.maxDiff <= 1, "16 bpc frame " << f << " max " << d16.maxDiff);
    CHECK_MSG(d32.maxDiff <= 1, "32 bpc frame " << f << " max " << d32.maxDiff);
  }
}

TEST(linear_working_space_sources_render_the_same) {
  // A linearized working space hands the effect linear light: with the sRGB
  // curve (sRGB IEC61966-2.1, linearized) or a pure power (Rec.709 Gamma 2.4,
  // linearized). Imported with the matching curve, tone is display-referred
  // and the frame matches the 8-bit render; exported back, it round-trips.
  ImageF src8 = loadOrThrow(srtest::dataDir() + "/src_photo.png");
  const int W = src8.w, H = src8.h;
  auto bytes = toRGBA8(src8);
  Engine engine;
  Params p;
  ImageF ref;
  engine.render(src8, hashSource(src8), p, 65, ref);
  for (float gamma : {0.f, 2.4f}) {
    std::vector<float> lin((size_t)W * H * 4);
    for (size_t i = 0; i < (size_t)W * H; ++i)
      for (int c = 0; c < 4; ++c) {
        const float v = bytes[i * 4 + c] / 255.f;
        lin[i * 4 + c] = c == 3 ? v : gamma > 0 ? std::pow(v, gamma) : srgbToLinear(v);
      }
    PixelView v{lin.data(), W, H, (ptrdiff_t)W * 16, PixelDepth::F32, ChannelOrder::RGBA, 1.f, true, true};
    v.linearGamma = gamma;
    ImageF s = importPixels(v), o;
    engine.render(s, hashSource(s), p, 65, o);
    std::vector<float> back((size_t)W * H * 4);
    PixelView ev = v;
    ev.data = back.data();
    exportPixels(o, ev);
    ImageF r = importPixels(ev);
    DiffStats d = diff(ref, r);
    std::printf("    curve %s: max diff %d/255\n", gamma > 0 ? "gamma 2.4" : "sRGB", d.maxDiff);
    CHECK_MSG(d.maxDiff <= 1, "linear curve " << gamma << " max " << d.maxDiff);
  }
  // The wrong curve gives a different picture (the check above is not vacuous).
  std::vector<float> lin((size_t)W * H * 4);
  for (size_t i = 0; i < (size_t)W * H; ++i)
    for (int c = 0; c < 4; ++c) lin[i * 4 + c] = c == 3 ? bytes[i * 4 + c] / 255.f : std::pow(bytes[i * 4 + c] / 255.f, 2.4f);
  PixelView wrong{lin.data(), W, H, (ptrdiff_t)W * 16, PixelDepth::F32, ChannelOrder::RGBA, 1.f, true, true};
  ImageF s = importPixels(wrong), o;
  engine.render(s, hashSource(s), p, 65, o);
  CHECK(diff(ref, o).blurMean > 4.0);
}

TEST(linear_8bit_host_buffers_keep_their_tone) {
  // At 8 bpc a linearized working space hands the effect 8-bit linear codes,
  // which lose the darks (code 0 covers display 0 to about 0.1). Each code is
  // read as the middle of the display range it stands for, so the drawing
  // stays close to the display-referred render; reading it as its linear
  // point biased dark cells and changed their symbols (4x4 mean 2.3/255).
  ImageF src8 = loadOrThrow(srtest::dataDir() + "/src_photo.png");
  const int W = src8.w, H = src8.h;
  auto bytes = toRGBA8(src8);
  Engine engine;
  Params p;
  ImageF ref;
  engine.render(src8, hashSource(src8), p, 65, ref);
  for (float gamma : {0.f, 2.4f}) {
    std::vector<uint8_t> lin((size_t)W * H * 4);
    for (size_t i = 0; i < (size_t)W * H; ++i)
      for (int c = 0; c < 4; ++c) {
        const float v = bytes[i * 4 + c] / 255.f;
        lin[i * 4 + c] = (uint8_t)std::lround(255 * (c == 3 ? v : gamma > 0 ? std::pow(v, gamma) : srgbToLinear(v)));
      }
    PixelView v{lin.data(), W, H, (ptrdiff_t)W * 4, PixelDepth::U8, ChannelOrder::RGBA, 255.f, true, true};
    v.linearGamma = gamma;
    ImageF s = importPixels(v), o;
    engine.render(s, hashSource(s), p, 65, o);
    // Compared before the 8-bit linear output (whose own rounding is the
    // host's): the drawing the effect makes from those codes.
    DiffStats d = diff(ref, o);
    std::printf("    8-bit linear, curve %s: 4x4 mean %.2f/255, mean %.2f/255\n", gamma > 0 ? "gamma 2.4" : "sRGB",
                d.blurMean, d.mean);
    CHECK_MSG(d.blurMean <= 1.0, "8-bit linear curve " << gamma << " 4x4 mean " << d.blurMean);
  }
}

TEST(resolve_modes_and_end_state) {
  Engine engine;
  ImageF src = loadOrThrow(srtest::dataDir() + "/src_photo.png");
  const uint64_t id = hashSource(src);
  for (auto mode : {ResolveMode::CellDissolve, ResolveMode::Crossfade, ResolveMode::Luma}) {
    Params p;
    p.resolveMode = mode;
    ImageF end, mid, before;
    engine.render(src, id, p, p.resolveStart + p.resolveDuration, end);
    CHECK(diff(end, src).maxDiff <= 1);  // fully resolved = the source
    engine.render(src, id, p, p.resolveStart, before);
    engine.render(src, id, p, p.resolveStart + p.resolveDuration / 2, mid);
    const double dBefore = diff(before, src).mean, dMid = diff(mid, src).mean;
    CHECK_MSG(dMid < dBefore, "resolve moves toward the source");
  }
  // Frame 0, before anything arrives: paper plus the ghost only.
  Params p;
  ImageF f0;
  engine.render(src, id, p, -1, f0);
  const float* px = f0.at(640, 360);
  CHECK(px[3] == 1.f);
}

TEST(flat_ink_and_all_looks_render) {
  Engine engine;
  ImageF src = loadOrThrow(srtest::dataDir() + "/src_photo.png");
  const uint64_t id = hashSource(src);
  std::set<uint64_t> hashes;
  for (auto look : {LookId::DraftingInk, LookId::Blueprint, LookId::TorusOrange, LookId::Redline, LookId::Custom}) {
    for (auto ink : {StencilInk::Photo, StencilInk::Flat}) {
      Params p;
      p.look = look;
      p.stencilInk = ink;
      p.customPaper = rgbFromHex(0x202830);
      p.customInk = rgbFromHex(0x9fe0a0);
      ImageF out;
      engine.render(src, id, p, 65, out);
      hashes.insert(hashImage8(out));
    }
  }
  CHECK(hashes.size() == 10);
}

ImageF boxDown(const ImageF& src, int n) {
  ImageF o(src.w / n, src.h / n);
  for (int y = 0; y < o.h; ++y)
    for (int x = 0; x < o.w; ++x)
      for (int c = 0; c < 4; ++c) {
        float s = 0;
        for (int j = 0; j < n; ++j)
          for (int i = 0; i < n; ++i) s += src.at(x * n + i, y * n + j)[c];
        o.at(x, y)[c] = s / (n * n);
      }
  return o;
}

TEST(downsample_matches_full_render_scaled) {
  // Half and Quarter must look like the full render scaled down (spec):
  // the layout is solved on the full-resolution cell grid whatever the
  // render resolution, and the drawing keeps full-resolution coverage.
  ImageF src = loadOrThrow(srtest::dataDir() + "/src_photo.png");
  Engine engine;
  Params full;
  for (int n : {2, 4}) {
    ImageF small = boxDown(src, n);
    Params ps;
    ps.downsample = 1.0 / n;
    auto la = engine.layout(src, hashSource(src), full);
    auto lb = engine.layout(small, hashSource(small), ps);
    CHECK(la->cols == lb->cols && la->rows == lb->rows);
    int same = 0;
    for (size_t i = 0; i < std::min(la->cells.size(), lb->cells.size()); ++i) same += la->cells[i].sym == lb->cells[i].sym;
    const double share = la->cells.empty() ? 0 : (double)same / la->cells.size();
    // Same cells, choices and links as the full render, geometry scaled.
    CHECK_MSG(share == 1.0, "1/" << n << " same symbol share " << share);
    CHECK(la->links.size() == lb->links.size());
    CHECK(std::fabs(lb->cs * n - la->cs) < 1e-9);
    for (int f : {30, 65, 98}) {
      ImageF a, b;
      engine.render(src, hashSource(src), full, f, a);
      engine.render(small, hashSource(small), ps, f, b);
      DiffStats d = diff(boxDown(a, n), b, srtest::outDir() + "/downsample_" + std::to_string(n) + "_f" + std::to_string(f) + "_diff.png");
      std::printf("    1/%d f%-3d same symbol in %.2f%% of cells, links %zu vs %zu; 4x4 mean %.2f/255, mean %.2f/255\n", n,
                  f, share * 100, la->links.size(), lb->links.size(), d.blurMean, d.mean);
      CHECK_MSG(d.blurMean <= 4.0, "1/" << n << " frame " << f << " 4x4 mean " << d.blurMean);
    }
  }
}

TEST(cover_fit_scales_and_centres) {
  ImageF a(4, 2);
  for (int x = 0; x < 4; ++x)
    for (int y = 0; y < 2; ++y) a.at(x, y)[0] = (float)x, a.at(x, y)[3] = 1;
  ImageF b = coverFit(a, 2, 2);  // scale 1, crop the middle two columns
  CHECK(b.w == 2 && b.h == 2);
  CHECK_NEAR(b.at(0, 0)[0], 1, 1e-6);
  CHECK_NEAR(b.at(1, 1)[0], 2, 1e-6);
  ImageF c = coverFit(a, 8, 4);  // scale 2
  CHECK(c.w == 8 && c.at(7, 3)[3] == 1.f);
}

TEST(layout_cache_is_bounded_lru) {
  Engine engine(Library::builtin(), 4);
  ImageF src(64, 36);
  for (auto& v : src.px) v = 0.5f;
  Params p;
  for (uint32_t s = 0; s < 10; ++s) {
    p.seed = s;
    engine.layout(src, 1, p);
  }
  CHECK(engine.cachedLayouts() == 4);
  auto a = engine.layout(src, 1, p);
  auto b = engine.layout(src, 1, p);
  CHECK(a.get() == b.get());
}

TEST(cell_count_is_clamped_at_250k) {
  Params p;
  p.cellSize = 4;
  bool clamped = false;
  Params q = clampCellCount(p, 3840, 2160, &clamped);  // 4K at 4 px = 518,400 cells
  CHECK(clamped);
  CHECK(std::ceil(3840 / q.cellPx()) * std::ceil(2160 / q.cellPx()) <= kMaxCells);
  Params r = clampCellCount(Params(), 3840, 2160, &clamped);
  CHECK(!clamped && r.cellSize == 20);
}

TEST(cpu_performance_1080p) {
  // Spec target: 1080p, defaults, CPU path <= 150 ms on an M2 Pro.
  ImageF src = loadOrThrow(srtest::dataDir() + "/src_photo.png");
  ImageF big(1920, 1080);
  for (int y = 0; y < 1080; ++y)
    for (int x = 0; x < 1920; ++x) {
      const float* s = src.at(std::min(1279, x * 2 / 3), std::min(719, y * 2 / 3));
      for (int c = 0; c < 4; ++c) big.at(x, y)[c] = s[c];
    }
  Engine engine;
  Params p;
  const uint64_t id = hashSource(big);
  auto t0 = std::chrono::steady_clock::now();
  engine.layout(big, id, p);
  engine.atlas(p);
  auto t1 = std::chrono::steady_clock::now();
  double worst = 0;
  ImageF out;
  for (int f : {30, 65, 98}) {
    auto a = std::chrono::steady_clock::now();
    engine.render(big, id, p, f, out);
    auto b = std::chrono::steady_clock::now();
    worst = std::max(worst, std::chrono::duration<double, std::milli>(b - a).count());
  }
  const double layoutMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
  std::printf("    1080p: layout+atlas %.1f ms, worst draw %.1f ms (single thread)\n", layoutMs, worst);
  // The budget is for the reference machine; shared CI runners (CI set) only
  // report the time, since their speed varies from run to run.
  if (std::getenv("CI")) {
    std::printf("    CI: timing reported, 150 ms budget not checked\n");
    return;
  }
  CHECK(layoutMs + worst <= 150);
}
