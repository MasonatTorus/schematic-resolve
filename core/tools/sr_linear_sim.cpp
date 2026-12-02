// sr_linear_sim: renders a frame the way the effect sees it in a linearized
// working space at 8 or 16 bpc. The display-referred source is decoded with a
// pure power (Rec.709 Gamma 2.4 when the working space is None) and quantised
// into a host buffer of that depth, imported, rendered, and exported back into
// the linear buffer, whose codes are written out. After Effects writes those
// codes as they are when the working space is None, so its frames compare
// with this tool's output directly (and with the cpu_ goldens through
// sr_compare --linear-a GAMMA).
//
//   sr_linear_sim SRC.png FRAME BITS GAMMA OUT.png [--point] [--set key=value]...
//
// GAMMA 0 is the sRGB curve (a linearized sRGB working space). --point reads
// 8-bit codes at their linear point instead of the middle of the display
// range they stand for (the import before 8-bit midpoints), for comparison.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "sr/image.h"
#include "sr/paramio.h"
#include "sr/render.h"

using namespace sr;

int main(int argc, char** argv) {
  ImageF src;
  std::string err;
  if (argc < 6 || !loadImageFile(argv[1], &src, &err)) {
    std::fprintf(stderr, "usage: sr_linear_sim SRC.png FRAME BITS(8|16) GAMMA OUT.png [--set key=value]...\n%s\n",
                 err.c_str());
    return 2;
  }
  const int frame = std::atoi(argv[2]), bits = std::atoi(argv[3]);
  const float gamma = (float)std::atof(argv[4]);
  Params p;
  bool point = false;
  for (int i = 6; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--point")) point = true;
    else if (!std::strcmp(argv[i], "--set") && i + 1 < argc) {
      if (!parseParamText(argv[++i], p, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
    }
  }
  if (bits != 8 && bits != 16) return 2;
  const float maxv = bits == 8 ? 255.f : 32768.f;  // After Effects' 16-bit white
  const auto disp = toRGBA8(src);
  const int w = src.w, h = src.h;
  std::vector<uint8_t> b8(bits == 8 ? (size_t)w * h * 4 : 0);
  std::vector<uint16_t> b16(bits == 16 ? (size_t)w * h * 4 : 0);
  auto put = [&](size_t i, float v) {
    if (bits == 8) b8[i] = (uint8_t)std::lround(v * maxv);
    else b16[i] = (uint16_t)std::lround(v * maxv);
  };
  auto get = [&](size_t i) { return (bits == 8 ? b8[i] : b16[i]) / maxv; };
  for (size_t i = 0; i < (size_t)w * h; ++i) {
    const float a = disp[i * 4 + 3] / 255.f;
    put(i * 4, a);  // ARGB, premultiplied, as After Effects
    for (int k = 0; k < 3; ++k) {
      const float d = disp[i * 4 + k] / 255.f;
      put(i * 4 + 1 + k, (gamma > 0 ? std::pow(d, gamma) : srgbToLinear(d)) * a);
    }
  }
  PixelView v;
  v.data = bits == 8 ? (void*)b8.data() : (void*)b16.data();
  v.w = w;
  v.h = h;
  v.rowBytes = (ptrdiff_t)w * 4 * (bits == 8 ? 1 : 2);
  v.depth = bits == 8 ? PixelDepth::U8 : PixelDepth::U16;
  v.maxValue = maxv;
  v.order = ChannelOrder::ARGB;
  v.premultiplied = true;
  v.linear = true;
  v.linearGamma = gamma;
  ImageF in;
  if (point && bits == 8) {
    // The same codes read as a 16-bit buffer whose white is 255: each code at
    // its linear point.
    std::vector<uint16_t> wide(b8.begin(), b8.end());
    PixelView pv = v;
    pv.data = wide.data();
    pv.rowBytes = (ptrdiff_t)w * 8;
    pv.depth = PixelDepth::U16;
    in = importPixels(pv);
  } else {
    in = importPixels(v);
  }
  Engine engine;
  ImageF out;
  engine.render(in, hashSource(in), p, frame, out);
  exportPixels(out, v);
  ImageF codes(w, h);  // the linear codes, straight alpha, as a file
  for (size_t i = 0; i < (size_t)w * h; ++i) {
    const float a = get(i * 4);
    for (int k = 0; k < 3; ++k) codes.px[i * 4 + k] = get(i * 4 + 1 + k);
    codes.px[i * 4 + 3] = a;
  }
  // codes.px is premultiplied by construction (ImageF convention).
  return savePng8(argv[5], codes, &err) ? 0 : (std::fprintf(stderr, "%s\n", err.c_str()), 1);
}
