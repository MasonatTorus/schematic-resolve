#include "sr/image.h"

#include <algorithm>
#include <cmath>
#include <cstring>


namespace sr {

float srgbToLinear(float v) {
  return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}
float linearToSrgb(float v) {
  if (v <= 0.f) return 0.f;
  return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f;
}

namespace {
inline float encode(float v, float gamma) {
  if (gamma > 0) return v <= 0.f ? 0.f : std::pow(v, 1 / gamma);
  return linearToSrgb(v);
}
inline float decode(float v, float gamma) {
  if (gamma > 0) return v <= 0.f ? 0.f : std::pow(v, gamma);
  return srgbToLinear(v);
}
void orderIdx(ChannelOrder o, int idx[4]) {  // idx[c] = position of r,g,b,a
  switch (o) {
    case ChannelOrder::RGBA: idx[0] = 0; idx[1] = 1; idx[2] = 2; idx[3] = 3; break;
    case ChannelOrder::ARGB: idx[0] = 1; idx[1] = 2; idx[2] = 3; idx[3] = 0; break;
    case ChannelOrder::BGRA: idx[0] = 2; idx[1] = 1; idx[2] = 0; idx[3] = 3; break;
  }
}
}  // namespace

ImageF importPixels(const PixelView& v) {
  ImageF img(v.w, v.h);
  img.sourceBits = v.depth == PixelDepth::U8 ? 8 : v.depth == PixelDepth::U16 ? 16 : 32;
  img.sourceLinear = v.linear;
  int idx[4];
  orderIdx(v.order, idx);
  for (int y = 0; y < v.h; ++y) {
    const uint8_t* row = (const uint8_t*)v.data + y * v.rowBytes;
    for (int x = 0; x < v.w; ++x) {
      float c[4];
      for (int k = 0; k < 4; ++k) {
        const int s = x * 4 + idx[k];
        switch (v.depth) {
          case PixelDepth::U8: c[k] = row[s] / v.maxValue; break;
          case PixelDepth::U16: c[k] = ((const uint16_t*)row)[s] / v.maxValue; break;
          case PixelDepth::F32: c[k] = ((const float*)row)[s]; break;
        }
      }
      float a = std::max(0.f, std::min(1.f, c[3]));
      float r = c[0], g = c[1], b = c[2];
      if (v.linear && v.depth == PixelDepth::U8) {
        // An 8-bit linear code stands for every display value that rounds to
        // it, a wide range in the darks (code 0 covers display 0 to about
        // 0.1). Take the middle of that range in display terms, not its
        // linear point, so dark areas keep their tone on average.
        const float q = 0.5f / v.maxValue, pa = v.premultiplied ? a : 1.f;
        float* ch[3] = {&r, &g, &b};
        for (float* x : ch) {
          if (pa <= 0) { *x = 0; continue; }
          const float lo = std::max(0.f, *x - q) / pa, hi = std::min(pa, *x + q) / pa;
          *x = 0.5f * (encode(lo, v.linearGamma) + encode(hi, v.linearGamma));
        }
      } else {
        if (v.premultiplied && a > 0) { r /= a; g /= a; b /= a; }
        if (v.linear) { r = encode(r, v.linearGamma); g = encode(g, v.linearGamma); b = encode(b, v.linearGamma); }
      }
      float* d = img.at(x, y);
      d[0] = r * a; d[1] = g * a; d[2] = b * a; d[3] = a;
    }
  }
  return img;
}

void exportPixels(const ImageF& img, const PixelView& v) {
  int idx[4];
  orderIdx(v.order, idx);
  for (int y = 0; y < v.h; ++y) {
    uint8_t* row = (uint8_t*)v.data + y * v.rowBytes;
    for (int x = 0; x < v.w; ++x) {
      const float* s = img.at(x, y);
      float a = s[3], r = s[0], g = s[1], b = s[2];
      if (!v.premultiplied || v.linear) {
        if (a > 0) { r /= a; g /= a; b /= a; }
        if (v.linear) { r = decode(r, v.linearGamma); g = decode(g, v.linearGamma); b = decode(b, v.linearGamma); }
        if (v.premultiplied) { r *= a; g *= a; b *= a; }
      }
      const float c[4] = {r, g, b, a};
      for (int k = 0; k < 4; ++k) {
        const int d = x * 4 + idx[k];
        switch (v.depth) {
          case PixelDepth::U8:
            row[d] = (uint8_t)std::lround(std::max(0.f, std::min(1.f, c[k])) * v.maxValue);
            break;
          case PixelDepth::U16:
            ((uint16_t*)row)[d] = (uint16_t)std::lround(std::max(0.f, std::min(1.f, c[k])) * v.maxValue);
            break;
          case PixelDepth::F32: ((float*)row)[d] = c[k]; break;
        }
      }
    }
  }
}

ImageF coverFit(const ImageF& src, int w, int h) {
  if (src.w == w && src.h == h) return src;
  ImageF out(w, h);
  out.sourceBits = 32;
  out.sourceLinear = src.sourceLinear;
  if (src.w <= 0 || src.h <= 0) return out;
  const double s = std::max((double)w / src.w, (double)h / src.h);
  const double ox = (w - src.w * s) / 2, oy = (h - src.h * s) / 2;
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const double u = (x + 0.5 - ox) / s - 0.5, v = (y + 0.5 - oy) / s - 0.5;
      const int x0 = std::max(0, std::min(src.w - 1, (int)std::floor(u)));
      const int y0 = std::max(0, std::min(src.h - 1, (int)std::floor(v)));
      const int x1 = std::min(src.w - 1, x0 + 1), y1 = std::min(src.h - 1, y0 + 1);
      const float fx = (float)std::max(0.0, std::min(1.0, u - x0)), fy = (float)std::max(0.0, std::min(1.0, v - y0));
      float* d = out.at(x, y);
      for (int c = 0; c < 4; ++c) {
        const float a = src.at(x0, y0)[c], b = src.at(x1, y0)[c], e = src.at(x0, y1)[c], f = src.at(x1, y1)[c];
        d[c] = (a + (b - a) * fx) * (1 - fy) + (e + (f - e) * fx) * fy;
      }
    }
  return out;
}

std::vector<uint8_t> toRGBA8(const ImageF& img) {
  std::vector<uint8_t> buf((size_t)img.w * img.h * 4);
  PixelView v;
  v.data = buf.data(); v.w = img.w; v.h = img.h; v.rowBytes = (ptrdiff_t)img.w * 4;
  v.depth = PixelDepth::U8; v.order = ChannelOrder::RGBA; v.premultiplied = false;
  exportPixels(img, v);
  return buf;
}

uint64_t hashImage8(const ImageF& img) {
  auto buf = toRGBA8(img);
  uint64_t h = 1469598103934665603ull;
  for (uint8_t b : buf) { h ^= b; h *= 1099511628211ull; }
  return h;
}

}  // namespace sr
