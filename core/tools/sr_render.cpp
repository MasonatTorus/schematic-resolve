// sr_render: render Schematic Resolve frames from an image and a parameter
// file to PNG, for tests and review.
//
//   sr_render --image in.jpg [--params p.txt] [--set key=value ...]
//             (--frame N | --frames A-B[:step]) --out out.png|pattern_%04d.png
//             [--layout layout.txt] [--threads N] [--timing]
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "sr/image.h"
#include "sr/library.h"
#include "sr/paramio.h"
#include "sr/render.h"

using namespace sr;

static int usage() {
  std::fprintf(stderr,
               "usage: sr_render --image IN [--params FILE] [--set key=value]...\n"
               "                 (--frame N | --frames A-B[:STEP]) --out OUT.png|OUT_%%04d.png\n"
               "                 [--layout FILE] [--threads N] [--timing] [--dump-params]\n");
  return 2;
}

static void writeLayout(const Layout& L, const Library& lib, const std::string& path) {
  std::ofstream f(path);
  f.precision(17);
  f << "grid " << L.cols << " " << L.rows << " " << L.cs << "\n";
  for (auto& r : L.ranking) f << "cov " << lib.symbols[r.symbol].id << " " << r.coverage << "\n";
  for (size_t i = 0; i < L.cells.size(); ++i) {
    auto& c = L.cells[i];
    f << "cell " << i << " " << (c.sym < 0 ? "-" : lib.symbols[c.sym].id) << " " << c.tone << " " << c.lum << " "
      << c.rot << " " << c.hs << " " << c.variant << " " << c.jitter << " " << c.arrive << " " << c.arriveResolve
      << " " << (c.edge ? 1 : 0) << "\n";
  }
  const char* st[] = {"proc", "elec", "pneu"};
  for (auto& l : L.links) {
    f << "link " << l.a << " " << l.b << " " << st[(int)l.style] << " " << (l.arrow ? 1 : 0) << " " << l.n;
    for (int k = 0; k < l.n; ++k) f << " " << l.P[k].x << " " << l.P[k].y;
    f << "\n";
  }
}

int main(int argc, char** argv) {
  std::string image, out, layoutPath;
  Params p;
  int f0 = 0, f1 = 0, step = 1, threads = (int)std::max(1u, std::thread::hardware_concurrency());
  bool haveFrame = false, timing = false, dump = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string {
      if (i + 1 >= argc) { usage(); std::exit(2); }
      return argv[++i];
    };
    std::string err;
    if (a == "--image") image = next();
    else if (a == "--out") out = next();
    else if (a == "--layout") layoutPath = next();
    else if (a == "--params") {
      if (!loadParamFile(next(), p, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    } else if (a == "--set") {
      const std::string kv = next();
      const auto eq = kv.find('=');
      if (eq == std::string::npos || !setParam(p, kv.substr(0, eq), kv.substr(eq + 1), &err)) {
        std::fprintf(stderr, "--set %s: %s\n", kv.c_str(), err.c_str());
        return 1;
      }
    } else if (a == "--frame") { f0 = f1 = std::atoi(next().c_str()); haveFrame = true; }
    else if (a == "--frames") {
      const std::string r = next();
      if (std::sscanf(r.c_str(), "%d-%d:%d", &f0, &f1, &step) < 2) return usage();
      if (step < 1) step = 1;
      haveFrame = true;
    } else if (a == "--threads") threads = std::max(1, std::atoi(next().c_str()));
    else if (a == "--timing") timing = true;
    else if (a == "--dump-params") dump = true;
    else return usage();
  }
  if (dump) std::printf("%s", dumpParams(p).c_str());
  if (image.empty() || (out.empty() && layoutPath.empty())) return usage();
  ImageF src;
  std::string err;
  if (!loadImageFile(image, &src, &err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
  if (p.downsample != 1.0) {
    // Box-downsample the source to the render resolution.
    const int ds = (int)std::lround(1 / p.downsample);
    ImageF small(src.w / ds, src.h / ds);
    small.sourceBits = 32;
    for (int y = 0; y < small.h; ++y)
      for (int x = 0; x < small.w; ++x)
        for (int c = 0; c < 4; ++c) {
          float s = 0;
          for (int yy = 0; yy < ds; ++yy)
            for (int xx = 0; xx < ds; ++xx) s += src.at(x * ds + xx, y * ds + yy)[c];
          small.at(x, y)[c] = s / (ds * ds);
        }
    src = std::move(small);
  }
  Engine engine;
  const uint64_t id = hashSource(src);
  auto t0 = std::chrono::steady_clock::now();
  auto lay = engine.layout(src, id, p);
  auto at = engine.atlas(p);
  auto t1 = std::chrono::steady_clock::now();
  if (timing)
    std::printf("layout+atlas %.1f ms (%dx%d grid, %zu links)\n",
                std::chrono::duration<double, std::milli>(t1 - t0).count(), lay->cols, lay->rows, lay->links.size());
  if (!layoutPath.empty()) writeLayout(*lay, engine.library(), layoutPath);
  if (out.empty() || !haveFrame) return 0;
  std::vector<int> frames;
  for (int f = f0; f <= f1; f += step) frames.push_back(f);
  std::atomic<size_t> nextIdx{0};
  std::atomic<int> failures{0};
  auto worker = [&]() {
    ImageF frame;
    for (size_t k; (k = nextIdx++) < frames.size();) {
      const int f = frames[k];
      auto s0 = std::chrono::steady_clock::now();
      engine.render(src, id, p, f, frame);
      auto s1 = std::chrono::steady_clock::now();
      char name[4096];
      std::snprintf(name, sizeof name, out.c_str(), f);
      std::string e;
      if (!savePng8(name, frame, &e)) { std::fprintf(stderr, "%s\n", e.c_str()); failures++; }
      if (timing) std::printf("frame %d: %.1f ms -> %s\n", f, std::chrono::duration<double, std::milli>(s1 - s0).count(), name);
    }
  };
  std::vector<std::thread> pool;
  for (int t = 0; t < std::min<int>(threads, (int)frames.size()); ++t) pool.emplace_back(worker);
  for (auto& t : pool) t.join();
  return failures ? 1 : 0;
}
