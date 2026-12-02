# Schematic Resolve core

The layout and CPU draw for Schematic Resolve as a plain C++17 library with no
After Effects headers (spec: Architecture, "Shared core"). The AE effect in
`plugin/` is a thin shell around it.

## Build and test

```sh
brew install cmake            # once
cmake -S . -B build
cmake --build build -j
./build/core/tests/sr_tests   # or: ctest --test-dir build
```

Render frames for review:

```sh
./build/core/sr_render --image prototype/photo.jpg --frame 65 --out hold.png
./build/core/sr_render --image prototype/pattern.png --params core/samples/sample_params.txt \
    --frames 0-143 --out frames/f_%04d.png --timing
./build/core/sr_render --dump-params        # every parameter key with its default
```

`core/samples/render_samples.sh` regenerates the sample frames in `core/samples/`.

## Layout

| Path | What |
| --- | --- |
| `data/symbols.srl` | The symbol library: 23 symbols as vector paths with metadata, the ISA tag list, and the lettering glyphs. Compiled into the binary; the format is documented at the top of the file. |
| `include/sr/hash.h` | Counter-based hash of (seed, cell index, purpose). All randomness. |
| `include/sr/library.h` | Library parser, path flattening (canvas arc rules), tag layout. |
| `include/sr/raster.h` | Analytic anti-aliased fill and stroke into coverage planes. |
| `include/sr/atlas.h` | Coverage measurement (64 x 64, spec), ranking, mip-mapped sprite atlas. |
| `include/sr/layout.h` | Sampling, tone, edges, symbol choice, halftone size, links, arrival order. |
| `include/sr/timing.h` | The time model, formula by formula. |
| `include/sr/render.h` | `drawFrame` (pure) and `Engine` (thread-safe layout LRU and atlas cache). |
| `include/sr/image.h` | Float RGBA working image; import/export for 8, 16 and 32 bpc in RGBA, ARGB, BGRA. |
| `include/sr/paramio.h` | `key = value` parameter files for the CLI and tests. |
| `tools/sr_render.cpp` | Command line renderer. |
| `tools/sr_testpattern.cpp` | Generates `prototype/pattern.png`, the procedural test source. |
| `tools/sr_compare.cpp` | Difference statistics between two PNGs (mean, 4x4 block mean, max, level), optional box downscale; used for the After Effects checks. |
| `tests/` | Unit, golden and determinism tests (`sr_tests`). |
| `tests/golden/` | Reference data. `make_goldens.mjs` regenerates the prototype goldens; `sr_tests cpu_golden --update-goldens` regenerates the core's own reference frames. |

## Goldens and tolerances

`tests/golden/make_goldens.mjs` runs `prototype/engine.js` in headless Chrome
with four patches, each asserted to apply exactly once:

- **P1** the prototype's running xorshift generator becomes the spec's
  counter-based hash (`srhash.js`, identical to `hash.h`);
- **P2** cell sampling averages every pixel (spec: "mean luminance"), the
  prototype sampled every fourth;
- **P3** no 0.999 fudge on Overlap in the resolve (the prototype's smoothstep
  on source alpha is kept, as decided 2026-12-01);
- **P4** harness plumbing (record the contour flag; skip the web-font reload).

What is compared, and how tightly:

| Test | Compared | Tolerance | Why |
| --- | --- | --- | --- |
| `golden_layouts_match_prototype` | 14 layouts (7 parameter sets x 2 stills): every cell's symbol, variant, contour flag, luminance, tone, jitter, rotation, halftone scale, build and resolve arrival; every link's ends, route, style and arrow | Symbols, variants, flags, styles, arrows, luminance, tone, jitter: **exact**. Rotation, halftone scale, arrival: 1e-12. Link points: 1e-9 px | `pow`, `atan2` and `hypot` may differ from V8's fdlibm in the last bit. In practice every value matched. The prototype's measured coverages are fed in, so this isolates the layout logic. |
| `coverage_measurement_close_to_prototype_canvas` | Our coverage of each symbol vs Chrome's canvas | 6% relative (15% for instruments) | Different anti-aliasing; instrument tags use a different lettering face. Worst seen: 4.2%. Ranking order is close but not identical, so production layouts can pick a neighbouring symbol where two coverages are within ~1% of each other. |
| `frames_close_to_prototype_canvas` | 12 frames (ink, blueprint, Torus orange x build, hold, resolve, end) | Mean per channel <= 6/255; mean over 4x4 blocks <= 4/255; end frame <= 1/255 | Same layout, different rasteriser: Chrome's Skia with bilinear sprite scaling vs our analytic coverage with a mip-mapped atlas; browser monospace vs single-stroke lettering. Edge pixels can differ a lot (max 195/255 on a single anti-aliased pixel), so a per-pixel bound would test fonts, not the effect. Seen: mean 0.97-2.69/255, 4x4 mean 0.68-1.75/255, end frames identical. |
| `cpu_golden_frames` | The same 12 frames from the production path vs `cpu_*.png` | **1/255 per channel** | The spec's golden-frame rule; these are the references for the GPU path and the AE shell. |
| `determinism_100_renders_16_threads` | 100 renders of a frame on 16 threads, shared and private engines | Identical hashes | Spec determinism test. |
| `bit_depths_render_the_same_frames` | 8, 16 (AE 0..32768, ARGB) and 32 bpc (BGRA float) | 1/255 after conversion | Spec bit-depth test. |
