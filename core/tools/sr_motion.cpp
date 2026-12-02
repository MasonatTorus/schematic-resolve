// sr_motion: measures how stable the drawing is on a frame sequence (moving
// footage), with and without Steady Motion, and renders frames for checking a
// host's output against the core.
//
//   sr_motion --frames PATTERN_%05d.png --from A --to B [--avail C D]
//             [--set key=value]... [--render OUT_%05d.png] [--plain]
//
// Frames A..B are measured; frames C..D (default A..B) exist for neighbours
// (the layer's span, as the host clips the window to it). Prints, for the
// current frame only ("off") and Steady Motion ("on"): the share of static
// cells whose symbol (or rotation) changes from one frame to the next, the
// same for cells where the picture changed, and the layout time per frame.
// A cell is static between t and t+1 when its raw mean luminance moved by less
// than 0.01; a cell is held when its raw luminance stays within 0.03 over the
// whole range. --render writes the Steady Motion frames (--plain: the off ones).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "sr/image.h"
#include "sr/paramio.h"
#include "sr/render.h"

using namespace sr;

static std::string fmt(const std::string& pat, int f) {
  char buf[4096];
  std::snprintf(buf, sizeof buf, pat.c_str(), f);
  return buf;
}

int main(int argc, char** argv) {
  std::string pattern, renderPat;
  int from = 0, to = -1, availA = 0, availB = -1;
  bool haveAvail = false, plain = false;
  Params p;
  for (int i = 1; i < argc; ++i) {
    auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
    if (!std::strcmp(argv[i], "--frames")) pattern = next();
    else if (!std::strcmp(argv[i], "--from")) from = std::atoi(next());
    else if (!std::strcmp(argv[i], "--to")) to = std::atoi(next());
    else if (!std::strcmp(argv[i], "--avail")) { availA = std::atoi(next()); availB = std::atoi(next()); haveAvail = true; }
    else if (!std::strcmp(argv[i], "--render")) renderPat = next();
    else if (!std::strcmp(argv[i], "--plain")) plain = true;
    else if (!std::strcmp(argv[i], "--set")) {
      std::string err;
      if (!parseParamText(next(), p, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
    } else {
      std::fprintf(stderr,
                   "usage: sr_motion --frames PATTERN --from A --to B [--avail C D] [--set k=v]... "
                   "[--render OUT_%%05d.png] [--plain]\n");
      return 2;
    }
  }
  if (pattern.empty() || to < from) return 2;
  if (!haveAvail) { availA = from; availB = to; }

  std::map<int, ImageF> img;
  std::map<int, uint64_t> id;
  auto frame = [&](int f) -> const ImageF* {
    if (f < availA || f > availB) return nullptr;
    auto it = img.find(f);
    if (it == img.end()) {
      ImageF im;
      std::string err;
      if (!loadImageFile(fmt(pattern, f), &im, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); std::exit(1); }
      id[f] = hashSource(im);
      it = img.emplace(f, std::move(im)).first;
    }
    return &it->second;
  };

  for (int steady = 0; steady < 2; ++steady) {
    Engine engine;
    std::vector<std::shared_ptr<const Layout>> lay;
    std::vector<std::shared_ptr<const Layout>> raw;  // unsmoothed: the picture's own change
    double ms = 0;
    for (int f = from; f <= to; ++f) {
      const ImageF* cur = frame(f);
      std::vector<SourceFrame> nb;
      if (steady)
        for (int o : kTemporalOffsets)
          if (const ImageF* n = frame(f + o)) nb.push_back({n, id[f + o]});
      auto t0 = std::chrono::steady_clock::now();
      lay.push_back(engine.layout(*cur, id[f], p, nb));
      ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      raw.push_back(steady ? engine.layout(*cur, id[f], p) : lay.back());
      if (!renderPat.empty() && steady == (plain ? 0 : 1)) {
        ImageF out;
        engine.render(*cur, id[f], p, f, out, nb);
        savePng8(fmt(renderPat, f), out, nullptr);
      }
    }
    // Cells whose picture holds over the whole range (raw luminance within 0.03).
    std::vector<char> held(lay[0]->cells.size(), 1);
    for (size_t i = 0; i < held.size(); ++i) {
      float lo = 9, hi = -9;
      for (auto& r : raw) lo = std::min(lo, r->cells[i].lum), hi = std::max(hi, r->cells[i].lum);
      held[i] = hi - lo < 0.03f;
    }
    size_t sN = 0, sC = 0, mN = 0, mC = 0, hN = 0, hC = 0;
    for (size_t k = 0; k + 1 < lay.size(); ++k) {
      const Layout &A = *lay[k], &B = *lay[k + 1];
      for (size_t i = 0; i < A.cells.size(); ++i) {
        const bool changed = A.cells[i].sym != B.cells[i].sym || A.cells[i].rot != B.cells[i].rot;
        const bool still = std::fabs(raw[k]->cells[i].lum - raw[k + 1]->cells[i].lum) < 0.01;
        if (still) { ++sN; sC += changed; } else { ++mN; mC += changed; }
        if (held[i]) { ++hN; hC += changed; }
      }
    }
    std::printf("%-3s static cells %5.1f%% of cell-frames, changing symbol %6.2f%%/frame | picture-change cells "
                "changing %5.1f%% | held cells (%4.1f%%) changing %6.2f%% | layout %.1f ms/frame (%d frames)\n",
                steady ? "on" : "off", 100.0 * sN / std::max<size_t>(1, sN + mN), 100.0 * sC / std::max<size_t>(1, sN),
                100.0 * mC / std::max<size_t>(1, mN), 100.0 * std::count(held.begin(), held.end(), 1) / held.size(),
                100.0 * hC / std::max<size_t>(1, hN), ms / (to - from + 1), to - from + 1);
  }
  return 0;
}
