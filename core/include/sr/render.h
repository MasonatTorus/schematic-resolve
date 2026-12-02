// Draw: the half of each frame that depends on time (spec, Render pipeline,
// Draw steps 1-5), and the Engine that caches layouts and atlases.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <shared_mutex>
#include <vector>

#include "sr/atlas.h"
#include "sr/image.h"
#include "sr/layout.h"
#include "sr/library.h"
#include "sr/params.h"
#include "sr/timing.h"

namespace sr {

// Draw one frame. `src` is the Source Layer at render resolution; `out` is
// resized to match. Pure: depends only on its arguments.
void drawFrame(const Layout& layout, const Atlas& atlas, const Library& lib, const ImageF& src,
               const Params& p, double frame, ImageF& out);

// The photo pushed toward the drawing's ink so stencils read on the paper
// (prototype toneInk). In/out: display-referred RGB.
void toneInkPixel(const Look& look, const float in[3], float out[3]);

// Hash of the pixels, used as a source identity for the layout cache.
uint64_t hashSource(const ImageF& src);
// Hash of a host buffer as it is (rows without padding, format included): a
// source identity that needs no conversion, for frames that may never be
// imported (neighbours whose luma grid is already cached).
uint64_t hashPixels(const PixelView& v);

// Spec limit: at most 250,000 cells per frame.
constexpr int kMaxCells = 250000;
// Params with Cell Size raised, if needed, so a w x h frame has at most
// kMaxCells cells. Sets *clamped when it changed anything.
Params clampCellCount(const Params& p, int w, int h, bool* clamped);

// A neighbouring frame of the source (moving footage), at the same size as
// the current frame. Used only to stabilise the layout's decisions.
struct SourceFrame {
  const ImageF* image = nullptr;
  uint64_t id = 0;  // identity of the pixels (hashSource, hashPixels...)
  // Instead of `image`: the frame's size and a loader, called only when the
  // frame's luma grid is not cached (consecutive frames share neighbours).
  int w = 0, h = 0;
  std::function<ImageF()> load;
  int width() const { return image ? image->w : w; }
  int height() const { return image ? image->h : h; }
};

// Caches layouts (LRU, up to `maxLayouts`) and atlases; safe to share across
// render threads. No mutable globals.
class Engine {
 public:
  explicit Engine(const Library& lib = Library::builtin(), size_t maxLayouts = 64);

  // Replace measured coverages with fixed ones (golden comparisons against
  // the prototype's canvas measurements). Empty = measure.
  void setCoverageOverride(std::vector<std::pair<std::string, double>> cov);

  std::vector<RankedSymbol> ranking(const Params& p);
  // `neighbours`: the source at kTemporalOffsets (any order, any subset; the
  // layout is a function of exactly the frames given). Empty = no smoothing.
  std::shared_ptr<const Layout> layout(const ImageF& src, uint64_t sourceId, const Params& p,
                                       const std::vector<SourceFrame>& neighbours = {});
  std::shared_ptr<const Atlas> atlas(const Params& p);

  // Renders a frame. Returns true when Cell Size was clamped to keep the grid
  // within kMaxCells (the host shows a warning).
  bool render(const ImageF& src, uint64_t sourceId, const Params& p, double frame, ImageF& out,
              const std::vector<SourceFrame>& neighbours = {});
  void purge();
  size_t cachedLayouts() const;

  const Library& library() const { return lib_; }

 private:
  struct LayoutEntry {
    std::shared_ptr<const Layout> layout;
    mutable std::atomic<uint64_t> lastUse{0};
  };
  const Library& lib_;
  size_t maxLayouts_;
  std::vector<std::pair<std::string, double>> covOverride_;
  mutable std::shared_mutex mu_;
  std::map<uint64_t, std::unique_ptr<LayoutEntry>> layouts_;
  std::map<uint64_t, std::shared_ptr<const Atlas>> atlases_;
  // Sampled luma grids by source and grid, shared by the overlapping
  // temporal windows of consecutive frames.
  struct GridEntry {
    std::shared_ptr<const LumaGrid> grid;
    mutable std::atomic<uint64_t> lastUse{0};
  };
  std::map<uint64_t, std::unique_ptr<GridEntry>> grids_;
  // `img`, or `load` when it is null, supplies the pixels on a cache miss.
  std::shared_ptr<const LumaGrid> grid(uint64_t sourceId, int w, int h, const Params& p, const ImageF* img,
                                       const std::function<ImageF()>* load);
  std::map<uint64_t, std::vector<RankedSymbol>> rankings_;
  std::atomic<uint64_t> tick_{0};
};

}  // namespace sr
