// Pixel buffers. The core works on float RGBA, premultiplied, display-referred
// (sRGB-encoded) values 0..1, and converts at the edges from/to 8, 16 and
// 32 bpc buffers in any of the channel orders hosts use.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sr {

struct ImageF {
  int w = 0, h = 0;
  std::vector<float> px;  // RGBA premultiplied
  // Provenance, used by sampling: display-referred 8-bit sources are averaged
  // on their exact integer codes (as the prototype). Linear-light host pixels
  // are encoded to display-referred values on import, so tone never depends
  // on bit depth (beyond what an 8-bit linear buffer loses in the darks).
  int sourceBits = 32;
  bool sourceLinear = false;

  ImageF() = default;
  ImageF(int w_, int h_) : w(w_), h(h_), px((size_t)w_ * h_ * 4, 0.f) {}
  float* at(int x, int y) { return px.data() + ((size_t)y * w + x) * 4; }
  const float* at(int x, int y) const { return px.data() + ((size_t)y * w + x) * 4; }
};

enum class PixelDepth { U8, U16, F32 };
enum class ChannelOrder { RGBA, ARGB, BGRA };

// A view of a host pixel buffer.
struct PixelView {
  void* data = nullptr;
  int w = 0, h = 0;
  ptrdiff_t rowBytes = 0;
  PixelDepth depth = PixelDepth::U8;
  ChannelOrder order = ChannelOrder::RGBA;
  float maxValue = 255.f;   // U16: 32768 in After Effects, 65535 in PNG
  bool premultiplied = true;
  bool linear = false;      // values are linear light (e.g. a linear working space)
  // Transfer curve of the display encoding that `linear` undoes: 0 = the sRGB
  // curve, otherwise a pure power (e.g. 2.4 for a linearized Rec.709 Gamma 2.4).
  float linearGamma = 0.f;
};

ImageF importPixels(const PixelView& v);
void exportPixels(const ImageF& img, const PixelView& v);

// Scale `src` to cover a w x h frame (centred, cropping the overflow), as the
// prototype fits its source; bilinear. Used when the Source Layer's size
// differs from the effect layer's. Returns src unchanged when sizes match.
ImageF coverFit(const ImageF& src, int w, int h);

float srgbToLinear(float v);
float linearToSrgb(float v);

// 8-bit RGBA straight-alpha helpers for files.
bool loadImageFile(const std::string& path, ImageF* out, std::string* err);
bool savePng8(const std::string& path, const ImageF& img, std::string* err);

// FNV-1a 64 of an 8-bit RGBA export, for determinism checks.
uint64_t hashImage8(const ImageF& img);
std::vector<uint8_t> toRGBA8(const ImageF& img);  // straight alpha

}  // namespace sr
