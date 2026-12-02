// Identity, version and flags of the effect, shared by the plugin code
// (GlobalSetup) and the PiPL generator, so the PiPL can never disagree with
// what the code reports. Requires the After Effects SDK headers.
#pragma once
#include "AEConfig.h"
#include "AE_Effect.h"

#define SR_EFFECT_NAME "Schematic Resolve"
#define SR_EFFECT_CATEGORY "Torus"
#define SR_MATCH_NAME "TORUS_SchematicResolve"  // stable forever (spec)
#define SR_SUPPORT_URL "https://usetorus.com"

#define SR_VERSION_MAJOR 0
#define SR_VERSION_MINOR 1
#define SR_VERSION_BUG 0
#define SR_VERSION_BUILD 1
#define SR_VERSION_STAGE PF_Stage_DEVELOP

namespace srplug {

constexpr A_long kOutFlags = PF_OutFlag_DEEP_COLOR_AWARE |       // 16 bpc
                             PF_OutFlag_NON_PARAM_VARY |         // output changes with time alone
                             PF_OutFlag_SEND_UPDATE_PARAMS_UI;   // show/hide Custom colours

constexpr A_long kOutFlags2 = PF_OutFlag2_SUPPORTS_SMART_RENDER |
                              PF_OutFlag2_FLOAT_COLOR_AWARE |    // 32 bpc
                              PF_OutFlag2_SUPPORTS_THREADED_RENDERING |  // Multi-Frame Rendering
                              PF_OutFlag2_PARAM_GROUP_START_COLLAPSED_FLAG;

inline A_u_long effectVersion() {
  return PF_VERSION(SR_VERSION_MAJOR, SR_VERSION_MINOR, SR_VERSION_BUG, SR_VERSION_STAGE, SR_VERSION_BUILD);
}

}  // namespace srplug
