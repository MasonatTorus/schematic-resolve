// The Effect Controls table against the spec's parameter table, and the
// mapping to core parameters.
#include <cmath>
#include <cstring>
#include <set>
#include <string>

#include "ParamMapping.h"
#include "ParamTable.h"
#include "sr/paramio.h"
#include "test.h"

using namespace srplug;

TEST(forty_one_controls_in_spec_order) {
  // The spec's Parameters table, top to bottom.
  const char* spec[] = {"Source Layer", "Steady Motion", "Shapes Draw By", "Stencil Ink", "Smallest Symbol", "Largest Symbol",
                        "Cell Size", "Rotation", "Edge Sensitivity", "Lines & fittings", "Instruments", "Valves",
                        "Equipment", "Contrast", "Blank Threshold", "Tag Prefix", "Look", "Paper Colour", "Ink Colour",
                        "Line Weight", "Source Ghost", "Paper Texture", "Connecting Lines", "Reach", "Density",
                        "Tone Match", "Process Line Weight", "Signal Lines", "Flow Arrows", "Build Start",
                        "Build Duration", "Build Progress", "Order", "Pop Overshoot", "Resolve Start",
                        "Resolve Duration", "Resolve Progress", "Mode", "Overlap", "Random Seed", "Show Key"};
  CHECK(controlCount() == 41);
  int k = 0;
  for (int i = 0; i < P_COUNT; ++i) {
    const ParamDef& d = paramTable()[i];
    CHECK_MSG(d.id == i, "entry " << i << " is out of order");
    if (d.type == PType::TopicStart || d.type == PType::TopicEnd) continue;
    CHECK_MSG(k < 41 && std::strcmp(d.name, spec[k]) == 0, "control " << k << " is '" << d.name << "'");
    ++k;
  }
}

TEST(groups_are_topics_in_spec_order) {
  const char* groups[] = {"Source", "Drawing", "Grid", "Symbols", "Look", "Connections", "Build-in", "Resolve"};
  int g = 0, depth = 0;
  for (int i = 0; i < P_COUNT; ++i) {
    const ParamDef& d = paramTable()[i];
    if (d.type == PType::TopicStart) {
      CHECK(depth == 0);
      CHECK_MSG(std::strcmp(d.name, groups[g]) == 0, d.name);
      // Look and Build-in start closed.
      CHECK(d.startCollapsed == (g == 4 || g == 6));
      ++g;
      ++depth;
    } else if (d.type == PType::TopicEnd) {
      --depth;
    } else {
      CHECK(depth == 1);
      CHECK((int)d.group == g - 1);
    }
  }
  CHECK(g == 8 && depth == 0);
}

TEST(disk_ids_are_unique_and_static_flags_match_spec) {
  std::set<int> ids;
  for (int i = 0; i < P_COUNT; ++i) ids.insert(paramTable()[i].diskId);
  CHECK(ids.size() == (size_t)P_COUNT);
  // Static in the spec: Shapes Draw By, Tag Prefix, Random Seed.
  for (int i = 0; i < P_COUNT; ++i) {
    const ParamDef& d = paramTable()[i];
    const bool shouldBeStatic = d.id == P_SHAPES_DRAW_BY || d.id == P_TAG_PREFIX || d.id == P_RANDOM_SEED;
    CHECK_MSG(d.isStatic == shouldBeStatic, d.name);
  }
}

TEST(ranges_and_defaults_match_spec) {
  struct R { ParamId id; double lo, hi, def; };
  const R rows[] = {{P_SMALLEST_SYMBOL, 5, 100, 30}, {P_LARGEST_SYMBOL, 60, 180, 125}, {P_CELL_SIZE, 4, 96, 20},
                    {P_EDGE_SENSITIVITY, 0, 100, 30}, {P_CONTRAST, 50, 250, 150}, {P_BLANK_THRESHOLD, 0, 60, 16},
                    {P_LINE_WEIGHT, .25, 6, 1.4}, {P_SOURCE_GHOST, 0, 60, 8}, {P_PAPER_TEXTURE, 0, 100, 0},
                    {P_REACH, 1, 8, 3}, {P_DENSITY, 0, 100, 45}, {P_TONE_MATCH, 0, 100, 55},
                    {P_PROCESS_LINE_WEIGHT, .25, 6, 1.3}, {P_BUILD_START, -600, 600, 0}, {P_BUILD_DURATION, 1, 600, 54},
                    {P_BUILD_PROGRESS, 0, 100, 0}, {P_POP_OVERSHOOT, 0, 100, 60}, {P_RESOLVE_START, -600, 600, 76},
                    {P_RESOLVE_DURATION, 1, 600, 44}, {P_RESOLVE_PROGRESS, 0, 100, 0}, {P_OVERLAP, 0, 90, 45},
                    {P_RANDOM_SEED, 0, 99999, 1928}};
  for (auto& r : rows) {
    const ParamDef& d = param(r.id);
    CHECK_MSG(d.type == PType::Slider, d.name);
    CHECK_MSG(d.validMin == r.lo && d.validMax == r.hi && d.dflt == r.def, d.name);
    CHECK_MSG(d.sliderMin >= d.validMin && d.sliderMax <= d.validMax, d.name);
  }
  auto items = [](ParamId id) {
    int n = 1;
    for (const char* c = param(id).popupItems; *c; ++c) n += *c == '|';
    return n;
  };
  CHECK(items(P_SHAPES_DRAW_BY) == 3 && items(P_STENCIL_INK) == 2 && items(P_ROTATION) == 3);
  CHECK(items(P_LOOK) == 5 && items(P_CONNECTING_LINES) == 4 && items(P_SIGNAL_LINES) == 3);
  CHECK(items(P_ORDER) == 6 && items(P_RESOLVE_MODE) == 3);
  CHECK(param(P_CONNECTING_LINES).dflt == 4 && param(P_SIGNAL_LINES).dflt == 3);  // Both, Mixed
  CHECK(param(P_SHOW_KEY).dflt == 0 && param(P_FLOW_ARROWS).dflt == 1);
}

TEST(defaults_map_to_core_defaults) {
  // A freshly applied effect must render exactly as the core's defaults.
  const sr::Params mapped = toCoreParams(defaultValues(), RenderContext());
  CHECK(sr::dumpParams(mapped) == sr::dumpParams(sr::Params()));
  CHECK(sr::layoutParamHash(mapped) == sr::layoutParamHash(sr::Params()));
}

TEST(mapping_of_choices_and_overrides) {
  ParamValues pv = defaultValues();
  pv.v[P_LOOK] = 5;
  pv.rgb[P_PAPER_COLOUR] = 0x102030;
  pv.v[P_ORDER] = 4;
  pv.v[P_RESOLVE_MODE] = 3;
  pv.v[P_TAG_PREFIX] = 12;
  pv.v[P_BUILD_PROGRESS] = 40;
  RenderContext ctx;
  ctx.downsample = 0.5;
  sr::Params p = toCoreParams(pv, ctx);
  CHECK(p.look == sr::LookId::Custom);
  CHECK(std::fabs(p.customPaper.g - 0x20 / 255.f) < 1e-6);
  CHECK(p.order == sr::Order::CentreOut);
  CHECK(p.resolveMode == sr::ResolveMode::Luma);
  CHECK(p.tagPrefix == "12");
  CHECK(!p.buildProgress);  // not keyframed: Start and Duration drive the build
  pv.buildProgressKeyframed = true;
  p = toCoreParams(pv, ctx);
  CHECK(p.buildProgress && *p.buildProgress == 40);
  CHECK(p.downsample == 0.5);
  CHECK(isVisible(P_PAPER_COLOUR, pv));
  pv.v[P_LOOK] = 2;
  CHECK(!isVisible(P_INK_COLOUR, pv));
  CHECK(isVisible(P_BUILD_PROGRESS, pv));
  pv.v[P_LOOK] = 99;  // out of range falls back to the default
  CHECK(toCoreParams(pv, ctx).look == sr::LookId::DraftingInk);
}

TEST(controls_added_later_keep_old_projects_as_they_were) {
  // Spec, Versioning: a control added after the first release sits at the end
  // of its group and gives older projects the value that renders them as before.
  const ParamDef& s = param(P_STEADY_MOTION);
  CHECK(s.type == PType::Checkbox && s.dflt == 1 && s.oldProjectValue == 0 && s.diskId == 41);
  CHECK(paramTable()[P_STEADY_MOTION + 1].type == PType::TopicEnd && s.group == Group::Source);
  for (int i = 0; i < P_COUNT; ++i)
    if (i != P_STEADY_MOTION) CHECK_MSG(paramTable()[i].oldProjectValue < 0, paramTable()[i].name);
}
