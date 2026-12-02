// Readers for the golden files written by golden/make_goldens.mjs.
#pragma once
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "sr/params.h"

struct GoldenCell {
  std::string sym;
  double tone, lum, rot, hs, j, b, rs;
  int v, e;
};
struct GoldenLink {
  int a, b, arrow, n;
  std::string style;
  double P[6];
};
struct GoldenLayout {
  std::map<std::string, std::string> params;  // prototype ids
  int cols = 0, rows = 0;
  double cs = 0;
  std::vector<std::pair<std::string, double>> cov;
  std::vector<GoldenCell> cells;
  std::vector<GoldenLink> links;
};

inline bool readGoldenLayout(const std::string& path, GoldenLayout* g) {
  std::ifstream f(path);
  if (!f) return false;
  std::string line;
  while (std::getline(f, line)) {
    std::istringstream is(line);
    std::string kw;
    is >> kw;
    if (kw == "param") {
      std::string k, v;
      is >> k >> v;
      g->params[k] = v;
    } else if (kw == "grid") {
      is >> g->cols >> g->rows >> g->cs;
    } else if (kw == "cov") {
      std::string id;
      double c;
      is >> id >> c;
      g->cov.emplace_back(id, c);
    } else if (kw == "cell") {
      int i;
      GoldenCell c;
      is >> i >> c.sym >> c.tone >> c.lum >> c.rot >> c.hs >> c.v >> c.j >> c.b >> c.rs >> c.e;
      g->cells.push_back(c);
    } else if (kw == "link") {
      GoldenLink l{};
      is >> l.a >> l.b >> l.style >> l.arrow >> l.n;
      for (int k = 0; k < 2 * l.n; ++k) is >> l.P[k];
      g->links.push_back(l);
    }
  }
  return true;
}

// Map prototype parameter ids/values onto core Params.
inline void applyPrototypeParams(const std::map<std::string, std::string>& m, sr::Params& p) {
  using namespace sr;
  for (auto& [k, v] : m) {
    const double d = std::atof(v.c_str());
    const bool on = v == "true";
    if (k == "draw") p.drawBy = v == "half" ? DrawBy::Halftone : v == "tone" ? DrawBy::SymbolChoice : DrawBy::Contours;
    else if (k == "inkSrc") p.stencilInk = v == "photo" ? StencilInk::Photo : StencilInk::Flat;
    else if (k == "minSize") p.smallestSymbol = d;
    else if (k == "maxSize") p.largestSymbol = d;
    else if (k == "cell") p.cellSize = d;
    else if (k == "snap") p.rotation = v == "ortho" ? Rotation::Orthogonal : v == "diag" ? Rotation::Diagonal45 : Rotation::Free;
    else if (k == "edge") p.edgeSensitivity = d;
    else if (k == "f_pipes") p.famLines = on;
    else if (k == "f_inst") p.famInstruments = on;
    else if (k == "f_valves") p.famValves = on;
    else if (k == "f_equip") p.famEquipment = on;
    else if (k == "contrast") p.contrast = d;
    else if (k == "blank") p.blankThreshold = d;
    else if (k == "look") p.look = v == "ink" ? LookId::DraftingInk : v == "blue" ? LookId::Blueprint : v == "torus" ? LookId::TorusOrange : LookId::Redline;
    else if (k == "lw") p.lineWeight = d;
    else if (k == "ghost") p.sourceGhost = d;
    else if (k == "conn") p.connect = v == "off" ? Connect::Off : v == "grid" ? Connect::Straight : v == "routed" ? Connect::Elbows : Connect::Both;
    else if (k == "reach") p.reach = d;
    else if (k == "linkDen") p.density = d;
    else if (k == "toneMatch") p.toneMatch = d;
    else if (k == "connW") p.processLineWeight = d;
    else if (k == "sigStyle") p.signalLines = v == "elec" ? SignalStyle::Electrical : v == "pneu" ? SignalStyle::Pneumatic : SignalStyle::Mixed;
    else if (k == "arrows") p.flowArrows = on;
    else if (k == "bStart") p.buildStart = d;
    else if (k == "bDur") p.buildDuration = d;
    else if (k == "bOrder") p.order = v == "sweep" ? Order::SweepLR : v == "center" ? Order::CentreOut : v == "dark" ? Order::DarkestFirst : Order::Random;
    else if (k == "pop") p.popOvershoot = d;
    else if (k == "rStart") p.resolveStart = d;
    else if (k == "rDur") p.resolveDuration = d;
    else if (k == "rMode") p.resolveMode = v == "cell" ? ResolveMode::CellDissolve : v == "cross" ? ResolveMode::Crossfade : ResolveMode::Luma;
    else if (k == "overlap") p.overlap = d;
    else if (k == "seed") p.seed = (uint32_t)d;
  }
}
