Notes from building the core library and plugin skeleton against `docs/SPEC.md`
(2026-12-01). Each item is a place the build departs from the spec, or where
the spec is wrong or ambiguous, so the spec can be corrected.

## Departures from the prototype (spec wins)

1. **Randomness** is the spec's counter-based hash of (seed, cell, purpose)
   (`core/include/sr/hash.h`), not the prototype's running generator. Same seed
   gives a different arrangement than the web prototype showed.
2. **Sampling** averages every pixel in a cell (spec: "mean"); the prototype
   sampled every fourth pixel.
3. **Source alpha in the resolve** is linear, `r'/(1 - Overlap)`, as the spec
   writes it; the prototype smoothsteps it. The resolve reads slightly less
   eased. If the smoothstep was intended, the spec formula should say so.
4. **Instrument tag lettering** is a single-stroke drafting face in the symbol
   data file, not IBM Plex Mono (a font file would need shipping and a text
   shaper). It reads like stencil lettering on a real P&ID.
5. **Rotation popup** says "45 Degrees" and **Order** says "Sweep left to right"
   etc.: plain ASCII, as AE popup strings are not reliably UTF-8.
6. **Centre out** uses the frame's own aspect ratio instead of the prototype's
   fixed 16:9 (identical at 16:9).

## Spec gaps and contradictions

1. **Tag Prefix as text.** AE effects have no text parameter, and the spec rules
   out custom UI in v1. Implemented as a number 0-9999 (0 = none) shown as
   e.g. "12-101". If letters are needed, v1 needs an arbitrary-data param
   with custom UI, or a popup of preset area codes.
2. **Progress overrides "when keyframed" vs hiding them with SUPERVISE.** A
   hidden parameter cannot be keyframed from Effect Controls. The build keeps
   them always visible; keyframe detection needs AEGP calls whose MFR safety
   must be confirmed (see plugin/README.md).
3. **Build Progress 0-100% has no defined mapping** once Start and Duration
   are ignored. Implemented as a virtual 100-frame build where 100% is the
   moment the last link finishes (links finish 0.22 x Duration after the last
   symbol lands, so "Duration" in frame mode does not include them either).
4. **Hysteresis (+-0.03) vs "nothing carries over from the previous frame".**
   Hysteresis needs the previous frame's choice; a pure function of the
   current frame cannot have it without recomputing earlier frames. Phase 3
   needs a decision: e.g. hysteresis against a fixed reference frame (the
   layer's first frame), or quantised tone bands.
5. **"16- and 32-bit sources are sampled in linear light"** conflicts with
   "8, 16 and 32 bpc render the golden frames" when the project is not linear:
   linear averaging changes the means and so the symbols. Implemented as:
   average in linear light only when the pixels are linear (linear working
   space); 16/32 bpc display-referred pixels average like 8 bpc.
6. **`PF_Cmd_ACQUIRE_MEMORY`** (layout-cache purge) is not a command I can
   confirm exists in the AE SDK. The cache is instead bounded (64 layouts,
   LRU), dropped at global setdown.
7. **"Shows a warning in the Info panel"** when cells are clamped: there is no
   effect API for the Info panel that I know of. Options: append "(clamped)" to
   a visible label, or log once per session.
8. **Start and Duration "UI shows both frames and timecode"**: AE float sliders
   cannot show timecode without custom UI. Frames only in v1.
9. **Source Layer of a different size** than the effect layer: unspecified.
   Implemented as the prototype does: scale to cover, centred.
10. **Frame zero** is the layer's in point (spec) but AE gives effects layer
    time, whose zero is the layer's source start. The shell subtracts the in
    point via AEGP (to verify).
11. **Spec omits details the prototype has**, kept as in the prototype:
    contour cells target at least 25% coverage; 30% of non-edge valves stand
    vertical on risers (not in Free rotation); arrows go on 55% of process
    lines longer than 1.5 cells; the ghost fades over the first third of the
    resolve; the paper/ink look presets' hex values.
12. **Atlas "rebuilt when the Look colours change"**: not needed, the atlas is
    coverage only and colour is applied at composite time.

## Toolchain finding

Full Xcode is not needed to build the CPU effect: the command-line tools build
universal binaries and include `Rez`, `codesign` and `notarytool`. Xcode is
needed for the Metal compiler (`metal`) in phase 3.
