#include <cmath>
#include <set>

#include "sr/atlas.h"
#include "sr/hash.h"
#include "sr/layout.h"
#include "sr/library.h"
#include "sr/paramio.h"
#include "sr/raster.h"
#include "sr/timing.h"
#include "test.h"

using namespace sr;

TEST(hash_matches_reference_js) {
  // Values computed by core/tests/golden/srhash.js under node.
  CHECK(hash3(0, 0, 0) == 3535604876u);
  CHECK(hash3(1928, 0, 1) == 1318495782u);
  CHECK(hash3(1928, 123, 4) == 876489183u);
  CHECK(hash3(4294967295u, 99999, 40) == 2363234190u);
  CHECK(hash3(7, 2303, 32) == 1739513009u);
}

TEST(hash_is_roughly_uniform) {
  int bins[10] = {0};
  for (uint32_t i = 0; i < 100000; ++i) bins[(int)(hashUnit(1928, i, Purpose::Jitter) * 10)]++;
  for (int b : bins) CHECK_MSG(b > 9500 && b < 10500, "bin " << b);
  // Purposes are independent: runner-up and jitter differ for the same cell.
  int same = 0;
  for (uint32_t i = 0; i < 1000; ++i)
    same += (hashUnit(1, i, Purpose::Jitter) < .5) == (hashUnit(1, i, Purpose::RunnerUp) < .5);
  CHECK(same > 430 && same < 570);
}

TEST(library_has_the_spec_symbol_set) {
  const Library& lib = Library::builtin();
  CHECK(lib.symbols.size() == 23);
  struct Row { const char* id; Family f; bool inl; };
  const Row rows[] = {
      {"pipe", Family::Lines, true},          {"flow", Family::Lines, true},
      {"reducer", Family::Lines, true},       {"field", Family::Instruments, false},
      {"panel", Family::Instruments, false},  {"behind", Family::Instruments, false},
      {"dcs", Family::Instruments, false},    {"plc", Family::Instruments, false},
      {"comp", Family::Instruments, false},   {"gate", Family::Valves, true},
      {"globe", Family::Valves, true},        {"ball", Family::Valves, true},
      {"check", Family::Valves, true},        {"gateNC", Family::Valves, true},
      {"cvd", Family::Valves, true},          {"cvm", Family::Valves, true},
      {"psv", Family::Valves, false},         {"pump", Family::Equipment, false},
      {"compr", Family::Equipment, false},    {"hx", Family::Equipment, false},
      {"tank", Family::Equipment, false},     {"column", Family::Equipment, false},
      {"packed", Family::Equipment, false}};
  for (auto& r : rows) {
    const int i = lib.indexOf(r.id);
    CHECK_MSG(i >= 0, r.id);
    if (i < 0) continue;
    CHECK_MSG(lib.symbols[i].family == r.f, r.id);
    CHECK_MSG(lib.symbols[i].inLine == r.inl, r.id);
    CHECK_MSG(lib.symbols[i].variants == (r.f == Family::Instruments ? 12 : 1), r.id);
    CHECK_MSG(!lib.symbols[i].name.empty(), r.id);
  }
  CHECK(lib.tags.size() == 12);
  // Every character an instrument tag or prefix can use has a glyph.
  for (char c : std::string("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-"))
    CHECK_MSG(lib.glyphs.count(c) == 1, "glyph " << c);
  for (auto& t : lib.tags)
    for (char c : t.first + t.second) CHECK(lib.glyphs.count(c) == 1);
}

TEST(library_parser_reports_errors) {
  std::string err;
  CHECK(!Library::parse("symbol x\n stroke M 0 0 Q 1 1\nend\n", &err));
  CHECK(err.find("line 2") != std::string::npos);
  CHECK(!Library::parse("symbol x\n", &err));
  auto ok = Library::parse("symbol x\n family valves\n inline\n stroke M -0.5 0 L 0.5 0\nend\n", &err);
  CHECK(ok && ok->symbols.size() == 1 && ok->symbols[0].inLine);
}

TEST(path_flattening_follows_canvas_arc_rules) {
  // Anticlockwise half circle from 0 to 180 degrees goes through -90 (up, y negative).
  Path p{{PathCmd::Arc, {0, 0, 1, 0, 180}, true}};
  auto pl = flattenPath(p, 0.001);
  CHECK(pl.size() == 1);
  double minY = 1;
  for (auto& v : pl[0].pts) minY = std::min(minY, v.y);
  CHECK_NEAR(minY, -1, 1e-3);
  CHECK_NEAR(pl[0].pts.front().x, 1, 1e-12);
  CHECK_NEAR(pl[0].pts.back().x, -1, 1e-12);
  // A line before an arc joins the arc start (canvas arc semantics).
  Path q{{PathCmd::Move, {5, 5}}, {PathCmd::Circle, {0, 0, 1}}};
  auto ql = flattenPath(q, 0.01);
  CHECK(ql.size() == 1 && ql[0].pts[0].x == 5 && ql[0].pts[1].x == 1);
}

TEST(raster_coverage_is_area_accurate) {
  RasterScratch s;
  // A 10x10 square at a half-pixel offset covers exactly 100 pixels of area.
  AlphaPlane a(32, 32);
  Polyline sq;
  sq.pts = {{3.5, 3.5}, {13.5, 3.5}, {13.5, 13.5}, {3.5, 13.5}};
  fillPolygons({sq}, 1.f, a, s);
  double sum = 0;
  for (float v : a.a) sum += v;
  CHECK_NEAR(sum, 100, 0.01);
  // Overlapping polygons under nonzero cover their union once.
  AlphaPlane b(32, 32);
  Polyline sq2 = sq;
  for (auto& v : sq2.pts) v.x += 5;
  fillPolygons({sq, sq2}, 1.f, b, s);
  sum = 0;
  for (float v : b.a) sum += v;
  CHECK_NEAR(sum, 150, 0.01);
  // A horizontal round-capped stroke 2 px wide, 20 long: area 2*20 + pi.
  AlphaPlane c(40, 16);
  Polyline ln;
  ln.pts = {{10, 8}, {30, 8}};
  strokeRound({ln}, 2, 1.f, c, s);
  sum = 0;
  for (float v : c.a) sum += v;
  CHECK_NEAR(sum, 40 + kPi, 0.35);
  // Butt-capped: exactly 2*20.
  AlphaPlane d(40, 16);
  strokeButt({ln}, 2, 1.f, d, s);
  sum = 0;
  for (float v : d.a) sum += v;
  CHECK_NEAR(sum, 40, 0.01);
}

TEST(dashes_follow_the_pattern) {
  Polyline l;
  l.pts = {{0, 0}, {10, 0}};
  auto d = dashPolylines({l}, 2, 1);
  CHECK(d.size() == 4);  // [0,2] [3,5] [6,8] [9,10]
  CHECK_NEAR(d[1].pts[0].x, 3, 1e-12);
  CHECK_NEAR(d[3].pts.back().x, 10, 1e-12);
}

TEST(time_model_matches_spec_formulas) {
  Params p;  // Build 0 / 54, Resolve 76 / 44, Overlap 45%
  BuildClock b = buildClock(p, 30);
  CHECK_NEAR(b.popLen, 54 * .22, 1e-12);
  CHECK_NEAR(b.span, 54 - 54 * .22, 1e-12);
  CHECK_NEAR(cellBuildP(b, 0.5), (30 - 0.5 * b.span) / b.popLen, 1e-12);
  // Short builds clamp popLen at 3 frames.
  p.buildDuration = 10;
  CHECK_NEAR(buildClock(p, 0).popLen, 3, 1e-12);
  p.buildDuration = 54;
  // Scale/alpha.
  CHECK_NEAR(buildScale(1, .6), 1, 1e-12);
  CHECK_NEAR(buildScale(0, .6), 0, 1e-12);
  CHECK(buildScale(0.7, 1) > 1.0);  // overshoot
  CHECK_NEAR(buildAlpha(0.2), 0.5, 1e-12);
  // Links: start 0.6 popLen after the later end, 1.4 popLen to draw.
  const double start = 0.8 * b.span + 0.6 * b.popLen;
  BuildClock b2 = b;
  b2.t = start;
  CHECK_NEAR(linkDrawP(b2, 0.2, 0.8), 0, 1e-12);
  b2.t = start + 0.7 * b.popLen;
  CHECK_NEAR(linkDrawP(b2, 0.2, 0.8), 0.5, 1e-12);
  // Resolve.
  CHECK_NEAR(resolveClock(p, 98).r, 22.0 / 44, 1e-12);
  const double rp = cellResolveP(0.5, 0.3);
  CHECK_NEAR(rp, (0.5 - 0.3 * .62) / .38, 1e-12);
  CHECK_NEAR(sourceAlpha(0.275, .45), 0.5, 1e-12);
  CHECK_NEAR(stencilAlpha(.45 + .55 / 2, .45), 0.5, 1e-12);
  CHECK_NEAR(stencilAlpha(-1, .45), 1, 1e-12);
}

TEST(progress_overrides_replace_the_frame_formula) {
  Params p;
  p.buildProgress = 0;
  CHECK(cellBuildP(buildClock(p, 500), 0) <= 0);
  p.buildProgress = 100;
  BuildClock b = buildClock(p, -500);
  CHECK(cellBuildP(b, 1) >= 1);                 // every symbol landed
  CHECK_NEAR(linkDrawP(b, 1, 1), 1, 1e-12);     // and every link drawn
  p.resolveProgress = 50;
  CHECK_NEAR(resolveClock(p, 0).r, 0.5, 1e-12);
  CHECK_NEAR(resolveClock(p, 9999).r, 0.5, 1e-12);
}

TEST(arrival_orders) {
  CHECK_NEAR(arrivalFor(Order::SweepLR, 0, .5, 0, 0, .5625), 0, 1e-12);
  CHECK_NEAR(arrivalFor(Order::SweepLR, 1, .5, 0, 0, .5625), .88, 1e-12);
  CHECK_NEAR(arrivalFor(Order::SweepRL, 1, .5, 0, 0, .5625), 0, 1e-12);
  CHECK_NEAR(arrivalFor(Order::TopDown, .5, 1, 0, 0, .5625), .88, 1e-12);
  CHECK_NEAR(arrivalFor(Order::CentreOut, .5, .5, 0, 1, .5625), .15, 1e-12);
  CHECK_NEAR(arrivalFor(Order::DarkestFirst, .5, .5, 1, 0, .5625), 0, 1e-12);
  CHECK_NEAR(arrivalFor(Order::Random, .1, .9, .3, .42, .5625), .42, 1e-12);
}

TEST(js_hypot_matches_v8_on_known_values) {
  // V8: Math.hypot(3,4) === 5, Math.hypot(1,1) === 1.4142135623730951
  CHECK(jsHypot(3, 4) == 5);
  CHECK(jsHypot(1, 1) == 1.4142135623730951);
  CHECK(jsHypot(0, 0) == 0);
}

TEST(coverage_ranks_symbols_light_to_dense) {
  const Library& lib = Library::builtin();
  Params p;
  auto r = rankSymbols(lib, p);
  CHECK(r.size() == 23);
  for (size_t i = 1; i < r.size(); ++i) CHECK(r[i - 1].coverage <= r[i].coverage);
  CHECK(lib.symbols[r.front().symbol].id == "pipe");  // a bare line is the lightest
  p.famInstruments = false;
  CHECK(rankSymbols(lib, p).size() == 17);
  // Heavier line weight raises coverage.
  Params h;
  h.lineWeight = 4;
  CHECK(measureCoverage(lib, lib.symbols[0], 4, "") > measureCoverage(lib, lib.symbols[0], 1.4, ""));
}

TEST(tag_prefix_goes_on_the_number_line) {
  const Library& lib = Library::builtin();
  auto runs = tagRuns(lib, 0, true, "12");
  CHECK(runs.size() == 2);
  CHECK(runs[0].text == "FT");
  CHECK(runs[1].text == "12-101");
  CHECK(letteringWidthEm(runs[1].text) * runs[1].size <= 0.46 + 1e-9);  // fits the bubble
  CHECK(tagRuns(lib, 13, false, "")[0].text == "PT");                    // variants wrap
}

TEST(param_files_round_trip) {
  Params p;
  std::string err;
  CHECK(parseParamText("look = blueprint\ncell_size = 12 # comment\norder=centre_out\nbuild_progress = 40\n", p, &err));
  CHECK(p.look == LookId::Blueprint && p.cellSize == 12 && p.order == Order::CentreOut);
  CHECK(p.buildProgress && *p.buildProgress == 40);
  Params q;
  CHECK(parseParamText(dumpParams(p), q, &err));
  CHECK(dumpParams(q) == dumpParams(p));
  CHECK(!parseParamText("nonsense = 1\n", q, &err));
  CHECK(!parseParamText("look = plaid\n", q, &err));
}

TEST(layout_param_hash_tracks_layout_inputs_only) {
  Params a, b;
  b.buildStart = 10;      // timing: draw only
  b.lineWeight = 1.4;
  b.sourceGhost = 30;
  CHECK(layoutParamHash(a) == layoutParamHash(b));
  b.seed = 1;
  CHECK(layoutParamHash(a) != layoutParamHash(b));
  Params c;
  c.cellSize = 21;
  CHECK(layoutParamHash(a) != layoutParamHash(c));
  CHECK(atlasParamHash(a) != atlasParamHash(c));
}
