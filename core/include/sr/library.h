// The symbol library: vector paths plus metadata, parsed from one data file
// (core/data/symbols.srl, compiled into the binary). See that file for the
// format. Also provides path flattening and tag/lettering layout.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "sr/math.h"

namespace sr {

enum class Family { Lines = 0, Instruments = 1, Valves = 2, Equipment = 3 };

struct PathCmd {
  enum Kind { Move, Line, Close, Circle, Arc, Ellipse, Rect } kind;
  double a[6] = {0, 0, 0, 0, 0, 0};  // Move/Line: x y; Circle: cx cy r;
                                     // Arc: cx cy r a0 a1 (deg); Ellipse: cx cy rx ry a0 a1;
                                     // Rect: x y w h
  bool ccw = false;
};
using Path = std::vector<PathCmd>;

struct Polyline {
  std::vector<Vec2> pts;
  bool closed = false;
};

// Flatten a path into polylines in the same coordinate space. `tol` is the
// maximum chord error for curves, in path units.
std::vector<Polyline> flattenPath(const Path& path, double tol);

struct DrawOp {
  enum Kind { Stroke, Fill, Text, Tag } kind = Stroke;
  Path path;
  double dashOn = 0, dashOff = 0;  // Stroke: dash pattern in unit coords (0 = solid)
  std::string text;                // Text
  double x = 0, y = 0, size = 0;   // Text
  bool tagLine = false;            // Tag: placed either side of a horizontal line
};

struct Symbol {
  std::string id, name;
  Family family = Family::Lines;
  bool inLine = false;
  int variants = 1;
  std::vector<DrawOp> ops;
};

struct Library {
  std::vector<Symbol> symbols;
  std::vector<std::pair<std::string, std::string>> tags;  // (letters, loop number)
  std::map<char, Path> glyphs;

  // Parse the library format. Returns nullptr and sets `error` on failure.
  static std::shared_ptr<const Library> parse(const std::string& text, std::string* error);
  // The library compiled into the binary (core/data/symbols.srl).
  static const Library& builtin();

  int indexOf(const std::string& id) const;
};

// A run of lettering, resolved to strokes in unit coordinates.
struct TextRun {
  std::string text;
  double cx, cy, size;  // centre and em size
};

// The tag text for an instrument variant: letters over loop number, with
// the optional area prefix on the number line ("12-101").
std::vector<TextRun> tagRuns(const Library& lib, int variant, bool line, const std::string& prefix);

// Lettering strokes for a run, as polylines in unit coordinates, plus the
// stroke width (unit coordinates) to draw them with.
std::vector<Polyline> letteringStrokes(const Library& lib, const TextRun& run, double* strokeWidth);

// Width of a run in em units.
double letteringWidthEm(const std::string& text);

}  // namespace sr
