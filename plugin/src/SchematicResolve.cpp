// Schematic Resolve: After Effects SmartFX effect shell around the core
// library (spec, Architecture). Everything here is After Effects glue; the
// look lives in core/.
//
// Needs the After Effects SDK, which is not part of this repository: build it
// with -DAE_SDK_DIR=... (see plugin/README.md).
#include <algorithm>
#include <cmath>
#include <memory>
#include <new>

#include "AEConfig.h"
#include "entry.h"
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_EffectCBSuites.h"
#include "AE_EffectSuites.h"
#include "AE_GeneralPlug.h"
#include "AE_Macros.h"
#include "AEFX_SuiteHelper.h"
#include "AEGP_SuiteHandler.h"
#include <cstdlib>
#include <string>
#include "Param_Utils.h"

#include "EffectInfo.h"
#include "ParamMapping.h"
#include "ParamTable.h"
#include "sr/image.h"
#include "sr/render.h"

using namespace srplug;

namespace {

// Checkout ids for SmartFX.
enum { kCheckoutInput = 1, kCheckoutSource = 2, kCheckoutNeighbour0 = 10 };
constexpr int kNeighbours = (int)(sizeof(sr::kTemporalOffsets) / sizeof(sr::kTemporalOffsets[0]));

// Global data: one Engine (layout LRU + atlas cache, internally locked) shared
// by every render thread. The handle itself is never written after setup.
struct GlobalData {
  sr::Engine* engine;
  AEGP_PluginID aegpId;
};

// Pre-render data handed from SMART_PRE_RENDER to SMART_RENDER.
struct PreRenderData {
  bool buildKeyframed = false;
  bool resolveKeyframed = false;
  double frame = 0;  // frames since the layer's in point
  bool haveSource = false;
  bool linear = false;      // the comp's working space is linear light
  float linearGamma = 0.f;  // curve the linearization undid: 0 = sRGB, else a pure power
  // The source at sr::kTemporalOffsets (moving footage), checked out at fixed
  // offsets so a frame never depends on render order. False where the offset
  // falls outside the layer.
  bool haveNeighbour[kNeighbours] = {};
};

GlobalData* globals(PF_InData* in_data) {
  return in_data->global_data ? reinterpret_cast<GlobalData*>(*in_data->global_data) : nullptr;
}

// ------------------------------------------------------------------ setup

PF_Err About(PF_InData* in_data, PF_OutData* out_data) {
  PF_SPRINTF(out_data->return_msg, "%s v%d.%d\r%s", SR_EFFECT_NAME, SR_VERSION_MAJOR, SR_VERSION_MINOR,
             "Redraws a layer as a P&ID drawing, then resolves it into the source. Torus.");
  return PF_Err_NONE;
}

PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data) {
  out_data->my_version = effectVersion();
  out_data->out_flags = kOutFlags;
  out_data->out_flags2 = kOutFlags2;

  AEGP_SuiteHandler suites(in_data->pica_basicP);
  PF_Handle h = suites.HandleSuite1()->host_new_handle(sizeof(GlobalData));
  if (!h) return PF_Err_OUT_OF_MEMORY;
  GlobalData* g = reinterpret_cast<GlobalData*>(suites.HandleSuite1()->host_lock_handle(h));
  g->engine = new (std::nothrow) sr::Engine();
  g->aegpId = 0;
  if (!g->engine) return PF_Err_OUT_OF_MEMORY;
  // An AEGP id lets the effect read its own streams (keyframes, visibility).
  suites.UtilitySuite3()->AEGP_RegisterWithAEGP(nullptr, SR_EFFECT_NAME, &g->aegpId);
  suites.HandleSuite1()->host_unlock_handle(h);
  out_data->global_data = h;
  return PF_Err_NONE;
}

PF_Err GlobalSetdown(PF_InData* in_data) {
  if (!in_data->global_data) return PF_Err_NONE;
  AEGP_SuiteHandler suites(in_data->pica_basicP);
  GlobalData* g = reinterpret_cast<GlobalData*>(suites.HandleSuite1()->host_lock_handle(in_data->global_data));
  delete g->engine;
  g->engine = nullptr;
  suites.HandleSuite1()->host_unlock_handle(in_data->global_data);
  suites.HandleSuite1()->host_dispose_handle(in_data->global_data);
  return PF_Err_NONE;
}

PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data) {
  PF_Err err = PF_Err_NONE;
  PF_ParamDef def;
  for (int i = 0; i < P_COUNT; ++i) {
    const ParamDef& d = paramTable()[i];
    AEFX_CLR_STRUCT(def);
    PF_ParamFlags flags = 0;
    if (d.isStatic) flags |= PF_ParamFlag_CANNOT_TIME_VARY;
    if (d.supervise) flags |= PF_ParamFlag_SUPERVISE;
    if (d.oldProjectValue >= 0) flags |= PF_ParamFlag_USE_VALUE_FOR_OLD_PROJECTS;
    switch (d.type) {
      case PType::TopicStart:
        if (d.startCollapsed) def.flags |= PF_ParamFlag_START_COLLAPSED;
        PF_ADD_TOPIC(d.name, d.diskId);
        break;
      case PType::TopicEnd:
        PF_END_TOPIC(d.diskId);
        break;
      case PType::Layer:
        PF_ADD_LAYER(d.name, PF_LayerDefault_MYSELF, d.diskId);
        break;
      case PType::Popup: {
        int n = 1;
        for (const char* c = d.popupItems; *c; ++c) n += *c == '|';
        PF_ADD_POPUPX(d.name, n, (A_short)d.dflt, d.popupItems, flags, d.diskId);
        break;
      }
      case PType::Slider: {
        PF_ValueDisplayFlags disp = PF_ValueDisplayFlag_NONE;
        if (d.unit == Unit::Percent) disp = PF_ValueDisplayFlag_PERCENT;
        else if (d.unit == Unit::Pixels) disp = PF_ValueDisplayFlag_PIXEL;
        PF_ADD_FLOAT_SLIDERX(d.name, d.validMin, d.validMax, d.sliderMin, d.sliderMax, d.dflt, (A_short)d.precision,
                             disp, flags, d.diskId);
        break;
      }
      case PType::Checkbox:
        if (d.oldProjectValue >= 0) {
          // As PF_ADD_CHECKBOXX, with value (older projects) apart from dephault.
          def.param_type = PF_Param_CHECKBOX;
          PF_STRNNCPY(def.PF_DEF_NAME, d.name, sizeof(def.PF_DEF_NAME));
          def.u.bd.u.PF_DEF_NAMEPTR = "";
          def.u.bd.value = d.oldProjectValue != 0;
          def.u.bd.dephault = (PF_Boolean)(d.dflt != 0);
          def.flags |= flags;
          def.uu.id = d.diskId;
          ERR(PF_ADD_PARAM(in_data, -1, &def));
          if (err) return err;
        } else {
          PF_ADD_CHECKBOXX(d.name, d.dflt != 0, flags, d.diskId);
        }
        break;
      case PType::Color: {
        const unsigned rgb = (unsigned)d.dflt;
        PF_ADD_COLOR(d.name, (rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, d.diskId);
        break;
      }
    }
  }
  out_data->num_params = P_COUNT + 1;  // + the input layer
  return err;
}

// ------------------------------------------------------------------ AEGP helpers

// Number of keyframes on one of this effect's streams (0 on any failure).
A_long StreamKeyframes(PF_InData* in_data, ParamId id) {
  GlobalData* g = globals(in_data);
  if (!g) return 0;
  AEGP_SuiteHandler suites(in_data->pica_basicP);
  AEGP_EffectRefH effect = nullptr;
  AEGP_StreamRefH stream = nullptr;
  A_long n = 0;
  if (suites.PFInterfaceSuite1()->AEGP_GetNewEffectForEffect(g->aegpId, in_data->effect_ref, &effect) == A_Err_NONE) {
    if (suites.StreamSuite5()->AEGP_GetNewEffectStreamByIndex(g->aegpId, effect, aeIndex(id), &stream) == A_Err_NONE) {
      suites.KeyframeSuite4()->AEGP_GetStreamNumKFs(stream, &n);
      suites.StreamSuite5()->AEGP_DisposeStream(stream);
    }
    suites.EffectSuite4()->AEGP_DisposeEffect(effect);
  }
  return n;
}

// Layer in point, in the layer's time, as a fraction of a second.

// The layer's in and out points, layer time, in seconds.
void LayerSpanSeconds(PF_InData* in_data, double* inS, double* outS) {
  AEGP_SuiteHandler suites(in_data->pica_basicP);
  AEGP_LayerH layer = nullptr;
  A_Time in = {0, 1}, dur = {0, 1};
  if (suites.PFInterfaceSuite1()->AEGP_GetEffectLayer(in_data->effect_ref, &layer) == A_Err_NONE && layer) {
    suites.LayerSuite8()->AEGP_GetLayerInPoint(layer, AEGP_LTimeMode_LayerTime, &in);
    suites.LayerSuite8()->AEGP_GetLayerDuration(layer, AEGP_LTimeMode_LayerTime, &dur);
  }
  *inS = in.scale ? (double)in.value / in.scale : 0.0;
  *outS = *inS + (dur.scale ? (double)dur.value / dur.scale : 0.0);
}

// Linear working space detection (decision 5). After Effects reports a
// linearized working space (Project Settings > Linearize Working Space) as a
// profile with approximate gamma 1 and a description "<base profile> (linear)".
// The base profile names the curve the linearization undid: a stated gamma
// ("Rec.709 Gamma 2.4", the curve used when the working space is None) is a
// pure power, anything else (sRGB, ACEScg...) is taken as the sRGB curve.
// Pixels are encoded with that curve before sampling and decoded on output,
// so tone never depends on the project.
struct Linearity {
  bool linear = false;
  float gamma = 0.f;  // 0 = sRGB curve
};

float StatedGamma(const std::string& desc) {
  const size_t k = desc.find("Gamma ");
  if (k == std::string::npos) return 0.f;
  const float g = std::strtof(desc.c_str() + k + 6, nullptr);
  return g > 1.f && g < 4.f ? g : 0.f;
}

Linearity WorkingSpaceLinearity(PF_InData* in_data, GlobalData* g) {
  Linearity out;
  AEGP_SuiteHandler suites(in_data->pica_basicP);
  AEGP_LayerH layer = nullptr;
  AEGP_CompH comp = nullptr;
  if (suites.PFInterfaceSuite1()->AEGP_GetEffectLayer(in_data->effect_ref, &layer) != A_Err_NONE || !layer) return out;
  if (suites.LayerSuite8()->AEGP_GetLayerParentComp(layer, &comp) != A_Err_NONE || !comp) return out;
  AEGP_ColorProfileP profile = nullptr;
  if (suites.ColorSettingsSuite2()->AEGP_GetNewWorkingSpaceColorProfile(g->aegpId, comp, &profile) != A_Err_NONE ||
      !profile)
    return out;
  A_FpShort gamma = 0;
  out.linear = suites.ColorSettingsSuite2()->AEGP_GetColorProfileApproximateGamma(profile, &gamma) == A_Err_NONE &&
               gamma > 0.f && gamma < 1.1f;
  if (out.linear) {
    AEGP_MemHandle dh = nullptr;
    std::string desc;
    if (suites.ColorSettingsSuite2()->AEGP_GetNewColorProfileDescription(g->aegpId, profile, &dh) == A_Err_NONE && dh) {
      A_UTF16Char* p = nullptr;
      if (suites.MemorySuite1()->AEGP_LockMemHandle(dh, reinterpret_cast<void**>(&p)) == A_Err_NONE && p)
        for (; *p; ++p) desc.push_back(*p < 128 ? (char)*p : '?');
      suites.MemorySuite1()->AEGP_UnlockMemHandle(dh);
      suites.MemorySuite1()->AEGP_FreeMemHandle(dh);
    }
    out.gamma = StatedGamma(desc);
  }
  suites.ColorSettingsSuite2()->AEGP_DisposeColorProfile(profile);
  return out;
}

PF_Err SetStreamHidden(PF_InData* in_data, ParamId id, bool hide) {
  GlobalData* g = globals(in_data);
  if (!g) return PF_Err_NONE;
  AEGP_SuiteHandler suites(in_data->pica_basicP);
  AEGP_EffectRefH effect = nullptr;
  AEGP_StreamRefH stream = nullptr;
  A_Err err = suites.PFInterfaceSuite1()->AEGP_GetNewEffectForEffect(g->aegpId, in_data->effect_ref, &effect);
  if (!err) err = suites.StreamSuite5()->AEGP_GetNewEffectStreamByIndex(g->aegpId, effect, aeIndex(id), &stream);
  if (!err) err = suites.DynamicStreamSuite4()->AEGP_SetDynamicStreamFlag(stream, AEGP_DynStreamFlag_HIDDEN, FALSE, hide);
  if (stream) suites.StreamSuite5()->AEGP_DisposeStream(stream);
  if (effect) suites.EffectSuite4()->AEGP_DisposeEffect(effect);
  return err;
}

// ------------------------------------------------------------------ UI

PF_Err UpdateParamsUI(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[]) {
  ParamValues pv = defaultValues();
  pv.v[P_LOOK] = params[aeIndex(P_LOOK)]->u.pd.value;
  const bool custom = isVisible(P_PAPER_COLOUR, pv);
  PF_Err err = SetStreamHidden(in_data, P_PAPER_COLOUR, !custom);
  if (!err) err = SetStreamHidden(in_data, P_INK_COLOUR, !custom);
  out_data->out_flags |= PF_OutFlag_REFRESH_UI;
  return err;
}

// ------------------------------------------------------------------ render

void DeletePreRenderData(void* p) { delete reinterpret_cast<PreRenderData*>(p); }

PF_Err SmartPreRender(PF_InData* in_data, PF_OutData* out_data, PF_PreRenderExtra* extra) {
  PF_Err err = PF_Err_NONE;
  auto* pre = new (std::nothrow) PreRenderData();
  if (!pre) return PF_Err_OUT_OF_MEMORY;

  // Cells need whole-frame sampling and links span the frame, so request the
  // whole layer whatever region AE asked for.
  PF_RenderRequest req = extra->input->output_request;
  req.field = PF_Field_FRAME;
  req.preserve_rgb_of_zero_alpha = FALSE;
  const double dsx = (double)in_data->downsample_x.num / std::max<A_long>(1, in_data->downsample_x.den);
  const double dsy = (double)in_data->downsample_y.num / std::max<A_long>(1, in_data->downsample_y.den);
  req.rect.left = 0;
  req.rect.top = 0;
  req.rect.right = (A_long)std::ceil(in_data->width * dsx);
  req.rect.bottom = (A_long)std::ceil(in_data->height * dsy);

  PF_CheckoutResult inResult, srcResult;
  ERR(extra->cb->checkout_layer(in_data->effect_ref, 0, kCheckoutInput, &req, in_data->current_time,
                                in_data->time_step, in_data->time_scale, &inResult));
  if (!err) {
    // The Source Layer parameter (defaults to this layer). A layer param that
    // is set to None checks out empty.
    PF_Err srcErr = extra->cb->checkout_layer(in_data->effect_ref, aeIndex(P_SOURCE_LAYER), kCheckoutSource, &req,
                                              in_data->current_time, in_data->time_step, in_data->time_scale,
                                              &srcResult);
    pre->haveSource = srcErr == PF_Err_NONE;
  }

  // Time model: frames since the layer's in point, and which Progress
  // overrides are keyframed. Read-only AEGP calls.
  const double t = (double)in_data->current_time / in_data->time_scale;
  const double step = (double)in_data->time_step / in_data->time_scale;
  double inS = 0, outS = 0;
  LayerSpanSeconds(in_data, &inS, &outS);
  pre->frame = step > 0 ? std::floor((t - inS) / step + 1e-6) : 0;

  // Moving footage: the source at fixed neighbouring frames, inside the layer.
  // AE renders (or takes from its cache) each one; consecutive frames share
  // most of them.
  bool steady = false;
  if (!err) {
    PF_ParamDef def;
    AEFX_CLR_STRUCT(def);
    if (PF_CHECKOUT_PARAM(in_data, aeIndex(P_STEADY_MOTION), in_data->current_time, in_data->time_step,
                          in_data->time_scale, &def) == PF_Err_NONE) {
      steady = def.u.bd.value != 0;
      PF_CHECKIN_PARAM(in_data, &def);
    }
  }
  if (!err && steady && in_data->time_step > 0) {
    const A_long srcParam = pre->haveSource ? aeIndex(P_SOURCE_LAYER) : 0;
    for (int k = 0; k < kNeighbours; ++k) {
      const A_long nt = in_data->current_time + sr::kTemporalOffsets[k] * in_data->time_step;
      const double ns = (double)nt / in_data->time_scale;
      if (ns < inS - 1e-9 || (outS > inS && ns >= outS - 1e-9)) continue;
      PF_CheckoutResult nr;
      pre->haveNeighbour[k] = extra->cb->checkout_layer(in_data->effect_ref, srcParam, kCheckoutNeighbour0 + k, &req, nt,
                                                        in_data->time_step, in_data->time_scale, &nr) == PF_Err_NONE;
    }
  }
  pre->buildKeyframed = StreamKeyframes(in_data, P_BUILD_PROGRESS) > 0;
  pre->resolveKeyframed = StreamKeyframes(in_data, P_RESOLVE_PROGRESS) > 0;
  if (GlobalData* g = globals(in_data)) {
    const Linearity lin = WorkingSpaceLinearity(in_data, g);
    pre->linear = lin.linear;
    pre->linearGamma = lin.gamma;
  }

  if (!err) {
    extra->output->result_rect = inResult.max_result_rect;
    extra->output->max_result_rect = inResult.max_result_rect;
    extra->output->solid = FALSE;
    extra->output->pre_render_data = pre;
    extra->output->delete_pre_render_data_func = DeletePreRenderData;
  } else {
    delete pre;
  }
  return err;
}

// Read every control at the current time.
PF_Err ReadParams(PF_InData* in_data, ParamValues* pv) {
  PF_Err err = PF_Err_NONE;
  for (int i = 0; i < P_COUNT && !err; ++i) {
    const ParamDef& d = paramTable()[i];
    if (d.type == PType::TopicStart || d.type == PType::TopicEnd || d.type == PType::Layer) continue;
    PF_ParamDef def;
    AEFX_CLR_STRUCT(def);
    ERR(PF_CHECKOUT_PARAM(in_data, aeIndex((ParamId)i), in_data->current_time, in_data->time_step,
                          in_data->time_scale, &def));
    if (err) break;
    switch (d.type) {
      case PType::Popup: pv->v[i] = def.u.pd.value; break;
      case PType::Slider: pv->v[i] = def.u.fs_d.value; break;
      case PType::Checkbox: pv->v[i] = def.u.bd.value ? 1 : 0; break;
      case PType::Color: {
        // Full float colour when available (32 bpc projects).
        PF_PixelFloat f;
        AEFX_SuiteScoper<PF_ColorParamSuite1> cs(in_data, kPFColorParamSuite, kPFColorParamSuiteVersion1);
        if (cs->PF_GetFloatingPointColorFromColorDef(in_data->effect_ref, &def, &f) == PF_Err_NONE) {
          pv->rgbF[i][0] = f.red; pv->rgbF[i][1] = f.green; pv->rgbF[i][2] = f.blue;
          pv->hasFloatColour[i] = true;
        } else {
          const PF_Pixel& c = def.u.cd.value;
          pv->rgb[i] = ((uint32_t)c.red << 16) | ((uint32_t)c.green << 8) | c.blue;
        }
        break;
      }
      default: break;
    }
    ERR(PF_CHECKIN_PARAM(in_data, &def));
  }
  return err;
}

sr::PixelView ViewOf(PF_EffectWorld* w, PF_PixelFormat fmt, bool linear, float linearGamma) {
  sr::PixelView v;
  v.data = w->data;
  v.w = w->width;
  v.h = w->height;
  v.rowBytes = w->rowbytes;
  v.order = sr::ChannelOrder::ARGB;  // PF_Pixel, PF_Pixel16 and PF_PixelFloat are all alpha first
  v.premultiplied = true;
  switch (fmt) {
    case PF_PixelFormat_ARGB64: v.depth = sr::PixelDepth::U16; v.maxValue = PF_MAX_CHAN16; break;
    case PF_PixelFormat_ARGB128: v.depth = sr::PixelDepth::F32; v.maxValue = 1.f; break;
    default: v.depth = sr::PixelDepth::U8; v.maxValue = PF_MAX_CHAN8; break;
  }
  v.linear = linear;
  v.linearGamma = linearGamma;
  return v;
}

PF_Err SmartRender(PF_InData* in_data, PF_OutData* out_data, PF_SmartRenderExtra* extra) {
  PF_Err err = PF_Err_NONE, err2 = PF_Err_NONE;
  GlobalData* g = globals(in_data);
  const PreRenderData* pre = reinterpret_cast<const PreRenderData*>(extra->input->pre_render_data);
  if (!g || !g->engine || !pre) return PF_Err_BAD_CALLBACK_PARAM;

  PF_EffectWorld *input = nullptr, *source = nullptr, *output = nullptr;
  ERR(extra->cb->checkout_layer_pixels(in_data->effect_ref, kCheckoutInput, &input));
  if (!err && pre->haveSource) err2 = extra->cb->checkout_layer_pixels(in_data->effect_ref, kCheckoutSource, &source);
  ERR(extra->cb->checkout_output(in_data->effect_ref, &output));
  if (err || !output) return err;
  if (err2 || !source) source = input;  // Source Layer set to None: draw from this layer

  ParamValues pv = defaultValues();
  ERR(ReadParams(in_data, &pv));
  pv.buildProgressKeyframed = pre->buildKeyframed;
  pv.resolveProgressKeyframed = pre->resolveKeyframed;
  if (err) return err;

  RenderContext ctx;
  ctx.downsample = (double)in_data->downsample_x.num / std::max<A_long>(1, in_data->downsample_x.den);
  const sr::Params p = toCoreParams(pv, ctx);

  PF_PixelFormat fmt = PF_PixelFormat_INVALID;
  {
    AEFX_SuiteScoper<PF_WorldSuite2> ws(in_data, kPFWorldSuite, kPFWorldSuiteVersion2, out_data);
    ERR(ws->PF_GetPixelFormat(output, &fmt));
  }
  if (err) return err;

  try {
    const sr::PixelView srcView = ViewOf(source, fmt, pre->linear, pre->linearGamma);
    sr::ImageF src = sr::importPixels(srcView);
    if (src.w != output->width || src.h != output->height) src = sr::coverFit(src, output->width, output->height);
    sr::ImageF out;
    // Source identity for the layout cache: the host's pixels themselves, so a
    // still computes its layout once and moving footage per frame (spec).
    const uint64_t id = sr::hashPixels(srcView);
    // Neighbouring frames (moving footage): only the layout's decisions use
    // them. Each is hashed as AE supplies it and converted only when the
    // engine has not sampled it yet: consecutive frames share three of four.
    const int ow = output->width, oh = output->height;
    std::vector<sr::SourceFrame> nb;
    std::vector<int> held;
    for (int k = 0; k < kNeighbours; ++k) {
      if (!pre->haveNeighbour[k]) continue;
      PF_EffectWorld* w = nullptr;
      if (extra->cb->checkout_layer_pixels(in_data->effect_ref, kCheckoutNeighbour0 + k, &w) != PF_Err_NONE || !w)
        continue;
      held.push_back(kCheckoutNeighbour0 + k);
      const sr::PixelView v = ViewOf(w, fmt, pre->linear, pre->linearGamma);
      sr::SourceFrame f;
      f.id = sr::hashPixels(v);
      f.w = ow;
      f.h = oh;
      f.load = [v, ow, oh]() {
        sr::ImageF im = sr::importPixels(v);
        if (im.w != ow || im.h != oh) im = sr::coverFit(im, ow, oh);
        return im;
      };
      nb.push_back(std::move(f));
    }
    bool clamped = false;
    try {
      clamped = g->engine->render(src, id, p, pre->frame, out, nb);
    } catch (...) {
      for (int c : held) extra->cb->checkin_layer_pixels(in_data->effect_ref, c);
      throw;
    }
    for (int c : held) extra->cb->checkin_layer_pixels(in_data->effect_ref, c);
    sr::exportPixels(out, ViewOf(output, fmt, pre->linear, pre->linearGamma));
    // The cell-count clamp is silent (decision 6). AE's standard message route,
    // return_msg with PF_OutFlag_DISPLAY_ERROR_MESSAGE, raises a modal dialog
    // for every frame rendered, including under aerender and MFR.
    (void)clamped;
  } catch (const std::bad_alloc&) {
    err = PF_Err_OUT_OF_MEMORY;
  } catch (...) {
    err = PF_Err_INTERNAL_STRUCT_DAMAGED;
  }

  if (source != input) ERR2(extra->cb->checkin_layer_pixels(in_data->effect_ref, kCheckoutSource));
  ERR2(extra->cb->checkin_layer_pixels(in_data->effect_ref, kCheckoutInput));
  return err;
}

}  // namespace

// ------------------------------------------------------------------ entry points

extern "C" DllExport PF_Err PluginDataEntryFunction2(PF_PluginDataPtr inPtr, PF_PluginDataCB2 inPluginDataCallBackPtr,
                                                     SPBasicSuite* inSPBasicSuitePtr, const char* inHostName,
                                                     const char* inHostVersion) {
  PF_Err result = PF_Err_INVALID_CALLBACK;  // the macro assigns to `result`
  result = PF_REGISTER_EFFECT_EXT2(inPtr, inPluginDataCallBackPtr, SR_EFFECT_NAME, SR_MATCH_NAME, SR_EFFECT_CATEGORY,
                                   AE_RESERVED_INFO, "EffectMain", SR_SUPPORT_URL);
  return result;
}

extern "C" DllExport PF_Err EffectMain(PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[],
                                       PF_LayerDef* output, void* extra) {
  PF_Err err = PF_Err_NONE;
  try {
    switch (cmd) {
      case PF_Cmd_ABOUT: err = About(in_data, out_data); break;
      case PF_Cmd_GLOBAL_SETUP: err = GlobalSetup(in_data, out_data); break;
      case PF_Cmd_GLOBAL_SETDOWN: err = GlobalSetdown(in_data); break;
      case PF_Cmd_PARAMS_SETUP: err = ParamsSetup(in_data, out_data); break;
      case PF_Cmd_UPDATE_PARAMS_UI: err = UpdateParamsUI(in_data, out_data, params); break;
      case PF_Cmd_SMART_PRE_RENDER:
        err = SmartPreRender(in_data, out_data, reinterpret_cast<PF_PreRenderExtra*>(extra));
        break;
      case PF_Cmd_SMART_RENDER:
        err = SmartRender(in_data, out_data, reinterpret_cast<PF_SmartRenderExtra*>(extra));
        break;
      default: break;
    }
  } catch (PF_Err& thrown) {
    err = thrown;
  }
  (void)output;
  return err;
}
