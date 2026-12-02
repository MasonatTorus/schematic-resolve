# Schematic Resolve

An Adobe After Effects effect that redraws a layer as a piping and
instrumentation diagram (P&ID), made of small engineering symbols on a grid,
then resolves the drawing back into the original picture. Dark parts of the
picture get dense symbols, light parts sparse ones, edges become lines of
in-line valves and fittings, and the symbols are linked by process and signal
lines. One effect on one layer gives the whole build-in, hold and resolve, with
no precomps, scripts or expressions.

The look and the parameter set come from a web prototype (`prototype/`); the
effect is a native C++ port of it with a test suite that holds the port to the
prototype frame by frame.

| Source | Build-in (frame 30) | Hold (frame 65) |
| --- | --- | --- |
| ![USGS photograph of the failed St. Francis Dam, 1928](prototype/photo.jpg) | ![The photograph being drawn as a P&ID](core/samples/photo_ink_f030_build.png) | ![The full drawing](core/samples/photo_ink_f065_hold.png) |

The source is a U.S. Geological Survey photograph of the remains of the
St. Francis Dam, 17 March 1928 (H.T. Stearns, USGS; public domain, see
`NOTICE.md`). Frames rendered with `sr_render`, Drafting Ink look, defaults.

## Status

Early and usable, with these limits stated plainly:

- **macOS only, After Effects 2027 only.** The effect has been built and
  verified in After Effects 2027 (27.0) on Apple silicon. Other versions have
  not been tried.
- **CPU only.** The GPU paths (Metal, DirectX 12, CUDA) described in
  `docs/SPEC.md` are not written.
- **No Windows build yet.** The CMake files have a Windows branch for the
  `.aex`, but it has never been compiled. The core library and the tests do
  build and pass on Windows in CI.
- **Unsigned.** Builds are signed ad hoc on your own machine; there is no
  Developer ID signature, notarisation or installer.
- **Symbols not yet reviewed by a process engineer.** They are drawn after
  ISA-5.1 and ISO 10628-2, but nobody who draws P&IDs for a living has signed
  them off. `docs/review/symbol-review.pdf` is the sheet for that review.
  Treat the drawing as decorative, not as a correct diagram.
- **Spec vs build.** `docs/SPEC.md` is the original v1 spec; it describes more
  than is built (GPU, Windows, installers). `docs/CORE_NOTES.md` and
  `plugin/README.md` say where the build departs from it and what was verified
  in After Effects.

## Build from source

You need CMake 3.20 or later and a C++17 compiler (Apple clang from the Xcode
command-line tools on macOS, Visual Studio 2022 on Windows).

### Core, tools and tests (no After Effects SDK needed)

```sh
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure     # add -C Release with Visual Studio
```

This builds the core library, the command-line renderer and the two test
programs: `sr_tests` (unit, golden-layout, golden-frame, determinism and motion
tests for the core) and `sr_plugin_tests` (the effect's parameter table and its
mapping to the core). Render a frame without After Effects:

```sh
./build/core/sr_render --image your_picture.jpg --frame 65 --out hold.png
./build/core/sr_render --dump-params      # every parameter with its default
```

### The After Effects effect (needs the SDK)

The After Effects SDK is not in this repository and must not be added: its
licence does not allow redistribution.

1. Download the After Effects SDK for macOS from
   <https://developer.adobe.com/after-effects/> (free, needs an Adobe account).
2. Unzip it outside this repository. The folder to use is the one that contains
   `Examples/Headers/AE_Effect.h`.
3. Configure with `AE_SDK_DIR` pointing at it, and build:

   ```sh
   cmake -S . -B build-ae -DAE_SDK_DIR=/path/to/AfterEffectsSDK \
         -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
   cmake --build build-ae --target SchematicResolve -j
   ```

Without `AE_SDK_DIR` the effect target is skipped and everything else builds.

## Install

Sign the bundle ad hoc and copy it into the per-user MediaCore folder (no
password needed):

```sh
codesign --force --deep --sign - build-ae/plugin/SchematicResolve.plugin
D="$HOME/Library/Application Support/Adobe/Common/Plug-ins/7.0/MediaCore"
mkdir -p "$D" && rm -rf "$D/SchematicResolve.plugin"
cp -R build-ae/plugin/SchematicResolve.plugin "$D/"
```

Restart After Effects and apply **Effect > Torus > Schematic Resolve**. To
uninstall, delete `SchematicResolve.plugin` from that folder. More detail,
including an all-users install, is in `plugin/README.md`.

`panel/` holds an older stopgap: a ScriptUI panel that renders the transition
with the web prototype in headless Chrome and imports a PNG sequence
(`panel/README.md`). The native effect supersedes it.

## Tests

- `ctest --test-dir build` runs everything that needs no After Effects. CI
  runs it on macOS and Windows for every push and pull request
  (`.github/workflows/ci.yml`).
- `plugin/tests/ae/` drives After Effects 2027 through `aerender` to check the
  effect against the core's golden frames at 8, 16 and 32 bpc, with
  Multi-Frame Rendering, linear working spaces and a long soak. These need a
  local After Effects and are not run in CI.
- `core/tests/golden/make_goldens.mjs` regenerates the prototype goldens with
  Node and headless Chrome.

## Repository layout

| Path | What |
| --- | --- |
| `core/` | C++17 core: layout, analytic rasteriser, symbol library, CPU draw, the `sr_render` CLI and the tests. No After Effects headers. See `core/README.md`. |
| `core/data/symbols.srl` | The symbol library (23 symbols, instrument tags, single-stroke lettering) as one text file, compiled into the binary. |
| `plugin/` | The After Effects SmartFX effect: parameter table, mapping to the core, SDK shell, PiPL generator, bundle, and After Effects test scripts. See `plugin/README.md`. |
| `prototype/` | The web prototype (Canvas 2D) the effect is ported from. |
| `panel/` | The earlier ScriptUI panel and its headless-Chrome renderer. |
| `docs/SPEC.md` | The v1 spec. |
| `docs/CORE_NOTES.md`, `docs/PHASE1_REPORT.md` | Where the build departs from the spec, and the phase 1 report. |
| `docs/review/` | The symbol review sheet for a process engineer, and the code that generates it. |

## Images

Every picture in the repository is either the U.S. Geological Survey
photograph `prototype/photo.jpg`, the generated test pattern
`prototype/pattern.png`, or rendered from one of them by this project's code.

| File | What | Source and rights |
| --- | --- | --- |
| `prototype/photo.jpg` | 1280 x 720 crop of USGS Photographic Library photo sht00665: the remains of the St. Francis Dam and the empty reservoir, 17 March 1928, by H.T. Stearns | Public domain (U.S. Government work); source, credit and rights statement in `NOTICE.md` |
| `prototype/pattern.png` | Gradients, hard and soft edges, texture and made-up lettering | Generated by `core/tools/sr_testpattern.cpp` (`./build/core/sr_testpattern prototype/pattern.png`); part of this project, under `LICENSE` |
| `core/tests/golden/src_*.png`, `proto_*.png`, `layout_*.txt` | The two sources as the prototype samples them, and the prototype's layouts and frames | `node core/tests/golden/make_goldens.mjs` |
| `core/tests/golden/cpu_*.png` | The core's own reference frames | `./build/core/tests/sr_tests cpu_golden --update-goldens` |
| `core/samples/*.png` | Sample renders | `core/samples/render_samples.sh` |
| `panel/samples/*.png` | Panel renderer frames 20, 60 and 120 at 1920 x 1080 | `node panel/renderer/render.js --input prototype/photo.jpg ...` (see `panel/README.md`) |
| `docs/review/symbol-review.pdf` | Symbol review sheet; pictures drawn by the core from synthetic input | `node docs/review/make_symbol_review.mjs` |

## Licence

MIT, see `LICENSE`. Third-party material and its licences are listed in
`NOTICE.md`. Contributions: see `CONTRIBUTING.md`.

"After Effects" is a trademark of Adobe. This project is not affiliated with or
endorsed by Adobe.
