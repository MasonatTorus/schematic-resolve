// Writes prototype/pattern.png: a procedurally generated 1280 x 720 test
// image (gradients, hard and soft edges, fine texture and text-like detail),
// so there is a test source with no rights question at all. Deterministic:
// integer hashing only, no platform random numbers.
//
//   sr_testpattern OUT.png [WIDTH HEIGHT]
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace {

constexpr double kPi = 3.14159265358979323846;

uint32_t hash2(uint32_t x, uint32_t y, uint32_t s) {
  uint32_t h = x * 0x8da6b343u ^ y * 0xd8163841u ^ s * 0xcb1ab31fu;
  h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
  return h;
}
double rnd(uint32_t x, uint32_t y, uint32_t s) { return (hash2(x, y, s) & 0xffffff) / double(0x1000000); }

// Smooth value noise on a lattice of size `cell`.
double valueNoise(double x, double y, double cell, uint32_t s) {
  const double fx = x / cell, fy = y / cell;
  const int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
  const double tx = fx - ix, ty = fy - iy;
  const double sx = tx * tx * (3 - 2 * tx), sy = ty * ty * (3 - 2 * ty);
  const double a = rnd(ix, iy, s), b = rnd(ix + 1, iy, s), c = rnd(ix, iy + 1, s), d = rnd(ix + 1, iy + 1, s);
  return (a + (b - a) * sx) + ((c + (d - c) * sx) - (a + (b - a) * sx)) * sy;
}

double smooth(double e0, double e1, double v) {
  const double t = std::clamp((v - e0) / (e1 - e0), 0.0, 1.0);
  return t * t * (3 - 2 * t);
}

struct Img {
  int w, h;
  std::vector<double> r, g, b;
  Img(int w_, int h_) : w(w_), h(h_), r(w_ * h_), g(w_ * h_), b(w_ * h_) {}
  void blend(int x, int y, double cr, double cg, double cb, double a) {
    if (x < 0 || y < 0 || x >= w || y >= h || a <= 0) return;
    const int i = y * w + x;
    r[i] += (cr - r[i]) * a; g[i] += (cg - g[i]) * a; b[i] += (cb - b[i]) * a;
  }
};

// Distance from p to segment ab.
double segDist(double px, double py, double ax, double ay, double bx, double by) {
  const double vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
  const double t = std::clamp((wx * vx + wy * vy) / (vx * vx + vy * vy + 1e-12), 0.0, 1.0);
  const double dx = wx - t * vx, dy = wy - t * vy;
  return std::sqrt(dx * dx + dy * dy);
}

void strokeSeg(Img& im, double ax, double ay, double bx, double by, double width, double c) {
  const int x0 = (int)std::floor(std::min(ax, bx) - width - 1), x1 = (int)std::ceil(std::max(ax, bx) + width + 1);
  const int y0 = (int)std::floor(std::min(ay, by) - width - 1), y1 = (int)std::ceil(std::max(ay, by) + width + 1);
  for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x) {
      const double d = segDist(x + .5, y + .5, ax, ay, bx, by);
      im.blend(x, y, c, c, c, std::clamp(width / 2 + .5 - d, 0.0, 1.0));
    }
}

// A made-up blocky script: each "glyph" is 2-4 strokes on a 3 x 5 grid,
// chosen by hash, so lines of it read as text without being any real font.
void textLine(Img& im, double x, double y, double size, int chars, uint32_t seed, double ink) {
  const double gw = size * .6, gh = size, sw = std::max(1.0, size * .12);
  for (int k = 0; k < chars; ++k) {
    const double ox = x + k * gw * 1.35;
    if (rnd(k, 0, seed) < .16) continue;  // word space
    const int strokes = 2 + (int)(rnd(k, 1, seed) * 3);
    for (int s = 0; s < strokes; ++s) {
      const int a = (int)(rnd(k, 10 + s, seed) * 15), b = (int)(rnd(k, 20 + s, seed) * 15);
      if (a == b) continue;
      const double ax = ox + (a % 3) * gw / 2, ay = y + (a / 3) * gh / 4;
      const double bx = ox + (b % 3) * gw / 2, by = y + (b / 3) * gh / 4;
      strokeSeg(im, ax, ay, bx, by, sw, ink);
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: sr_testpattern OUT.png [WIDTH HEIGHT]\n");
    return 2;
  }
  const int W = argc >= 4 ? std::atoi(argv[2]) : 1280, H = argc >= 4 ? std::atoi(argv[3]) : 720;
  const double S = W / 1280.0;  // layout scale
  Img im(W, H);

  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      const double u = (x + .5) / W, v = (y + .5) / H;
      // Sky-to-ground linear gradient, a soft radial "sun" and low-frequency clouds.
      double l = .82 - .55 * v;
      const double dx = u - .78, dy = (v - .22) * H / W;
      l += .25 * std::exp(-(dx * dx + dy * dy) / .006);
      l += .18 * (valueNoise(x, y, 160 * S, 1) - .5) + .08 * (valueNoise(x, y, 40 * S, 2) - .5);
      // Rolling hills: a hard horizon edge with a darker, textured ground.
      const double ridge = .55 + .06 * std::sin(u * 2 * kPi * 1.3 + 1) + .04 * std::sin(u * 2 * kPi * 3.7);
      if (v > ridge) {
        const double g = .35 - .2 * (v - ridge) + .22 * (valueNoise(x, y, 6 * S, 3) - .5);
        l = g + .05 * std::sin((x + y * .4) * .35 / S);  // fine ploughed-field striping
      }
      // Colour: warm sky, green-brown ground (the effect reads luminance and colour).
      const double sky = v > ridge ? 0 : 1;
      im.r[y * W + x] = l * (sky ? 1.02 : .95);
      im.g[y * W + x] = l * (sky ? .98 : 1.0);
      im.b[y * W + x] = l * (sky ? .92 : .78);
    }

  // Hard-edged shapes: a dark tank (circle), a stepped building block, a ring.
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      const double px = x + .5, py = y + .5;
      const double d1 = std::hypot(px - 300 * S, py - 380 * S) - 95 * S;
      im.blend(x, y, .12, .13, .15, std::clamp(.5 - d1, 0.0, 1.0));
      const double d2 = std::fabs(std::hypot(px - 300 * S, py - 380 * S) - 60 * S) - 6 * S;
      im.blend(x, y, .85, .84, .80, std::clamp(.5 - d2, 0.0, 1.0));
      const bool block = (px > 560 * S && px < 760 * S && py > 300 * S && py < 520 * S) ||
                         (px > 620 * S && px < 700 * S && py > 230 * S && py < 300 * S);
      if (block) {
        const bool window = std::fmod(px - 560 * S, 40 * S) > 24 * S && std::fmod(py - 300 * S, 50 * S) > 28 * S && py > 320 * S;
        const double c = window ? .9 : .28 + .1 * (px - 560 * S) / (200 * S);
        im.blend(x, y, c, c, c * 1.05, 1);
      }
      // Soft-edged blob: a gradient edge rather than a hard one.
      const double d3 = std::hypot((px - 1010 * S) / 1.6, py - 470 * S);
      im.blend(x, y, .2, .25, .4, .8 * (1 - smooth(60 * S, 110 * S, d3)));
    }

  // Thin lines at several angles (pipe-like and diagonal edges).
  for (int k = 0; k < 9; ++k) {
    const double a = k * kPi / 9, cx = 1010 * S, cy = 200 * S, len = 120 * S;
    strokeSeg(im, cx - len * std::cos(a), cy - len * std::sin(a), cx + len * std::cos(a), cy + len * std::sin(a),
              (1 + k % 3) * S, k % 2 ? .1 : .95);
  }
  // Checkerboard and a fine grid: high-frequency texture.
  for (int y = (int)(560 * S); y < (int)(700 * S); ++y)
    for (int x = (int)(40 * S); x < (int)(240 * S); ++x) {
      const int cs = std::max(2, (int)(10 * S));
      const double c = ((x / cs + y / cs) & 1) ? .92 : .08;
      im.blend(x, y, c, c, c, 1);
    }
  for (int y = (int)(560 * S); y < (int)(700 * S); ++y)
    for (int x = (int)(260 * S); x < (int)(460 * S); ++x)
      if (x % std::max(2, (int)(7 * S)) == 0 || y % std::max(2, (int)(7 * S)) == 0) im.blend(x, y, .05, .05, .05, .9);
  // Text-like detail: a paragraph on a light panel and a large heading.
  for (int y = (int)(560 * S); y < (int)(700 * S); ++y)
    for (int x = (int)(500 * S); x < (int)(1240 * S); ++x) im.blend(x, y, .93, .92, .88, 1);
  textLine(im, 520 * S, 572 * S, 26 * S, 20, 11, .08);
  for (int line = 0; line < 5; ++line) textLine(im, 520 * S, (610 + line * 17) * S, 11 * S, 46, 100 + line, .15);
  textLine(im, 60 * S, 40 * S, 40 * S, 14, 7, .1);

  std::vector<unsigned char> out((size_t)W * H * 3);
  for (int i = 0; i < W * H; ++i) {
    out[i * 3 + 0] = (unsigned char)std::lround(std::clamp(im.r[i], 0.0, 1.0) * 255);
    out[i * 3 + 1] = (unsigned char)std::lround(std::clamp(im.g[i], 0.0, 1.0) * 255);
    out[i * 3 + 2] = (unsigned char)std::lround(std::clamp(im.b[i], 0.0, 1.0) * 255);
  }
  if (!stbi_write_png(argv[1], W, H, 3, out.data(), W * 3)) {
    std::fprintf(stderr, "could not write %s\n", argv[1]);
    return 1;
  }
  return 0;
}
