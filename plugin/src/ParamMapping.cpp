#include "ParamMapping.h"

#include <cmath>
#include <string>

namespace srplug {

ParamValues defaultValues() {
  ParamValues pv;
  for (int i = 0; i < P_COUNT; ++i) {
    const ParamDef& d = paramTable()[i];
    if (d.type == PType::Color) pv.rgb[i] = (uint32_t)d.dflt;
    else pv.v[i] = d.dflt;
  }
  return pv;
}

static int choice(const ParamValues& pv, ParamId id) { return (int)std::lround(pv.v[id]); }
static bool on(const ParamValues& pv, ParamId id) { return pv.v[id] != 0; }
static sr::RGB colour(const ParamValues& pv, ParamId id) {
  if (pv.hasFloatColour[id]) return {pv.rgbF[id][0], pv.rgbF[id][1], pv.rgbF[id][2]};
  return sr::rgbFromHex(pv.rgb[id]);
}

sr::Params toCoreParams(const ParamValues& pv, const RenderContext& ctx) {
  using namespace sr;
  Params p;
  static const DrawBy drawBy[] = {DrawBy::Halftone, DrawBy::SymbolChoice, DrawBy::Contours};
  static const StencilInk ink[] = {StencilInk::Photo, StencilInk::Flat};
  static const Rotation rot[] = {Rotation::Orthogonal, Rotation::Diagonal45, Rotation::Free};
  static const LookId look[] = {LookId::DraftingInk, LookId::Blueprint, LookId::TorusOrange, LookId::Redline, LookId::Custom};
  static const Connect conn[] = {Connect::Off, Connect::Straight, Connect::Elbows, Connect::Both};
  static const SignalStyle sig[] = {SignalStyle::Electrical, SignalStyle::Pneumatic, SignalStyle::Mixed};
  static const Order order[] = {Order::SweepLR, Order::SweepRL, Order::TopDown, Order::CentreOut, Order::DarkestFirst, Order::Random};
  static const ResolveMode mode[] = {ResolveMode::CellDissolve, ResolveMode::Crossfade, ResolveMode::Luma};
  auto pick = [&](ParamId id, auto& arr) {
    const int n = (int)(sizeof(arr) / sizeof(arr[0]));
    int c = choice(pv, id);
    if (c < 1 || c > n) c = (int)param(id).dflt;
    return arr[c - 1];
  };
  p.drawBy = pick(P_SHAPES_DRAW_BY, drawBy);
  p.stencilInk = pick(P_STENCIL_INK, ink);
  p.smallestSymbol = pv.v[P_SMALLEST_SYMBOL];
  p.largestSymbol = pv.v[P_LARGEST_SYMBOL];
  p.cellSize = pv.v[P_CELL_SIZE];
  p.rotation = pick(P_ROTATION, rot);
  p.edgeSensitivity = pv.v[P_EDGE_SENSITIVITY];
  p.famLines = on(pv, P_FAM_LINES);
  p.famInstruments = on(pv, P_FAM_INSTRUMENTS);
  p.famValves = on(pv, P_FAM_VALVES);
  p.famEquipment = on(pv, P_FAM_EQUIPMENT);
  p.contrast = pv.v[P_CONTRAST];
  p.blankThreshold = pv.v[P_BLANK_THRESHOLD];
  const long prefix = std::lround(pv.v[P_TAG_PREFIX]);
  p.tagPrefix = prefix > 0 ? std::to_string(prefix) : std::string();
  p.look = pick(P_LOOK, look);
  p.customPaper = colour(pv, P_PAPER_COLOUR);
  p.customInk = colour(pv, P_INK_COLOUR);
  p.lineWeight = pv.v[P_LINE_WEIGHT];
  p.sourceGhost = pv.v[P_SOURCE_GHOST];
  p.paperTexture = pv.v[P_PAPER_TEXTURE];
  p.connect = pick(P_CONNECTING_LINES, conn);
  p.reach = pv.v[P_REACH];
  p.density = pv.v[P_DENSITY];
  p.toneMatch = pv.v[P_TONE_MATCH];
  p.processLineWeight = pv.v[P_PROCESS_LINE_WEIGHT];
  p.signalLines = pick(P_SIGNAL_LINES, sig);
  p.flowArrows = on(pv, P_FLOW_ARROWS);
  p.buildStart = pv.v[P_BUILD_START];
  p.buildDuration = pv.v[P_BUILD_DURATION];
  if (pv.buildProgressKeyframed) p.buildProgress = pv.v[P_BUILD_PROGRESS];
  p.order = pick(P_ORDER, order);
  p.popOvershoot = pv.v[P_POP_OVERSHOOT];
  p.resolveStart = pv.v[P_RESOLVE_START];
  p.resolveDuration = pv.v[P_RESOLVE_DURATION];
  if (pv.resolveProgressKeyframed) p.resolveProgress = pv.v[P_RESOLVE_PROGRESS];
  p.resolveMode = pick(P_RESOLVE_MODE, mode);
  p.overlap = pv.v[P_OVERLAP];
  p.seed = (uint32_t)std::lround(std::fmax(0, pv.v[P_RANDOM_SEED]));
  p.showKey = on(pv, P_SHOW_KEY);
  p.downsample = ctx.downsample > 0 ? ctx.downsample : 1.0;
  return p;
}

bool isVisible(ParamId id, const ParamValues& pv) {
  switch (id) {
    case P_PAPER_COLOUR:
    case P_INK_COLOUR: return choice(pv, P_LOOK) == 5;  // Custom
    default: return true;
  }
}

}  // namespace srplug
