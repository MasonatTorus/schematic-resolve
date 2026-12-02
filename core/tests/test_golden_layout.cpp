// Layout goldens: the core's layout must reproduce the prototype's (patched
// with the counter-based hash, see golden/make_goldens.mjs) on both test
// stills. Symbol coverages are taken from the prototype's own canvas
// measurement so the comparison isolates the layout logic from rasterisation.
#include <cmath>
#include <fstream>
#include <map>

#include "golden_io.h"
#include "sr/image.h"
#include "sr/layout.h"
#include "sr/render.h"
#include "test.h"

using namespace sr;

namespace {

std::vector<std::pair<std::string, std::string>> manifestLayouts() {
  std::vector<std::pair<std::string, std::string>> out;
  std::ifstream f(srtest::dataDir() + "/MANIFEST.txt");
  std::string kw, a, b;
  std::string line;
  while (std::getline(f, line)) {
    std::istringstream is(line);
    if (is >> kw >> a >> b && kw == "layout") out.emplace_back(a, b);
  }
  return out;
}

const ImageF& goldenSource(const std::string& key) {
  static std::map<std::string, ImageF> cache;
  auto it = cache.find(key);
  if (it != cache.end()) return it->second;
  ImageF img;
  std::string err;
  if (!loadImageFile(srtest::dataDir() + "/src_" + key + ".png", &img, &err)) throw std::runtime_error(err);
  return cache[key] = img;
}

struct Tally {
  int cells = 0, symMismatch = 0, valueMismatch = 0, links = 0, linkMismatch = 0;
};

Tally compareLayout(const std::string& key, const std::string& name, bool verbose) {
  Tally t;
  GoldenLayout g;
  CHECK_MSG(readGoldenLayout(srtest::dataDir() + "/layout_" + key + "_" + name + ".txt", &g), name);
  Params p;
  applyPrototypeParams(g.params, p);
  const Library& lib = Library::builtin();
  const ImageF& src = goldenSource(key);
  auto ranking = rankSymbolsWith(lib, p, g.cov);
  CHECK(ranking.size() == g.cov.size());
  for (size_t i = 0; i < ranking.size() && i < g.cov.size(); ++i)
    CHECK_MSG(lib.symbols[ranking[i].symbol].id == g.cov[i].first, "rank " << i);
  Layout L = buildLayout(sampleLuma(src, p.cellPx()), src.w, src.h, p, lib, ranking);
  CHECK(L.cols == g.cols && L.rows == g.rows && L.cs == g.cs);
  CHECK(L.cells.size() == g.cells.size());
  const char* style[] = {"proc", "elec", "pneu"};
  int reported = 0;
  for (size_t i = 0; i < std::min(L.cells.size(), g.cells.size()); ++i) {
    const auto& c = L.cells[i];
    const auto& e = g.cells[i];
    ++t.cells;
    const std::string sym = c.sym < 0 ? "-" : lib.symbols[c.sym].id;
    const bool symOk = sym == e.sym && c.variant == e.v && c.edge == (e.e == 1);
    // lum and tone are exact; transcendental results (pow, atan2, hypot) may
    // differ from V8's fdlibm by an ulp or two, so they get 1e-12.
    const bool valOk = (double)c.lum == e.lum && c.tone == e.tone && c.jitter == e.j &&
                       std::fabs(c.rot - e.rot) <= 1e-12 && std::fabs(c.hs - e.hs) <= 1e-12 &&
                       std::fabs(c.arrive - e.b) <= 1e-12 && std::fabs(c.arriveResolve - e.rs) <= 1e-12;
    if (!symOk) ++t.symMismatch;
    if (!valOk) ++t.valueMismatch;
    if ((!symOk || !valOk) && verbose && reported++ < 5)
      std::printf("      %s/%s cell %zu: core %s v%d e%d tone %.17g lum %.9g rot %.17g hs %.17g b %.17g | proto %s v%d e%d tone %.17g lum %.9g rot %.17g hs %.17g b %.17g\n",
                  key.c_str(), name.c_str(), i, sym.c_str(), c.variant, c.edge, c.tone, c.lum, c.rot, c.hs, c.arrive,
                  e.sym.c_str(), e.v, e.e, e.tone, e.lum, e.rot, e.hs, e.b);
  }
  CHECK_MSG(L.links.size() == g.links.size(), "links " << L.links.size() << " vs " << g.links.size());
  for (size_t i = 0; i < std::min(L.links.size(), g.links.size()); ++i) {
    const auto& l = L.links[i];
    const auto& e = g.links[i];
    ++t.links;
    bool ok = l.a == e.a && l.b == e.b && l.n == e.n && e.style == style[(int)l.style] && (int)l.arrow == e.arrow;
    for (int k = 0; ok && k < l.n; ++k)
      ok = std::fabs(l.P[k].x - e.P[2 * k]) <= 1e-9 && std::fabs(l.P[k].y - e.P[2 * k + 1]) <= 1e-9;
    if (!ok) {
      ++t.linkMismatch;
      if (verbose && reported++ < 10)
        std::printf("      %s/%s link %zu: core %d-%d %s %d | proto %d-%d %s %d\n", key.c_str(), name.c_str(), i, l.a, l.b,
                    style[(int)l.style], l.arrow, e.a, e.b, e.style.c_str(), e.arrow);
    }
  }
  CHECK_MSG(t.symMismatch == 0, key << "/" << name << ": " << t.symMismatch << " of " << t.cells << " cells choose a different symbol");
  CHECK_MSG(t.valueMismatch == 0, key << "/" << name << ": " << t.valueMismatch << " cells with different values");
  CHECK_MSG(t.linkMismatch == 0, key << "/" << name << ": " << t.linkMismatch << " of " << t.links << " links differ");
  return t;
}

}  // namespace

TEST(golden_layouts_match_prototype) {
  auto cases = manifestLayouts();
  CHECK(cases.size() == 14);
  int cells = 0, links = 0;
  for (auto& [key, name] : cases) {
    Tally t = compareLayout(key, name, true);
    cells += t.cells;
    links += t.links;
    std::printf("    %-7s %-17s %5d cells (%d sym diff, %d value diff), %5d links (%d diff)\n", key.c_str(),
                name.c_str(), t.cells, t.symMismatch, t.valueMismatch, t.links, t.linkMismatch);
  }
  std::printf("    total %d cells, %d links compared\n", cells, links);
}

TEST(coverage_measurement_close_to_prototype_canvas) {
  // Our analytic rasteriser and lettering against Chrome's canvas (with its
  // system monospace font) on the spec's 64x64 measurement.
  GoldenLayout g;
  CHECK(readGoldenLayout(srtest::dataDir() + "/layout_photo_default.txt", &g));
  const Library& lib = Library::builtin();
  double worst = 0;
  std::string worstId;
  for (auto& [id, cov] : g.cov) {
    const int i = lib.indexOf(id);
    const double ours = measureCoverage(lib, lib.symbols[i], 1.4, "");
    const double rel = std::fabs(ours - cov) / cov;
    std::printf("    %-8s proto %.4f core %.4f (%+.1f%%)\n", id.c_str(), cov, ours, 100 * (ours - cov) / cov);
    if (rel > worst) { worst = rel; worstId = id; }
    // Strokes and fills only: within 6%. Instruments carry tag lettering
    // drawn in a different face (single-stroke vs the browser's monospace).
    const double tol = lib.symbols[i].family == Family::Instruments ? 0.15 : 0.06;
    CHECK_MSG(rel <= tol, id << " coverage " << ours << " vs prototype " << cov);
  }
  std::printf("    worst relative difference %.1f%% (%s)\n", worst * 100, worstId.c_str());
}
