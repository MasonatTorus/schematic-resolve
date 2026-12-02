// Compares two image files and prints difference statistics in 8-bit units.
// Used to check After Effects renders against the cpu_ goldens.
//
//   sr_compare A.png B.png [--box N] [--linear-a GAMMA] [--linear-b GAMMA] [--diff OUT.png]
//
// --box N box-filters B down by N (for checking Half / Quarter renders
// against the full-resolution frame). --linear-a GAMMA treats A's colour as
// linear light with a pure power curve (GAMMA "srgb": the sRGB curve) and
// encodes it to display values first (After Effects writes linear frames when a linearized working space
// has no profile to convert to). --linear-b GAMMA goes the other way: B's
// colour is decoded with the power and rounded to 8-bit codes, to compare a
// linear 8-bit frame with a display-referred reference in the frame's own
// terms (one code in the darks is many display levels). Both images are compared as straight
// RGBA; 16-bit PNGs are read at 8 bits.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "sr/image.h"

using namespace sr;

static std::vector<float> straight255(const ImageF& im) {
  auto b = toRGBA8(im);
  return std::vector<float>(b.begin(), b.end());
}

static std::vector<float> boxDown(const std::vector<float>& p, int w, int h, int n, int* ow, int* oh) {
  *ow = w / n; *oh = h / n;
  std::vector<float> o((size_t)*ow * *oh * 4, 0.f);
  for (int y = 0; y < *oh; ++y)
    for (int x = 0; x < *ow; ++x)
      for (int c = 0; c < 4; ++c) {
        double s = 0;
        for (int j = 0; j < n; ++j)
          for (int i = 0; i < n; ++i) s += p[(((size_t)(y * n + j) * w) + x * n + i) * 4 + c];
        o[((size_t)y * *ow + x) * 4 + c] = (float)(s / (n * n));
      }
  return o;
}

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: sr_compare A.png B.png [--box N] [--linear-a GAMMA] [--linear-b GAMMA] [--diff OUT.png]\n");
    return 2;
  }
  int box = 1;
  double linearA = 0, linearB = 0;
  std::string diffPath;
  for (int i = 3; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--box") && i + 1 < argc) box = std::atoi(argv[++i]);
    else if (!std::strcmp(argv[i], "--diff") && i + 1 < argc) diffPath = argv[++i];
    else if (!std::strcmp(argv[i], "--linear-a") && i + 1 < argc) linearA = !std::strcmp(argv[++i], "srgb") ? -1 : std::atof(argv[i]);
    else if (!std::strcmp(argv[i], "--linear-b") && i + 1 < argc) linearB = !std::strcmp(argv[++i], "srgb") ? -1 : std::atof(argv[i]);
  }
  ImageF a, b;
  std::string err;
  if (!loadImageFile(argv[1], &a, &err) || !loadImageFile(argv[2], &b, &err)) {
    std::fprintf(stderr, "%s\n", err.c_str());
    return 2;
  }
  auto pa = straight255(a);
  if (linearA != 0)
    for (size_t i = 0; i < pa.size(); ++i)
      if (i % 4 != 3) pa[i] = (float)std::round(255.0 * (linearA > 0 ? std::pow(pa[i] / 255.0, 1 / linearA) : linearToSrgb(pa[i] / 255.f)));
  auto pb = straight255(b);
  if (linearB != 0)
    for (size_t i = 0; i < pb.size(); ++i)
      if (i % 4 != 3) pb[i] = (float)std::round(255.0 * (linearB > 0 ? std::pow(pb[i] / 255.0, linearB) : srgbToLinear(pb[i] / 255.f)));
  int bw = b.w, bh = b.h;
  if (box > 1) pb = boxDown(pb, b.w, b.h, box, &bw, &bh);
  if (a.w != bw || a.h != bh) {
    std::printf("SIZE %dx%d vs %dx%d\n", a.w, a.h, bw, bh);
    return 1;
  }
  const int w = a.w, h = a.h;
  double sum = 0;
  float maxd = 0;
  size_t over8 = 0, over32 = 0, n = (size_t)w * h * 4;
  std::vector<float> d(n);
  for (size_t i = 0; i < n; ++i) {
    d[i] = std::fabs(pa[i] - pb[i]);
    sum += d[i];
    maxd = std::max(maxd, d[i]);
    over8 += d[i] > 8;
    over32 += d[i] > 32;
  }
  // 4x4 block mean of the signed difference: agreement at the scale of a symbol.
  double blur = 0;
  size_t blocks = 0;
  for (int y = 0; y + 4 <= h; y += 4)
    for (int x = 0; x + 4 <= w; x += 4)
      for (int c = 0; c < 4; ++c) {
        double s = 0;
        for (int j = 0; j < 4; ++j)
          for (int i = 0; i < 4; ++i) {
            size_t k = (((size_t)(y + j) * w) + x + i) * 4 + c;
            s += pa[k] - pb[k];
          }
        blur += std::fabs(s / 16);
        ++blocks;
      }
  // Mean RGB level of each image: a tone shift shows here even when edges differ.
  double la = 0, lb = 0;
  for (size_t i = 0; i < n; i += 4)
    for (int c = 0; c < 3; ++c) { la += pa[i + c]; lb += pb[i + c]; }
  la /= (n / 4) * 3.0;
  lb /= (n / 4) * 3.0;
  std::printf("mean %.3f  4x4-mean %.3f  >8 %.3f%%  >32 %.3f%%  max %.1f  level %.2f vs %.2f\n", sum / n,
              blocks ? blur / blocks : 0.0, 100.0 * over8 / n, 100.0 * over32 / n, maxd, la, lb);
  if (!diffPath.empty()) {
    ImageF out(w, h);
    for (size_t i = 0; i < (size_t)w * h; ++i) {
      float m = std::max({d[i * 4], d[i * 4 + 1], d[i * 4 + 2], d[i * 4 + 3]});
      float v = std::min(1.f, m / 32.f);
      out.px[i * 4] = out.px[i * 4 + 1] = out.px[i * 4 + 2] = v;
      out.px[i * 4 + 3] = 1.f;
    }
    savePng8(diffPath, out, nullptr);
  }
  return 0;
}
