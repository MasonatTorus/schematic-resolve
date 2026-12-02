#include "sr/library.h"

#include <cctype>
#include <cstdlib>
#include <sstream>
#include <stdexcept>

namespace sr {

extern const char* const kBuiltinSymbolLibrary;  // generated from data/symbols.srl

namespace {

constexpr double kDeg = kPi / 180.0;

std::vector<std::string> splitWs(const std::string& s) {
  std::vector<std::string> out;
  std::istringstream is(s);
  std::string t;
  while (is >> t) out.push_back(t);
  return out;
}

bool parseNum(const std::string& s, double* v) {
  char* end = nullptr;
  *v = std::strtod(s.c_str(), &end);
  return end && *end == 0 && !s.empty();
}

// Parse path tokens starting at index i.
bool parsePath(const std::vector<std::string>& tok, size_t i, Path* out, std::string* err) {
  auto need = [&](size_t n, double* dst) {
    if (i + n > tok.size()) return false;
    for (size_t k = 0; k < n; ++k)
      if (!parseNum(tok[i + k], &dst[k])) return false;
    i += n;
    return true;
  };
  while (i < tok.size()) {
    const std::string c = tok[i++];
    PathCmd cmd;
    bool ok = true;
    if (c == "M") { cmd.kind = PathCmd::Move; ok = need(2, cmd.a); }
    else if (c == "L") { cmd.kind = PathCmd::Line; ok = need(2, cmd.a); }
    else if (c == "Z") { cmd.kind = PathCmd::Close; }
    else if (c == "CIRCLE") { cmd.kind = PathCmd::Circle; ok = need(3, cmd.a); }
    else if (c == "ARC") { cmd.kind = PathCmd::Arc; ok = need(5, cmd.a); }
    else if (c == "ELL") { cmd.kind = PathCmd::Ellipse; ok = need(6, cmd.a); }
    else if (c == "RECT") { cmd.kind = PathCmd::Rect; ok = need(4, cmd.a); }
    else { *err = "unknown path command '" + c + "'"; return false; }
    if (!ok) { *err = "bad arguments to " + c; return false; }
    if ((cmd.kind == PathCmd::Arc || cmd.kind == PathCmd::Ellipse) && i < tok.size() && tok[i] == "ccw") {
      cmd.ccw = true;
      ++i;
    }
    out->push_back(cmd);
  }
  return true;
}

// Canvas arc semantics (HTML spec): returns the swept angle, signed.
double arcSweep(double a0, double a1, bool ccw) {
  const double tau = 2 * kPi;
  if (!ccw) {
    if (a1 - a0 >= tau) return tau;
    double s = std::fmod(a1 - a0, tau);
    if (s < 0) s += tau;
    return s;
  }
  if (a0 - a1 >= tau) return -tau;
  double s = std::fmod(a0 - a1, tau);
  if (s < 0) s += tau;
  return -s;
}

}  // namespace

std::vector<Polyline> flattenPath(const Path& path, double tol) {
  std::vector<Polyline> out;
  Polyline cur;
  bool have = false;  // current subpath exists
  auto flush = [&]() {
    if (have && !cur.pts.empty()) out.push_back(cur);
    cur = Polyline();
    have = false;
  };
  auto lineTo = [&](Vec2 p) {
    if (!have) { cur.pts = {p}; have = true; return; }
    cur.pts.push_back(p);
  };
  auto ellArc = [&](double cx, double cy, double rx, double ry, double a0, double sweep) {
    const double r = std::max(rx, ry);
    double step = 2 * std::acos(std::max(-1.0, 1 - tol / std::max(r, 1e-9)));
    if (!(step > 0)) step = 0.1;
    step = std::min(step, kPi / 8);
    const int n = std::max(2, (int)std::ceil(std::fabs(sweep) / step));
    for (int k = 0; k <= n; ++k) {
      const double a = a0 + sweep * k / n;
      lineTo({cx + rx * std::cos(a), cy + ry * std::sin(a)});
    }
  };
  for (const PathCmd& c : path) {
    switch (c.kind) {
      case PathCmd::Move:
        flush();
        cur.pts = {{c.a[0], c.a[1]}};
        have = true;
        break;
      case PathCmd::Line:
        lineTo({c.a[0], c.a[1]});
        break;
      case PathCmd::Close:
        if (have) {
          cur.closed = true;
          Vec2 start = cur.pts.front();
          flush();
          cur.pts = {start};  // canvas: a new subpath starts at the closed one's start
          have = true;
        }
        break;
      case PathCmd::Circle:
        // canvas arc(cx,cy,r,0,7): joins the current point, then a full turn
        ellArc(c.a[0], c.a[1], c.a[2], c.a[2], 0, 2 * kPi);
        break;
      case PathCmd::Arc:
        ellArc(c.a[0], c.a[1], c.a[2], c.a[2], c.a[3] * kDeg, arcSweep(c.a[3] * kDeg, c.a[4] * kDeg, c.ccw));
        break;
      case PathCmd::Ellipse:
        ellArc(c.a[0], c.a[1], c.a[2], c.a[3], c.a[4] * kDeg, arcSweep(c.a[4] * kDeg, c.a[5] * kDeg, c.ccw));
        break;
      case PathCmd::Rect: {
        flush();
        const double x = c.a[0], y = c.a[1], w = c.a[2], h = c.a[3];
        Polyline r;
        r.pts = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
        r.closed = true;
        out.push_back(r);
        cur.pts = {{x, y}};  // canvas: rect leaves a new subpath at its origin
        have = true;
        break;
      }
    }
  }
  flush();
  // Drop lone points from moveTo-only subpaths (they draw nothing on canvas).
  std::vector<Polyline> res;
  for (auto& p : out)
    if (p.pts.size() >= 2) res.push_back(std::move(p));
  return res;
}

std::shared_ptr<const Library> Library::parse(const std::string& text, std::string* error) {
  auto lib = std::make_shared<Library>();
  std::istringstream is(text);
  std::string line;
  int lineNo = 0;
  Symbol* sym = nullptr;
  auto fail = [&](const std::string& m) {
    if (error) *error = "line " + std::to_string(lineNo) + ": " + m;
    return nullptr;
  };
  while (std::getline(is, line)) {
    ++lineNo;
    const auto hashPos = line.find('#');
    if (hashPos != std::string::npos) line = line.substr(0, hashPos);
    auto tok = splitWs(line);
    if (tok.empty()) continue;
    const std::string& kw = tok[0];
    std::string perr;
    if (kw == "symbol") {
      if (sym) return fail("symbol inside symbol");
      if (tok.size() != 2) return fail("symbol needs an id");
      lib->symbols.push_back(Symbol());
      sym = &lib->symbols.back();
      sym->id = tok[1];
    } else if (kw == "end") {
      if (!sym) return fail("end without symbol");
      sym = nullptr;
    } else if (kw == "tags") {
      std::string rest = line.substr(line.find("tags") + 4);
      std::istringstream ts(rest);
      std::string part;
      while (std::getline(ts, part, '|')) {
        auto t = splitWs(part);
        if (t.size() != 2) return fail("tags entries are '<letters> <number>'");
        lib->tags.emplace_back(t[0], t[1]);
      }
    } else if (kw == "glyph") {
      if (tok.size() < 2 || tok[1].size() != 1) return fail("glyph needs one character");
      Path p;
      if (!parsePath(tok, 2, &p, &perr)) return fail(perr);
      lib->glyphs[tok[1][0]] = p;
    } else {
      if (!sym) return fail("'" + kw + "' outside a symbol");
      if (kw == "name") {
        sym->name = line.substr(line.find("name") + 5);
        while (!sym->name.empty() && std::isspace((unsigned char)sym->name.back())) sym->name.pop_back();
      } else if (kw == "family") {
        if (tok.size() != 2) return fail("family needs a value");
        if (tok[1] == "lines") sym->family = Family::Lines;
        else if (tok[1] == "instruments") sym->family = Family::Instruments;
        else if (tok[1] == "valves") sym->family = Family::Valves;
        else if (tok[1] == "equipment") sym->family = Family::Equipment;
        else return fail("unknown family " + tok[1]);
      } else if (kw == "inline") {
        sym->inLine = true;
      } else if (kw == "variants") {
        double v;
        if (tok.size() != 2 || !parseNum(tok[1], &v) || v < 1) return fail("bad variants");
        sym->variants = (int)v;
      } else if (kw == "stroke" || kw == "fill") {
        DrawOp op;
        op.kind = kw == "stroke" ? DrawOp::Stroke : DrawOp::Fill;
        size_t i = 1;
        if (i < tok.size() && tok[i].rfind("dash=", 0) == 0) {
          const std::string d = tok[i].substr(5);
          const auto comma = d.find(',');
          if (comma == std::string::npos || !parseNum(d.substr(0, comma), &op.dashOn) ||
              !parseNum(d.substr(comma + 1), &op.dashOff))
            return fail("dash=on,off");
          ++i;
        }
        if (!parsePath(tok, i, &op.path, &perr)) return fail(perr);
        sym->ops.push_back(op);
      } else if (kw == "text") {
        DrawOp op;
        op.kind = DrawOp::Text;
        if (tok.size() != 5 || !parseNum(tok[2], &op.x) || !parseNum(tok[3], &op.y) || !parseNum(tok[4], &op.size))
          return fail("text <string> <x> <y> <size>");
        op.text = tok[1];
        sym->ops.push_back(op);
      } else if (kw == "tag") {
        DrawOp op;
        op.kind = DrawOp::Tag;
        if (tok.size() != 2 || (tok[1] != "field" && tok[1] != "line")) return fail("tag field|line");
        op.tagLine = tok[1] == "line";
        sym->ops.push_back(op);
      } else {
        return fail("unknown statement '" + kw + "'");
      }
    }
  }
  if (sym) return fail("missing end");
  if (lib->symbols.empty()) return fail("no symbols");
  for (auto& s : lib->symbols)
    for (auto& op : s.ops)
      if (op.kind == DrawOp::Tag && lib->tags.empty()) return fail("tag used but no tags list");
  return lib;
}

const Library& Library::builtin() {
  static const std::shared_ptr<const Library> lib = [] {
    std::string err;
    auto l = Library::parse(kBuiltinSymbolLibrary, &err);
    if (!l) throw std::runtime_error("built-in symbol library: " + err);
    return l;
  }();
  return *lib;
}

int Library::indexOf(const std::string& id) const {
  for (size_t i = 0; i < symbols.size(); ++i)
    if (symbols[i].id == id) return (int)i;
  return -1;
}

// Lettering metrics: monospace advance 0.6 em, cap height 0.7 em (the
// proportions of IBM Plex Mono, which the prototype uses).
namespace {
constexpr double kAdvanceEm = 0.6;
constexpr double kCapEm = 0.7;
constexpr double kBodyEm = kCapEm * 4.0 / 6.0;  // glyph body width (4 of 6 grid units)
constexpr double kStrokeEm = 0.1;               // semibold-ish stem
constexpr double kBubbleTextWidth = 0.46;       // widest run that fits inside a 0.6 bubble
}  // namespace

double letteringWidthEm(const std::string& text) {
  if (text.empty()) return 0;
  return (text.size() - 1) * kAdvanceEm + kBodyEm;
}

std::vector<TextRun> tagRuns(const Library& lib, int variant, bool line, const std::string& prefix) {
  std::vector<TextRun> runs;
  if (lib.tags.empty()) return runs;
  const auto& t = lib.tags[(size_t)variant % lib.tags.size()];
  const std::string& letters = t.first;
  std::string number = prefix.empty() ? t.second : prefix + "-" + t.second;
  double ls = letters.size() > 2 ? 0.15 : 0.17;
  double ns = 0.13;
  ls = std::min(ls, kBubbleTextWidth / letteringWidthEm(letters));
  ns = std::min(ns, kBubbleTextWidth / letteringWidthEm(number));
  runs.push_back({letters, 0, line ? -0.1 : -0.07, ls});
  runs.push_back({number, 0, line ? 0.12 : 0.1, ns});
  return runs;
}

std::vector<Polyline> letteringStrokes(const Library& lib, const TextRun& run, double* strokeWidth) {
  std::vector<Polyline> out;
  const double unit = run.size * kCapEm / 6.0;  // one glyph grid unit
  const double w = letteringWidthEm(run.text) * run.size;
  double x0 = run.cx - w / 2;
  const double y0 = run.cy - 3 * unit;  // cap height centred on cy
  for (char ch : run.text) {
    auto it = lib.glyphs.find((char)std::toupper((unsigned char)ch));
    if (it != lib.glyphs.end()) {
      for (auto& pl : flattenPath(it->second, 0.05)) {
        Polyline q;
        q.closed = pl.closed;
        for (auto& p : pl.pts) q.pts.push_back({x0 + p.x * unit, y0 + p.y * unit});
        out.push_back(q);
      }
    }
    x0 += kAdvanceEm * run.size;
  }
  if (strokeWidth) *strokeWidth = kStrokeEm * run.size;
  return out;
}

}  // namespace sr
