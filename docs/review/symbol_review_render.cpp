// Renders every picture in the symbol review sheet with the real core
// (Library parser, atlas, drawFrame, link drawing), black ink on white paper.
// Driven by make_symbol_review.mjs; not part of the product build.
//
//   symbol_review_render <symbols.srl> <out_dir>
//
// Writes PNGs and meta.json (symbol metadata and the tag list as parsed by the
// core) into out_dir.
//
// Every picture is a frame drawn by sr::drawFrame from a hand-placed Layout:
// symbols come from the atlas exactly as in a render (sprite sampled with the
// same mip/bilinear path), links go through the engine's own link drawing
// (butt strokes, electrical dashes, pneumatic ticks, flow arrows). Link ends
// are pulled back 0.36 x cell x halftone scale, the rule in layout.cpp step 6.
// The build is complete and the resolve has not started, so every symbol is at
// scale 1 and every link fully drawn.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "sr/atlas.h"
#include "sr/image.h"
#include "sr/layout.h"
#include "sr/library.h"
#include "sr/math.h"
#include "sr/params.h"
#include "sr/render.h"

using namespace sr;

namespace {

std::string outDir;
std::shared_ptr<const Library> lib;

struct Place {
  int q, r;
  std::string id;
  int variant = 0;
  double rotDeg = 0;
};
struct LinkSpec {
  int a, b;                      // indices into the Place list
  bool elbow = false;
  bool bendAtB = true;           // elbow corner at (b.x, a.y), else (a.x, b.y)
  LinkStyle style = LinkStyle::Process;
  bool arrow = false;
};

Params baseParams(double cellSize, double lineWeight, double processLineWeight, const std::string& prefix) {
  Params p;
  p.cellSize = cellSize;
  p.lineWeight = lineWeight;
  p.processLineWeight = processLineWeight;
  p.look = LookId::Custom;
  p.customPaper = rgbFromHex(0xffffff);
  p.customInk = rgbFromHex(0x000000);
  p.stencilInk = StencilInk::Flat;
  p.sourceGhost = 0;
  p.paperTexture = 0;
  p.tagPrefix = prefix;
  p.buildStart = 0;
  p.buildDuration = 54;
  p.resolveStart = 600;
  p.popOvershoot = 60;
  return p;
}

// Draw a scene `cols` x `rows` cells. Scale: `cell` px per cell; line weights
// are the defaults (1.4 symbol, 1.3 process at a 20 px cell) scaled with it.
ImageF scene(int cols, int rows, double cell, const std::vector<Place>& places, const std::vector<LinkSpec>& links,
             const std::string& prefix = "") {
  const double f = cell / 20.0;
  Params p = baseParams(cell, 1.4 * f, 1.3 * f, prefix);
  const int W = (int)std::lround(cols * cell), H = (int)std::lround(rows * cell);
  ImageF src(W, H);
  for (size_t i = 0; i < src.px.size(); ++i) src.px[i] = 1.f;
  Layout L;
  L.width = W; L.height = H; L.cols = cols; L.rows = rows; L.cs = cell;
  L.cells.assign((size_t)cols * rows, LayoutCell{});
  std::vector<int> cellOf;
  for (const Place& pl : places) {
    const int si = lib->indexOf(pl.id);
    if (si < 0) { std::fprintf(stderr, "unknown symbol %s\n", pl.id.c_str()); std::exit(1); }
    LayoutCell& c = L.cells[(size_t)pl.r * cols + pl.q];
    c.sym = si;
    c.variant = pl.variant;
    c.rot = pl.rotDeg * kPi / 180;
    c.hs = 1;
    c.arrive = 0;
    c.arriveResolve = 0;
    cellOf.push_back(pl.r * cols + pl.q);
  }
  for (const LinkSpec& s : links) {
    const int a = cellOf[s.a], b = cellOf[s.b];
    Link l;
    l.a = a; l.b = b;
    const Vec2 ca{L.cx(a), L.cy(a)}, cb{L.cx(b), L.cy(b)};
    if (s.elbow) {
      l.n = 3;
      l.P[0] = ca;
      l.P[1] = s.bendAtB ? Vec2{cb.x, ca.y} : Vec2{ca.x, cb.y};
      l.P[2] = cb;
      l.kind = 2;
    } else {
      l.n = 2;
      l.P[0] = ca;
      l.P[1] = cb;
      l.kind = ca.y == cb.y ? 0 : 1;
    }
    // layout.cpp step 6: ends pulled back 0.36 x cell x halftone scale.
    const double g = cell * .36;
    auto pull = [&](int i, int j) {
      const double dx = l.P[j].x - l.P[i].x, dy = l.P[j].y - l.P[i].y;
      double len = std::hypot(dx, dy);
      if (len == 0) len = 1;
      l.P[i].x += dx / len * g;
      l.P[i].y += dy / len * g;
    };
    pull(0, 1);
    pull(l.n - 1, l.n - 2);
    l.len = 0;
    for (int k = 1; k < l.n; ++k) {
      l.seg[k - 1] = std::hypot(l.P[k].x - l.P[k - 1].x, l.P[k].y - l.P[k - 1].y);
      l.len += l.seg[k - 1];
    }
    l.style = s.style;
    l.arrow = s.arrow;
    L.links.push_back(l);
  }
  auto atlas = buildAtlas(*lib, p);
  ImageF out;
  drawFrame(L, *atlas, *lib, src, p, 200, out);
  return out;
}

ImageF enlargeNearest(const ImageF& in, int k) {
  ImageF o(in.w * k, in.h * k);
  for (int y = 0; y < o.h; ++y)
    for (int x = 0; x < o.w; ++x) {
      const float* s = in.at(x / k, y / k);
      float* d = o.at(x, y);
      for (int c = 0; c < 4; ++c) d[c] = s[c];
    }
  return o;
}

void save(const std::string& name, const ImageF& img) {
  std::string err;
  if (!savePng8(outDir + "/" + name + ".png", img, &err)) {
    std::fprintf(stderr, "%s: %s\n", name.c_str(), err.c_str());
    std::exit(1);
  }
}

std::string jsonStr(const std::string& s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    o += c;
  }
  return o + "\"";
}

const char* familyName(Family f) {
  switch (f) {
    case Family::Lines: return "Lines & fittings";
    case Family::Instruments: return "Instruments";
    case Family::Valves: return "Valves";
    case Family::Equipment: return "Equipment";
  }
  return "?";
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: %s <symbols.srl> <out_dir>\n", argv[0]);
    return 2;
  }
  std::ifstream in(argv[1], std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  std::string err;
  lib = Library::parse(ss.str(), &err);
  if (!lib) { std::fprintf(stderr, "parse: %s\n", err.c_str()); return 1; }
  outDir = argv[2];

  // Print scale: the sheet is laid out in CSS px (96 per inch). "Actual"
  // pictures are 20 px cells shown 1:1; 10x pictures are 200 CSS px cells
  // rendered at 3x for print (a 600 px cell, all weights scaled with it).
  const double kBig = 600;     // 10x view, 3x oversampled
  const double kVar = 360;     // variant, tag and turned tiles, shown at 80-120 CSS px, 3-4.5x oversampled
  const double kScene = 450;   // line scenes, shown at 150 CSS px per cell (7.5x), 3x oversampled

  // 1. Every symbol: actual 20 px cell, the same pixels enlarged 10x, and a
  //    10x render. Instruments: every variant.
  for (const Symbol& s : lib->symbols) {
    ImageF a = scene(1, 1, 20, {{0, 0, s.id, 0}}, {});
    save("sym_" + s.id + "_20", a);
    save("sym_" + s.id + "_20x10", enlargeNearest(a, 10));
    save("sym_" + s.id + "_big", scene(1, 1, kBig, {{0, 0, s.id, 0}}, {}));
    if (s.variants > 1) {
      for (int v = 0; v < s.variants; ++v) {
        save("var_" + s.id + "_" + std::to_string(v), scene(1, 1, kVar, {{0, 0, s.id, v}}, {}));
        save("var_" + s.id + "_" + std::to_string(v) + "_20", scene(1, 1, 20, {{0, 0, s.id, v}}, {}));
      }
    }
  }
  // In-line symbols turned 90 degrees (valves on risers, contour cells).
  for (const char* id : {"gate", "check", "cvd", "reducer", "flow"})
    save(std::string("rot_") + id, scene(1, 1, kVar, {{0, 0, id, 0, 90}}, {}));

  // 2. Line conventions.
  using LS = LinkStyle;
  // In-line symbols side by side join through their stubs (no links).
  save("line_inline_run", scene(7, 1, kScene,
       {{0, 0, "pipe"}, {1, 0, "flow"}, {2, 0, "reducer"}, {3, 0, "gate"}, {4, 0, "check"}, {5, 0, "flow"}, {6, 0, "pipe"}},
       {}));
  save("line_inline_run_20", scene(7, 1, 20,
       {{0, 0, "pipe"}, {1, 0, "flow"}, {2, 0, "reducer"}, {3, 0, "gate"}, {4, 0, "check"}, {5, 0, "flow"}, {6, 0, "pipe"}},
       {}));
  // Process links between valves: straight with arrow, straight without.
  save("line_process", scene(7, 1, kScene,
       {{0, 0, "gate"}, {3, 0, "globe"}, {6, 0, "ball"}},
       {{0, 1, false, true, LS::Process, true}, {1, 2, false, true, LS::Process, false}}));
  // Elbow and vertical runs, with a valve on a riser.
  save("line_elbow", scene(5, 3, kScene,
       {{0, 0, "tank"}, {3, 2, "pump"}, {4, 0, "gate", 0, 90}},
       {{0, 1, true, false, LS::Process, true}, {2, 1, true, false, LS::Process, false}}));
  // Signal lines, electrical and pneumatic, instrument to control valve.
  save("line_signal_electrical", scene(4, 2, kScene,
       {{0, 0, "panel", 2}, {3, 0, "cvd"}, {0, 1, "field", 0}},
       {{0, 1, false, true, LS::Electrical, false}, {2, 0, false, true, LS::Electrical, false}}));
  save("line_signal_pneumatic", scene(4, 2, kScene,
       {{0, 0, "panel", 8}, {3, 0, "cvd"}, {0, 1, "field", 1}},
       {{0, 1, false, true, LS::Pneumatic, false}, {2, 0, false, true, LS::Pneumatic, false}}));
  // Instrument linked to a process symbol: the engine makes it a signal line.
  save("line_instrument_to_pipe", scene(4, 1, kScene,
       {{0, 0, "pipe"}, {3, 0, "field", 0}},
       {{0, 1, false, true, LS::Electrical, false}}));
  // Lines meeting outlines: one process line into each non-in-line symbol.
  {
    const char* ids[] = {"pump", "compr", "hx", "tank", "column", "packed", "psv"};
    for (const char* id : ids)
      save(std::string("meet_") + id, scene(3, 1, kScene, {{0, 0, "pipe"}, {2, 0, id}}, {{0, 1}}));
    save("meet_field", scene(3, 1, kScene, {{0, 0, "pipe"}, {2, 0, "field", 0}}, {{0, 1, false, true, LS::Electrical}}));
    save("meet_dcs", scene(3, 1, kScene, {{0, 0, "pipe"}, {2, 0, "dcs", 0}}, {{0, 1, false, true, LS::Pneumatic}}));
  }
  // A small drawing at the default 20 px cell, as it appears on screen.
  save("line_mini_20", scene(10, 4, 20,
       {{0, 0, "tank"}, {3, 0, "gate"}, {6, 0, "cvd"}, {9, 0, "hx"}, {6, 2, "panel", 2}, {3, 3, "pump"}, {9, 3, "column"}},
       {{0, 1, false, true, LS::Process, true}, {1, 2, false, true, LS::Process, false}, {2, 3, false, true, LS::Process, true},
        {4, 2, false, true, LS::Pneumatic, false}, {0, 5, true, false, LS::Process, false}, {5, 6, false, true, LS::Process, true}}));

  // 3. Instrument tags: each mounting type with a tag and loop number, and
  //    the Tag Prefix at 0, 2 and 4 characters.
  for (const char* id : {"field", "panel", "behind", "dcs", "plc", "comp"})
    for (const char* pre : {"", "12", "A123"}) {
      std::string key = std::string("tag_") + id + "_" + (*pre ? pre : "none");
      save(key, scene(1, 1, kVar, {{0, 0, id, 2}}, {}, pre));
    }

  // Metadata.
  std::ofstream m(outDir + "/meta.json");
  m << "{\"symbols\":[";
  for (size_t i = 0; i < lib->symbols.size(); ++i) {
    const Symbol& s = lib->symbols[i];
    m << (i ? "," : "") << "{\"id\":" << jsonStr(s.id) << ",\"name\":" << jsonStr(s.name)
      << ",\"family\":" << jsonStr(familyName(s.family)) << ",\"inline\":" << (s.inLine ? "true" : "false")
      << ",\"variants\":" << s.variants << "}";
  }
  m << "],\"tags\":[";
  for (size_t i = 0; i < lib->tags.size(); ++i)
    m << (i ? "," : "") << "[" << jsonStr(lib->tags[i].first) << "," << jsonStr(lib->tags[i].second) << "]";
  m << "]}\n";
  return 0;
}
