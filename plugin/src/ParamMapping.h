// Effect Controls values -> core parameters. SDK-free: the AE glue fills a
// ParamValues from checked-out PF_ParamDefs and calls toCoreParams().
#pragma once
#include <cstdint>

#include "ParamTable.h"
#include "sr/params.h"

namespace srplug {

struct ParamValues {
  double v[P_COUNT] = {};        // sliders: value; popups: 1-based choice; checkboxes: 0/1
  uint32_t rgb[P_COUNT] = {};    // colours: 0xRRGGBB (8-bit) ...
  float rgbF[P_COUNT][3] = {};   // ... or float, when the host gives PF_PixelFloat (preferred)
  bool hasFloatColour[P_COUNT] = {};
  bool buildProgressKeyframed = false;
  bool resolveProgressKeyframed = false;
};

// Defaults from the table, as a freshly applied effect would have them.
ParamValues defaultValues();

// Context of the render, not an Effect Control.
struct RenderContext {
  double downsample = 1.0;  // in_data->downsample_x as a ratio
};

sr::Params toCoreParams(const ParamValues& pv, const RenderContext& ctx);

// Visibility for PF_Cmd_UPDATE_PARAMS_UI: Custom colours show only for the
// Custom look. The Progress overrides stay visible: a hidden parameter cannot
// be keyframed from the Effect Controls, so hiding them until keyframed (as
// the spec's UI line could be read) would make them unreachable.
bool isVisible(ParamId id, const ParamValues& pv);

}  // namespace srplug
