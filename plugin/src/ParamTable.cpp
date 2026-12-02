#include "ParamTable.h"

namespace srplug {

namespace {

constexpr double kNA = 0;

#define TOPIC(id, name, grp, collapsed, disk) \
  {id, name, grp, PType::TopicStart, kNA, kNA, kNA, kNA, kNA, 0, Unit::None, nullptr, false, false, collapsed, disk}
#define TOPIC_END(id, grp, disk) \
  {id, "", grp, PType::TopicEnd, kNA, kNA, kNA, kNA, kNA, 0, Unit::None, nullptr, false, false, false, disk}
#define SLIDER(id, name, grp, vmin, vmax, smin, smax, def, prec, unit, stat, disk) \
  {id, name, grp, PType::Slider, vmin, vmax, smin, smax, def, prec, unit, nullptr, stat, false, false, disk}
#define POPUP(id, name, grp, items, def, stat, sup, disk) \
  {id, name, grp, PType::Popup, kNA, kNA, kNA, kNA, def, 0, Unit::None, items, stat, sup, false, disk}
#define CHECK(id, name, grp, def, disk) \
  {id, name, grp, PType::Checkbox, 0, 1, 0, 1, def, 0, Unit::None, nullptr, false, false, false, disk}
#define COLOUR(id, name, grp, rgb, disk) \
  {id, name, grp, PType::Color, kNA, kNA, kNA, kNA, (double)rgb, 0, Unit::None, nullptr, false, false, false, disk}

const ParamDef kTable[P_COUNT] = {
    TOPIC(P_TOPIC_SOURCE, "Source", Group::Source, false, 100),
    {P_SOURCE_LAYER, "Source Layer", Group::Source, PType::Layer, kNA, kNA, kNA, kNA, kNA, 0, Unit::None, nullptr, false, false, false, 1},
    // Added in phase 3 (moving footage): on when applied, off in older projects.
    {P_STEADY_MOTION, "Steady Motion", Group::Source, PType::Checkbox, 0, 1, 0, 1, 1, 0, Unit::None, nullptr, false, false, false, 41, 0},
    TOPIC_END(P_TOPIC_SOURCE_END, Group::Source, 101),

    TOPIC(P_TOPIC_DRAWING, "Drawing", Group::Drawing, false, 102),
    POPUP(P_SHAPES_DRAW_BY, "Shapes Draw By", Group::Drawing, "Halftone|Symbol choice|Contours", 1, true, false, 2),
    POPUP(P_STENCIL_INK, "Stencil Ink", Group::Drawing, "Photo through stencil|Flat ink", 1, false, false, 3),
    SLIDER(P_SMALLEST_SYMBOL, "Smallest Symbol", Group::Drawing, 5, 100, 5, 100, 30, 0, Unit::Percent, false, 4),
    SLIDER(P_LARGEST_SYMBOL, "Largest Symbol", Group::Drawing, 60, 180, 60, 180, 125, 0, Unit::Percent, false, 5),
    TOPIC_END(P_TOPIC_DRAWING_END, Group::Drawing, 103),

    TOPIC(P_TOPIC_GRID, "Grid", Group::Grid, false, 104),
    SLIDER(P_CELL_SIZE, "Cell Size", Group::Grid, 4, 96, 4, 96, 20, 1, Unit::Pixels, false, 6),
    POPUP(P_ROTATION, "Rotation", Group::Grid, "Orthogonal|45 Degrees|Free", 1, false, false, 7),
    SLIDER(P_EDGE_SENSITIVITY, "Edge Sensitivity", Group::Grid, 0, 100, 0, 100, 30, 0, Unit::Percent, false, 8),
    TOPIC_END(P_TOPIC_GRID_END, Group::Grid, 105),

    TOPIC(P_TOPIC_SYMBOLS, "Symbols", Group::Symbols, false, 106),
    CHECK(P_FAM_LINES, "Lines & fittings", Group::Symbols, 1, 9),
    CHECK(P_FAM_INSTRUMENTS, "Instruments", Group::Symbols, 1, 10),
    CHECK(P_FAM_VALVES, "Valves", Group::Symbols, 1, 11),
    CHECK(P_FAM_EQUIPMENT, "Equipment", Group::Symbols, 1, 12),
    SLIDER(P_CONTRAST, "Contrast", Group::Symbols, 50, 250, 50, 250, 150, 0, Unit::Percent, false, 13),
    SLIDER(P_BLANK_THRESHOLD, "Blank Threshold", Group::Symbols, 0, 60, 0, 60, 16, 0, Unit::Percent, false, 14),
    // AE effects have no text parameter; the area code is a number (0 = none).
    SLIDER(P_TAG_PREFIX, "Tag Prefix", Group::Symbols, 0, 9999, 0, 99, 0, 0, Unit::None, true, 15),
    TOPIC_END(P_TOPIC_SYMBOLS_END, Group::Symbols, 107),

    TOPIC(P_TOPIC_LOOK, "Look", Group::Look, true, 108),
    POPUP(P_LOOK, "Look", Group::Look, "Drafting ink|Blueprint|Torus orange|Redline|Custom", 1, false, true, 16),
    COLOUR(P_PAPER_COLOUR, "Paper Colour", Group::Look, 0xe9e3d3, 17),
    COLOUR(P_INK_COLOUR, "Ink Colour", Group::Look, 0x1f1c17, 18),
    SLIDER(P_LINE_WEIGHT, "Line Weight", Group::Look, 0.25, 6, 0.25, 6, 1.4, 2, Unit::Pixels, false, 19),
    SLIDER(P_SOURCE_GHOST, "Source Ghost", Group::Look, 0, 60, 0, 60, 8, 0, Unit::Percent, false, 20),
    SLIDER(P_PAPER_TEXTURE, "Paper Texture", Group::Look, 0, 100, 0, 100, 0, 0, Unit::Percent, false, 21),
    TOPIC_END(P_TOPIC_LOOK_END, Group::Look, 109),

    TOPIC(P_TOPIC_CONNECTIONS, "Connections", Group::Connections, false, 110),
    POPUP(P_CONNECTING_LINES, "Connecting Lines", Group::Connections, "Off|Straight runs|Elbows|Both", 4, false, false, 22),
    SLIDER(P_REACH, "Reach", Group::Connections, 1, 8, 1, 8, 3, 0, Unit::Cells, false, 23),
    SLIDER(P_DENSITY, "Density", Group::Connections, 0, 100, 0, 100, 45, 0, Unit::Percent, false, 24),
    SLIDER(P_TONE_MATCH, "Tone Match", Group::Connections, 0, 100, 0, 100, 55, 0, Unit::Percent, false, 25),
    SLIDER(P_PROCESS_LINE_WEIGHT, "Process Line Weight", Group::Connections, 0.25, 6, 0.25, 6, 1.3, 2, Unit::Pixels, false, 26),
    POPUP(P_SIGNAL_LINES, "Signal Lines", Group::Connections, "Electrical|Pneumatic|Mixed", 3, false, false, 27),
    CHECK(P_FLOW_ARROWS, "Flow Arrows", Group::Connections, 1, 28),
    TOPIC_END(P_TOPIC_CONNECTIONS_END, Group::Connections, 111),

    TOPIC(P_TOPIC_BUILD, "Build-in", Group::BuildIn, true, 112),
    SLIDER(P_BUILD_START, "Build Start", Group::BuildIn, -600, 600, -600, 600, 0, 0, Unit::Frames, false, 29),
    SLIDER(P_BUILD_DURATION, "Build Duration", Group::BuildIn, 1, 600, 1, 600, 54, 0, Unit::Frames, false, 30),
    SLIDER(P_BUILD_PROGRESS, "Build Progress", Group::BuildIn, 0, 100, 0, 100, 0, 1, Unit::Percent, false, 31),
    POPUP(P_ORDER, "Order", Group::BuildIn,
          "Sweep left to right|Sweep right to left|Top down|Centre out|Darkest first|Random", 1, false, false, 32),
    SLIDER(P_POP_OVERSHOOT, "Pop Overshoot", Group::BuildIn, 0, 100, 0, 100, 60, 0, Unit::Percent, false, 33),
    TOPIC_END(P_TOPIC_BUILD_END, Group::BuildIn, 113),

    TOPIC(P_TOPIC_RESOLVE, "Resolve", Group::Resolve, false, 114),
    SLIDER(P_RESOLVE_START, "Resolve Start", Group::Resolve, -600, 600, -600, 600, 76, 0, Unit::Frames, false, 34),
    SLIDER(P_RESOLVE_DURATION, "Resolve Duration", Group::Resolve, 1, 600, 1, 600, 44, 0, Unit::Frames, false, 35),
    SLIDER(P_RESOLVE_PROGRESS, "Resolve Progress", Group::Resolve, 0, 100, 0, 100, 0, 1, Unit::Percent, false, 36),
    POPUP(P_RESOLVE_MODE, "Mode", Group::Resolve, "Cell dissolve|Crossfade|Luma", 1, false, false, 37),
    SLIDER(P_OVERLAP, "Overlap", Group::Resolve, 0, 90, 0, 90, 45, 0, Unit::Percent, false, 38),
    SLIDER(P_RANDOM_SEED, "Random Seed", Group::Resolve, 0, 99999, 0, 99999, 1928, 0, Unit::None, true, 39),
    CHECK(P_SHOW_KEY, "Show Key", Group::Resolve, 0, 40),
    TOPIC_END(P_TOPIC_RESOLVE_END, Group::Resolve, 115),
};

#undef TOPIC
#undef TOPIC_END
#undef SLIDER
#undef POPUP
#undef CHECK
#undef COLOUR

}  // namespace

const ParamDef* paramTable() { return kTable; }
const ParamDef& param(ParamId id) { return kTable[id]; }
int controlCount() {
  int n = 0;
  for (const auto& d : kTable)
    if (d.type != PType::TopicStart && d.type != PType::TopicEnd) ++n;
  return n;
}

}  // namespace srplug
