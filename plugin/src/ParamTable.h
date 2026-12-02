// The Effect Controls table: all 41 controls of the spec, in the spec's
// order, with the eight group topics, as data. SDK-free so it can be tested
// without After Effects; SchematicResolve.cpp turns it into PF_ADD_* calls.
//
// Compatibility rules (spec, Versioning): never remove or reorder an entry in
// a released version, never change a disk ID. New controls go at the end of
// their group with PF_ParamFlag_USE_VALUE_FOR_OLD_PROJECTS.
#pragma once
#include <cstdint>

namespace srplug {

enum class PType { TopicStart, TopicEnd, Layer, Popup, Slider, Checkbox, Color };
enum class Unit { None, Percent, Pixels, Frames, Cells };

enum class Group { Source, Drawing, Grid, Symbols, Look, Connections, BuildIn, Resolve };

// Every entry of the parameter list after AE's implicit input layer (index 0).
// The AE parameter index of an entry is its enum value + 1.
enum ParamId : int {
  P_TOPIC_SOURCE = 0,
  P_SOURCE_LAYER,
  P_STEADY_MOTION,
  P_TOPIC_SOURCE_END,
  P_TOPIC_DRAWING,
  P_SHAPES_DRAW_BY,
  P_STENCIL_INK,
  P_SMALLEST_SYMBOL,
  P_LARGEST_SYMBOL,
  P_TOPIC_DRAWING_END,
  P_TOPIC_GRID,
  P_CELL_SIZE,
  P_ROTATION,
  P_EDGE_SENSITIVITY,
  P_TOPIC_GRID_END,
  P_TOPIC_SYMBOLS,
  P_FAM_LINES,
  P_FAM_INSTRUMENTS,
  P_FAM_VALVES,
  P_FAM_EQUIPMENT,
  P_CONTRAST,
  P_BLANK_THRESHOLD,
  P_TAG_PREFIX,
  P_TOPIC_SYMBOLS_END,
  P_TOPIC_LOOK,
  P_LOOK,
  P_PAPER_COLOUR,
  P_INK_COLOUR,
  P_LINE_WEIGHT,
  P_SOURCE_GHOST,
  P_PAPER_TEXTURE,
  P_TOPIC_LOOK_END,
  P_TOPIC_CONNECTIONS,
  P_CONNECTING_LINES,
  P_REACH,
  P_DENSITY,
  P_TONE_MATCH,
  P_PROCESS_LINE_WEIGHT,
  P_SIGNAL_LINES,
  P_FLOW_ARROWS,
  P_TOPIC_CONNECTIONS_END,
  P_TOPIC_BUILD,
  P_BUILD_START,
  P_BUILD_DURATION,
  P_BUILD_PROGRESS,
  P_ORDER,
  P_POP_OVERSHOOT,
  P_TOPIC_BUILD_END,
  P_TOPIC_RESOLVE,
  P_RESOLVE_START,
  P_RESOLVE_DURATION,
  P_RESOLVE_PROGRESS,
  P_RESOLVE_MODE,
  P_OVERLAP,
  P_RANDOM_SEED,
  P_SHOW_KEY,
  P_TOPIC_RESOLVE_END,
  P_COUNT
};

inline int aeIndex(ParamId id) { return (int)id + 1; }

struct ParamDef {
  ParamId id;
  const char* name;
  Group group;
  PType type;
  double validMin, validMax;    // sliders
  double sliderMin, sliderMax;  // sliders: the scrub range shown
  double dflt;                  // slider value, popup choice (1-based), checkbox 0/1, colour 0xRRGGBB
  int precision;                // sliders: decimal places shown
  Unit unit;
  const char* popupItems;       // "A|B|C"
  bool isStatic;                // PF_ParamFlag_CANNOT_TIME_VARY
  bool supervise;               // PF_ParamFlag_SUPERVISE (drives visibility of others)
  bool startCollapsed;          // topics: PF_ParamFlag_START_COLLAPSED
  int diskId;                   // stable forever
  // Controls added after the first release (spec, Versioning): the value a
  // project saved before the control existed gets, through
  // PF_ParamFlag_USE_VALUE_FOR_OLD_PROJECTS, so it renders as it did.
  // -1 = an original control.
  double oldProjectValue = -1;
};

const ParamDef* paramTable();         // P_COUNT entries, indexed by ParamId
const ParamDef& param(ParamId id);
int controlCount();                   // entries that are not topics (41)

}  // namespace srplug
