#include "sr/paramio.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <sstream>
#include <vector>

namespace sr {

namespace {

std::string trim(std::string s) {
  const char* ws = " \t\r\n";
  s.erase(0, s.find_first_not_of(ws));
  const auto e = s.find_last_not_of(ws);
  if (e == std::string::npos) return "";
  s.erase(e + 1);
  return s;
}

bool num(const std::string& v, double* out) {
  char* end = nullptr;
  *out = std::strtod(v.c_str(), &end);
  return end && *end == 0 && !v.empty();
}

bool boolean(const std::string& v, bool* out) {
  if (v == "on" || v == "true" || v == "1" || v == "yes") { *out = true; return true; }
  if (v == "off" || v == "false" || v == "0" || v == "no") { *out = false; return true; }
  return false;
}

bool colour(const std::string& v, RGB* out) {
  std::string h = v;
  if (!h.empty() && h[0] == '#') h = h.substr(1);
  if (h.size() != 6) return false;
  char* end = nullptr;
  const unsigned long x = std::strtoul(h.c_str(), &end, 16);
  if (*end) return false;
  *out = rgbFromHex((uint32_t)x);
  return true;
}

template <class E>
bool pick(const std::string& v, const std::vector<std::pair<const char*, E>>& opts, E* out) {
  for (auto& o : opts)
    if (v == o.first) { *out = o.second; return true; }
  return false;
}

const std::vector<std::pair<const char*, DrawBy>> kDrawBy = {
    {"halftone", DrawBy::Halftone}, {"symbol_choice", DrawBy::SymbolChoice}, {"contours", DrawBy::Contours}};
const std::vector<std::pair<const char*, StencilInk>> kInk = {{"photo", StencilInk::Photo}, {"flat", StencilInk::Flat}};
const std::vector<std::pair<const char*, Rotation>> kRot = {
    {"orthogonal", Rotation::Orthogonal}, {"45", Rotation::Diagonal45}, {"free", Rotation::Free}};
const std::vector<std::pair<const char*, LookId>> kLook = {{"drafting_ink", LookId::DraftingInk},
                                                           {"blueprint", LookId::Blueprint},
                                                           {"torus_orange", LookId::TorusOrange},
                                                           {"redline", LookId::Redline},
                                                           {"custom", LookId::Custom}};
const std::vector<std::pair<const char*, Connect>> kConn = {
    {"off", Connect::Off}, {"straight", Connect::Straight}, {"elbows", Connect::Elbows}, {"both", Connect::Both}};
const std::vector<std::pair<const char*, SignalStyle>> kSig = {
    {"electrical", SignalStyle::Electrical}, {"pneumatic", SignalStyle::Pneumatic}, {"mixed", SignalStyle::Mixed}};
const std::vector<std::pair<const char*, Order>> kOrder = {{"sweep_lr", Order::SweepLR},     {"sweep_rl", Order::SweepRL},
                                                           {"top_down", Order::TopDown},     {"centre_out", Order::CentreOut},
                                                           {"darkest_first", Order::DarkestFirst}, {"random", Order::Random}};
const std::vector<std::pair<const char*, ResolveMode>> kMode = {
    {"cell", ResolveMode::CellDissolve}, {"crossfade", ResolveMode::Crossfade}, {"luma", ResolveMode::Luma}};

template <class E>
const char* nameOf(const std::vector<std::pair<const char*, E>>& opts, E v) {
  for (auto& o : opts)
    if (o.second == v) return o.first;
  return "?";
}

}  // namespace

bool setParam(Params& p, const std::string& key, const std::string& value, std::string* err) {
  const std::string v = trim(value);
  double d = 0;
  bool ok = true;
  auto N = [&](double* dst) { ok = num(v, dst); };
  auto B = [&](bool* dst) { ok = boolean(v, dst); };
  auto opt = [&](std::optional<double>* dst) {
    if (v == "none" || v.empty()) { dst->reset(); return; }
    ok = num(v, &d);
    if (ok) *dst = d;
  };
  if (key == "draw_by") ok = pick(v, kDrawBy, &p.drawBy);
  else if (key == "stencil_ink") ok = pick(v, kInk, &p.stencilInk);
  else if (key == "smallest_symbol") N(&p.smallestSymbol);
  else if (key == "largest_symbol") N(&p.largestSymbol);
  else if (key == "cell_size") N(&p.cellSize);
  else if (key == "rotation") ok = pick(v, kRot, &p.rotation);
  else if (key == "edge_sensitivity") N(&p.edgeSensitivity);
  else if (key == "lines_fittings") B(&p.famLines);
  else if (key == "instruments") B(&p.famInstruments);
  else if (key == "valves") B(&p.famValves);
  else if (key == "equipment") B(&p.famEquipment);
  else if (key == "contrast") N(&p.contrast);
  else if (key == "blank_threshold") N(&p.blankThreshold);
  else if (key == "tag_prefix") p.tagPrefix = v.substr(0, 4);
  else if (key == "look") ok = pick(v, kLook, &p.look);
  else if (key == "paper_colour") ok = colour(v, &p.customPaper);
  else if (key == "ink_colour") ok = colour(v, &p.customInk);
  else if (key == "line_weight") N(&p.lineWeight);
  else if (key == "source_ghost") N(&p.sourceGhost);
  else if (key == "paper_texture") N(&p.paperTexture);
  else if (key == "connecting_lines") ok = pick(v, kConn, &p.connect);
  else if (key == "reach") N(&p.reach);
  else if (key == "density") N(&p.density);
  else if (key == "tone_match") N(&p.toneMatch);
  else if (key == "process_line_weight") N(&p.processLineWeight);
  else if (key == "signal_lines") ok = pick(v, kSig, &p.signalLines);
  else if (key == "flow_arrows") B(&p.flowArrows);
  else if (key == "build_start") N(&p.buildStart);
  else if (key == "build_duration") N(&p.buildDuration);
  else if (key == "build_progress") opt(&p.buildProgress);
  else if (key == "order") ok = pick(v, kOrder, &p.order);
  else if (key == "pop_overshoot") N(&p.popOvershoot);
  else if (key == "resolve_start") N(&p.resolveStart);
  else if (key == "resolve_duration") N(&p.resolveDuration);
  else if (key == "resolve_progress") opt(&p.resolveProgress);
  else if (key == "resolve_mode") ok = pick(v, kMode, &p.resolveMode);
  else if (key == "overlap") N(&p.overlap);
  else if (key == "random_seed") { ok = num(v, &d) && d >= 0; if (ok) p.seed = (uint32_t)d; }
  else if (key == "show_key") B(&p.showKey);
  else if (key == "downsample") N(&p.downsample);
  else {
    if (err) *err = "unknown parameter '" + key + "'";
    return false;
  }
  if (!ok && err) *err = "bad value '" + v + "' for " + key;
  return ok;
}

bool parseParamText(const std::string& text, Params& p, std::string* err) {
  std::istringstream is(text);
  std::string line;
  int n = 0;
  while (std::getline(is, line)) {
    ++n;
    // '#' starts a comment at the start of a line or when followed by a space,
    // so colours like #e9e3d3 survive.
    for (size_t h = line.find('#'); h != std::string::npos; h = line.find('#', h + 1))
      if (trim(line.substr(0, h)).empty() || h + 1 == line.size() || line[h + 1] == ' ' || line[h + 1] == '\t') {
        line = line.substr(0, h);
        break;
      }
    line = trim(line);
    if (line.empty()) continue;
    const auto eq = line.find('=');
    if (eq == std::string::npos) {
      if (err) *err = "line " + std::to_string(n) + ": expected key = value";
      return false;
    }
    std::string e;
    if (!setParam(p, trim(line.substr(0, eq)), line.substr(eq + 1), &e)) {
      if (err) *err = "line " + std::to_string(n) + ": " + e;
      return false;
    }
  }
  return true;
}

bool loadParamFile(const std::string& path, Params& p, std::string* err) {
  std::ifstream f(path);
  if (!f) {
    if (err) *err = "cannot open " + path;
    return false;
  }
  std::stringstream ss;
  ss << f.rdbuf();
  return parseParamText(ss.str(), p, err);
}

std::string dumpParams(const Params& p) {
  std::ostringstream o;
  auto hex = [](RGB c) {
    char b[16];
    std::snprintf(b, sizeof b, "#%02x%02x%02x", (int)std::lround(c.r * 255), (int)std::lround(c.g * 255),
                  (int)std::lround(c.b * 255));
    return std::string(b);
  };
  auto onoff = [](bool b) { return b ? "on" : "off"; };
  auto optv = [](const std::optional<double>& v) { return v ? std::to_string(*v) : std::string("none"); };
  o << "draw_by = " << nameOf(kDrawBy, p.drawBy) << "\n"
    << "stencil_ink = " << nameOf(kInk, p.stencilInk) << "\n"
    << "smallest_symbol = " << p.smallestSymbol << "\n"
    << "largest_symbol = " << p.largestSymbol << "\n"
    << "cell_size = " << p.cellSize << "\n"
    << "rotation = " << nameOf(kRot, p.rotation) << "\n"
    << "edge_sensitivity = " << p.edgeSensitivity << "\n"
    << "lines_fittings = " << onoff(p.famLines) << "\n"
    << "instruments = " << onoff(p.famInstruments) << "\n"
    << "valves = " << onoff(p.famValves) << "\n"
    << "equipment = " << onoff(p.famEquipment) << "\n"
    << "contrast = " << p.contrast << "\n"
    << "blank_threshold = " << p.blankThreshold << "\n"
    << "tag_prefix = " << p.tagPrefix << "\n"
    << "look = " << nameOf(kLook, p.look) << "\n"
    << "paper_colour = " << hex(p.customPaper) << "\n"
    << "ink_colour = " << hex(p.customInk) << "\n"
    << "line_weight = " << p.lineWeight << "\n"
    << "source_ghost = " << p.sourceGhost << "\n"
    << "paper_texture = " << p.paperTexture << "\n"
    << "connecting_lines = " << nameOf(kConn, p.connect) << "\n"
    << "reach = " << p.reach << "\n"
    << "density = " << p.density << "\n"
    << "tone_match = " << p.toneMatch << "\n"
    << "process_line_weight = " << p.processLineWeight << "\n"
    << "signal_lines = " << nameOf(kSig, p.signalLines) << "\n"
    << "flow_arrows = " << onoff(p.flowArrows) << "\n"
    << "build_start = " << p.buildStart << "\n"
    << "build_duration = " << p.buildDuration << "\n"
    << "build_progress = " << optv(p.buildProgress) << "\n"
    << "order = " << nameOf(kOrder, p.order) << "\n"
    << "pop_overshoot = " << p.popOvershoot << "\n"
    << "resolve_start = " << p.resolveStart << "\n"
    << "resolve_duration = " << p.resolveDuration << "\n"
    << "resolve_progress = " << optv(p.resolveProgress) << "\n"
    << "resolve_mode = " << nameOf(kMode, p.resolveMode) << "\n"
    << "overlap = " << p.overlap << "\n"
    << "random_seed = " << p.seed << "\n"
    << "show_key = " << onoff(p.showKey) << "\n";
  return o.str();
}

}  // namespace sr
