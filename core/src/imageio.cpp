// Image file IO for the command line tool and tests (stb_image, public domain).
#include "sr/image.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace sr {

bool loadImageFile(const std::string& path, ImageF* out, std::string* err) {
  int w, h, n;
  unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 4);
  if (!data) {
    if (err) *err = std::string("cannot read image: ") + stbi_failure_reason();
    return false;
  }
  PixelView v;
  v.data = data; v.w = w; v.h = h; v.rowBytes = (ptrdiff_t)w * 4;
  v.depth = PixelDepth::U8; v.order = ChannelOrder::RGBA; v.premultiplied = false;
  *out = importPixels(v);
  stbi_image_free(data);
  return true;
}

bool savePng8(const std::string& path, const ImageF& img, std::string* err) {
  auto buf = toRGBA8(img);
  if (!stbi_write_png(path.c_str(), img.w, img.h, 4, buf.data(), img.w * 4)) {
    if (err) *err = "cannot write " + path;
    return false;
  }
  return true;
}

}  // namespace sr
