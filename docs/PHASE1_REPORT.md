# Schematic Resolve: Phase 1 report and Phase 2 groundwork

Branch `sr-plugin-core`, 2026-12-01.

## Built and tested

**Phase 1, the core library (`core/`), is done to its gate ("matches prototype").**
Plain C++17, no After Effects headers, CMake.

- Symbol library: 23 symbols as vector paths in one data file
  (`core/data/symbols.srl`) with id, family, in-line flag, variants, the 12 ISA
  tags, and single-stroke lettering. Compiled into the binary.
- Layout: Rec. 709 mean per cell, 3x3 Sobel, tone and contrast, edge share by
  percentile, coverage-ranked choice with seeded runner-up, halftone size,
  links (straight runs, elbows, density, tone match, at most 3 per symbol,
  signal lines, pull-back), six arrival orders. All randomness from a hash of
  (seed, cell, purpose).
- Draw: analytic anti-aliased rasteriser, mip-mapped atlas, photo-through-
  stencil and flat ink, the four looks plus Custom, ghost, paper texture,
  build-in with overshoot, links drawing on (dashed electrical, ticked
  pneumatic, flow arrows), Cell dissolve, Crossfade and Luma, Symbol Key.
  Float pipeline with 8, 16 and 32 bpc import/export in RGBA, ARGB and BGRA.
- Time model as in the spec, with the Progress overrides.
- `Engine`: thread-safe layout LRU (64) and atlas cache; 250,000-cell clamp.
- `sr_render` CLI: image + parameter file to PNG, single frame or range,
  multi-threaded.

Test output (clean build, `ctest`):

```
sr_tests:        28 tests passed, 0 failed (807 checks, 0 failed)
sr_plugin_tests:  6 tests passed, 0 failed (344 checks, 0 failed)
100% tests passed out of 2
```

Key results:

- **Layouts match the prototype exactly**: 14 golden layouts (7 parameter sets
  x 2 test stills), 37,720 cells and 21,128 links. Every symbol,
  variant, contour flag, tone, luminance, jitter, rotation, size, arrival,
  link end, route, style and arrow agrees (tolerance 1e-12 allowed for
  transcendental functions; none needed). Goldens come from
  `prototype/engine.js` run in headless Chrome with four listed patches
  (`core/tests/golden/make_goldens.mjs`).
- **Coverage** (our rasteriser vs Chrome's canvas): within 4.2% for every
  symbol (gate 6%, 15% for instruments whose lettering face differs). The
  goldens feed the prototype's coverages in so layout is compared on its own.
- **Frames vs the prototype's browser frames** (12: 3 looks x build, hold,
  resolve, end): mean 0.97-2.69/255 per channel, 0.68-1.75/255 averaged over
  4x4 blocks; end frames identical. Gate: mean <= 6/255, 4x4 mean <= 4/255.
  Pixel-exact is not achievable against a browser canvas (Skia's
  anti-aliasing and bilinear sprite scaling vs ours; browser monospace vs
  single-stroke lettering); single edge pixels differ by up to 195/255.
- **CPU golden frames**: the same 12 frames checked in as `cpu_*.png`, within
  1/255 (the spec's rule; the reference for the GPU path).
- **Determinism**: 100 renders on 16 threads, shared and private engines,
  identical hashes on build, hold and resolve frames.
- **Bit depths**: 8, 16 and 32 bpc within 1/255 after conversion.
- **Performance**: 1080p defaults on this M4 Pro, single thread: layout +
  atlas 3.5 ms, worst draw 34 ms (spec CPU target 150 ms on an M2 Pro).

Sample frames: `core/samples/photo_ink_f030_build.png`,
`core/samples/photo_ink_f065_hold.png`,
`core/samples/photo_ink_f098_resolve.png`,
`core/samples/pattern_blueprint_f065_hold.png`,
`core/samples/photo_key_texture_f065.png` (Symbol Key + paper texture), and
three more; `core/samples/render_samples.sh` regenerates them. (The test
stills were replaced before the public release; the figures in this report
were measured on the earlier stills.)

**Phase 2 groundwork (`plugin/`)**: the 40-parameter table with the 8 topics
in spec order (names, types, ranges, defaults, static and supervise flags,
stable disk IDs), the mapping to the core, both SDK-free and tested; the
SmartFX shell (`SchematicResolve.cpp`), a PiPL generator that reads the same
`EffectInfo.h` as the code, Info.plist/PkgInfo, and CMake targets for the
macOS `.plugin` (Rez) and Windows `.aex` (PiPLtool), switched on by
`-DAE_SDK_DIR=`. The SDK shell has never been compiled; no SDK headers were
faked.

## Departures and spec issues

Listed in full in `docs/CORE_NOTES.md`. The ones that need a decision:

1. Source alpha in the resolve is linear per the spec formula; the prototype
   smoothsteps it. Confirm which is meant.
2. Tag Prefix cannot be text in a standard AE effect; built as a number.
3. Progress overrides can't be both hidden by SUPERVISE and keyframeable;
   kept visible. Build Progress mapping without Duration had to be defined.
4. Hysteresis contradicts "nothing carries over from the previous frame";
   phase 3 needs a rule.
5. "Sampled in linear light" vs "8/16/32 render the same goldens".
6. `PF_Cmd_ACQUIRE_MEMORY` and an Info-panel warning may not exist in the SDK.

## Blocked on the SDK and Xcode

- **AE SDK** (blocks phase 2): compiling and loading the effect, and every
  in-AE acceptance test. Steps: sign in at
  https://developer.adobe.com/after-effects/ with an Adobe account,
  download the macOS After Effects SDK, unzip outside the repo (e.g.
  `~/SDKs/AfterEffectsSDK/`, the folder containing
  `Examples/Headers/AE_Effect.h`), then follow `plugin/README.md`
  (`cmake -DAE_SDK_DIR=... -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`).
- **Full Xcode** is not needed for phase 2: the command-line tools build the
  universal binary and include Rez, codesign and notarytool (checked). It is
  needed for phase 3's Metal compiler (`metal` is missing). Install Xcode
  from the App Store, then `sudo xcode-select -s /Applications/Xcode.app`.

## What is left

- **Phase 2 (AE shell, CPU), about 2-3 weeks with the SDK**: first compile
  and fix the shell; verify the AEGP calls under MFR, the whole-layer
  checkout at reduced resolution, linear working space detection, colour
  stream hiding; render the 12 goldens inside AE at 8/16/32 bpc; MFR on/off
  byte-identical; Half/Quarter; project save/reopen. Windows build is
  untested.
- **Phase 3 (GPU + video), as estimated, 4 weeks**: Metal, DX12, CUDA paths
  from the same cell/link buffers, held to 2/255 against the CPU goldens;
  the hysteresis decision and stable identity for moving footage; 4K
  performance. The CPU path may need SIMD and tiling for 4K at 8 px cells.
- **Phase 4 (ship), unchanged**: Developer ID and Authenticode signing,
  notarisation, installers, engineer sign-off of the symbols (the lettering
  face is new and should be part of that review), soak test, first shot.
