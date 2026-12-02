The build spec for Schematic Resolve, a native After Effects effect that redraws footage as a P&ID drawing and resolves it into the source. Written 2026-12-01, before the build started; kept as the reference the build is measured against. Where the build departs from it, see `docs/CORE_NOTES.md`.

**Links:** [Web prototype](../prototype/) (`prototype/schematic-resolve.src.html` and `prototype/engine.js`)


## Summary

Schematic Resolve is a native After Effects effect that redraws any layer as a P&ID drawing, then resolves it into the original footage. Editors apply it to a still or a clip, set when the drawing builds and when it resolves, and get a render-ready transition with no precomps, scripts or expressions.

It is built from the web prototype, which fixes the look and the parameter set: [Schematic Resolve prototype](../prototype/). Where this spec and the prototype disagree, the spec wins.

**Goals**

- One effect, applied to one layer, gives the whole build-in, hold and resolve with no extra layers.
- Symbols are drawn to ISA-5.1 and ISO 10628, so the drawing holds up in front of engineers.
- Every frame renders independently and deterministically, so Multi-Frame Rendering, render queue and Media Encoder all give identical output.
- 1080p previews in real time on a 2023 MacBook Pro (M2 Pro); 4K renders at a reasonable speed (targets under Performance).

**Non-goals for v1**

- Editing individual symbols by hand. The drawing is generated; editors steer it with parameters and the seed.
- Exporting the drawing as vector shape layers or SVG (a v2 candidate).
- Premiere Pro support (the SDKs differ; a v2 candidate).
- Custom symbol libraries loaded by users (v1 ships one fixed library; the format is designed so this can follow).

## How editors use it

The editor drops the effect on a layer and scrubs. The defaults give a usable 6-second transition at any resolution, so most shots only need timing and a look.

1. Apply **Effect > Torus > Schematic Resolve** to a footage, still or precomp layer.
2. Set **Build-in Start** and **Resolve Start** in frames, relative to the layer's in point, or keyframe **Build Progress** and **Resolve Progress** directly (see Time model).
3. Pick a **Look** and a **Shapes Draw By** mode; adjust **Cell Size** for how much of the picture the drawing carries.
4. Change **Random Seed** until the arrangement reads well; the seed is the only way to reroll the layout.
5. Render. Output is identical across preview, render queue and Media Encoder.

The Effect Controls panel groups parameters exactly as the prototype does: Source, Drawing, Grid, Symbols, Look, Connections, Build-in, Resolve. Groups use AE topics (twirl-downs), with Look and Build-in closed by default.

The effect also renders a **Symbol Key** overlay when the **Show Key** checkbox is on: the active symbol set from light to dense, for checking a look. It is a working aid and is never on by default.

## Parameters

Forty-one controls in eight groups; every one is keyframeable unless marked static. Pixel values are in layer pixels at 100% and scale with the render's downsample factor, so previews at Half look like the full render.

| Group | Control | Type | Range | Default | What it does |
| --- | --- | --- | --- | --- | --- |
| Source | Source Layer | Layer | any layer | this layer | Image the drawing samples and resolves into. Lets editors draw from a clean plate while resolving a graded one |
| Source | Steady Motion | Checkbox | on/off | on (off in projects saved before it existed) | Moving footage: decide each cell on tone smoothed over the source two frames either side, in ±0.03 bands, so static areas hold their symbols. Off decides on the current frame alone and skips the extra source frames |
| Drawing | Shapes Draw By | Popup (static) | Halftone · Symbol choice · Contours | Halftone | Halftone sizes symbols by tone; Symbol choice uses tone only to pick symbols; Contours keeps edge cells only |
| Drawing | Stencil Ink | Popup | Photo through stencil · Flat ink | Photo through stencil | Fill strokes with the toned source, or with the Look's ink colour |
| Drawing | Smallest Symbol | Slider | 5–100% | 30% | Halftone size at the lightest tone |
| Drawing | Largest Symbol | Slider | 60–180% | 125% | Halftone size at the darkest tone; above 100% symbols overlap neighbours |
| Grid | Cell Size | Slider | 4–96 px | 20 px | Grid pitch. The main control for how much of the picture reads |
| Grid | Rotation | Popup | Orthogonal · 45° · Free | Orthogonal | How in-line symbols turn to follow edges |
| Grid | Edge Sensitivity | Slider | 0–100% | 30% | Share of cells treated as contour cells (up to 50%, or 100% in Contours) |
| Symbols | Lines & fittings | Checkbox | on/off | on | Process lines, flow arrows, reducers |
| Symbols | Instruments | Checkbox | on/off | on | ISA-5.1 bubbles with tags |
| Symbols | Valves | Checkbox | on/off | on | Gate, globe, ball, check, NC gate, control valves, relief valve |
| Symbols | Equipment | Checkbox | on/off | on | Pumps, compressor, exchanger, tank, columns |
| Symbols | Contrast | Slider | 50–250% | 150% | Tone contrast before symbol choice |
| Symbols | Blank Threshold | Slider | 0–60% | 16% | Tone below which a cell stays blank paper |
| Symbols | Tag Prefix | Text (static) | up to 4 chars | none | Optional area code on instrument tags (for example 12-FT-101) |
| Look | Look | Popup | Drafting ink · Blueprint · Torus orange · Redline · Custom | Drafting ink | Paper and ink colours |
| Look | Paper Colour | Colour | any | per Look | Shown when Look is Custom |
| Look | Ink Colour | Colour | any | per Look | Shown when Look is Custom |
| Look | Line Weight | Slider | 0.25–6 px | 1.4 px | Symbol stroke |
| Look | Source Ghost | Slider | 0–60% | 8% | Faint source under the drawing during the build |
| Look | Paper Texture | Slider | 0–100% | 0% | Procedural paper grain and blueprint mottle |
| Connections | Connecting Lines | Popup | Off · Straight runs · Elbows · Both | Both | How symbols are piped together |
| Connections | Reach | Slider | 1–8 cells | 3 | Furthest a line travels to the next symbol |
| Connections | Density | Slider | 0–100% | 45% | Share of possible links drawn |
| Connections | Tone Match | Slider | 0–100% | 55% | Only link symbols of similar tone, so lines stay inside shapes |
| Connections | Process Line Weight | Slider | 0.25–6 px | 1.3 px | Signal lines draw at 60% of this |
| Connections | Signal Lines | Popup | Electrical · Pneumatic · Mixed | Mixed | Style of lines that touch instruments |
| Connections | Flow Arrows | Checkbox | on/off | on | Arrowheads on some process lines |
| Build-in | Build Start | Slider | −600 to 600 f | 0 | Frame the build begins, from the layer in point |
| Build-in | Build Duration | Slider | 1–600 f | 54 | Frames from first to last symbol |
| Build-in | Build Progress | Slider | 0–100% | driven | Optional override; when keyframed, Start and Duration are ignored |
| Build-in | Order | Popup | Sweep L→R · Sweep R→L · Top down · Centre out · Darkest first · Random | Sweep L→R | Arrival order of cells |
| Build-in | Pop Overshoot | Slider | 0–100% | 60% | Bounce as each symbol scales in |
| Resolve | Resolve Start | Slider | −600 to 600 f | 76 | Frame the resolve begins |
| Resolve | Resolve Duration | Slider | 1–600 f | 44 | Frames to full source |
| Resolve | Resolve Progress | Slider | 0–100% | driven | Optional override, like Build Progress |
| Resolve | Mode | Popup | Cell dissolve · Crossfade · Luma | Cell dissolve | How the source comes through |
| Resolve | Overlap | Slider | 0–90% | 45% | How long symbols stay over the source before fading |
| Resolve | Random Seed | Slider (static) | 0–99999 | 1928 | Rerolls layout, variants and tags |
| Resolve | Show Key | Checkbox | on/off | off | Overlays the symbol key (working aid) |

New against the prototype: Source Layer, Steady Motion, Tag Prefix, Custom look colours, Paper Texture, the two Progress overrides, extra build orders and Show Key.

## Render pipeline

Each frame runs in two halves: a **layout** that depends only on the source and the static parameters (cached), and a **draw** that depends on time (cheap). A still source computes the layout once per parameter change; moving footage recomputes it per frame.

**Layout (cached per source frame + parameter hash)**

1. **Sample.** Downsample the Source Layer to the grid: mean Rec. 709 luminance per cell, plus a 3×3 Sobel gradient on the cell grid. 16- and 32-bit sources are sampled in linear light, then converted to display-referred tone so looks match 8-bit.
2. **Tone.** tone = luminance for light-ink looks, 1 − luminance for dark-ink looks; then contrast about 0.5, clamped.
3. **Edges.** Sort gradient magnitudes; the top share set by Edge Sensitivity are contour cells. Their angle is the gradient angle + 90°, snapped per Rotation.
4. **Choose symbols.** Each symbol has a measured ink coverage (see Symbol library). A cell picks the symbol whose coverage is nearest tone × max coverage; contour cells pick only from in-line symbols. The seed picks the runner-up 35% of the time, for variety. Cells under Blank Threshold stay empty (Contours mode: all non-edge cells).
5. **Size.** Halftone scale = lerp(Smallest, Largest, tone^0.85); 1.0 in the other modes.
6. **Connect.** Build the link list: straight runs to the next symbol right and down within Reach, elbows to a random symbol diagonally within Reach, gated by Density and Tone Match, at most 3 links per symbol. Any link touching an instrument is a signal line. Ends are pulled back 0.36 × cell × scale so lines meet outlines, not centres.
7. **Order.** Give every cell an arrival value 0–1 for the build and the resolve from Order (plus 12–15% seeded jitter).

**Draw (every frame)**

1. Fill paper; add Paper Texture and the Source Ghost (multiply on light paper, screen on dark).
2. Resolve layer: in Crossfade, the whole source at the resolve alpha; in Cell or Luma, per-cell source tiles at their own alpha.
3. Stencil layer: draw links (draw-on along their route once both ends have arrived), then symbols (scale-in with overshoot), each faded by its own resolve progress.
4. Stencil Ink = Photo: fill the stencil layer's coverage with the toned source (source-in). Flat: the stencils are already in ink colour.
5. Composite stencil over paper and resolve layers; output premultiplied, at the layer's bit depth.

All randomness comes from a counter-based hash of (seed, cell index, purpose), never from a running generator, so any frame, tile or thread gets the same answer.

## Symbol library

v1 ships the prototype's 23 symbols, drawn to ISA-5.1 (instrumentation) and ISO 10628-2 (process equipment and valves). An engineer signs off the set before release (see Risks).

| Family | Symbol | Convention | In-line |
| --- | --- | --- | --- |
| Lines & fittings | Process line | Solid, heavier than signal lines | yes |
| Lines & fittings | Process line with flow arrow | Filled arrowhead on the line | yes |
| Lines & fittings | Concentric reducer | Trapezoid between two pipe sizes | yes |
| Instruments | Field mounted | Plain circle, tag letters over loop number | no |
| Instruments | Control room, accessible | Circle with one horizontal line | no |
| Instruments | Behind the panel | Circle with a dashed horizontal line | no |
| Instruments | Shared display / DCS | Circle inside a square, with line | no |
| Instruments | PLC function | Diamond inside a square, with line | no |
| Instruments | Computer function | Hexagon, with line | no |
| Valves | Gate | Two triangles tip to tip | yes |
| Valves | Globe | Gate body with a solid centre dot | yes |
| Valves | Ball | Gate body with an open centre circle | yes |
| Valves | Check | Triangle to a bar, flow toward the bar | yes |
| Valves | Gate, normally closed | Filled body | yes |
| Valves | Control valve, diaphragm | Body, stem, dome actuator | yes |
| Valves | Control valve, motor | Body, stem, circled M | yes |
| Valves | Pressure relief | Angle body, inlet below, spring above | no |
| Equipment | Centrifugal pump | Circle, tangential discharge, base | no |
| Equipment | Compressor | Circle with converging lines | no |
| Equipment | Heat exchanger | Circle crossed by a zigzag tube | no |
| Equipment | Storage tank | Cone roof | no |
| Equipment | Tray column | 2:1 elliptical heads, staggered trays with downcomers | no |
| Equipment | Packed column | Heads, crosshatched packed beds | no |

**Drawing rules**

- Symbols are authored as vector paths in a unit cell, centred, in-line ones running left to right with pipe stubs to ±0.5 so neighbours join.
- Proportions: valve body 0.52 × 0.34; instrument bubble 0.60 across; tag letters 0.17 high, loop numbers 0.13.
- Instrument tags draw from a list of real ISA function letters (FT, PT, TIC, LIC, FIC, PI, TT, LT, PIC, FY, TI, LSH) with loop numbers, varied by seed, prefixed by Tag Prefix when set.

**Atlas and ranking**

- At load and when Line Weight changes, each symbol (and each tag variant) is rasterised once into a mip-mapped atlas at the largest needed size: Cell Size × Largest Symbol × downsample.
- Coverage is measured on a fixed 64 × 64 render with the current line weight, then symbols are sorted light to dense. That sorted list drives symbol choice, so adding a symbol needs no tuning.
- The library lives in one data file (paths + metadata: id, family, in-line, variants). v2 user libraries load the same format.

## Time model and determinism

Every frame is a pure function of (source pixels, parameter values at that time, layer-relative frame number). Nothing carries over from the previous frame, which is what Multi-Frame Rendering requires.

- **Build progress** for a cell: p = (frame − Build Start − arrival × span) / popLen, where popLen = max(3, 0.22 × Build Duration) and span = Build Duration − popLen. Scale = mix(smoothstep(p), back-ease(p), Pop Overshoot); alpha = clamp(2.5p).
- **Links** start drawing 0.6 × popLen after the later of their two ends arrives and take 1.4 × popLen to draw on.
- **Resolve progress** r = (frame − Resolve Start) / Resolve Duration. Cell and Luma modes give each cell r' = (r − arrival × 0.62) / 0.38. Source alpha = r' / (1 − Overlap); stencil alpha = 1 − smoothstep((r' − Overlap) / (1 − Overlap)).
- **Progress overrides.** When Build Progress or Resolve Progress has keyframes, that value replaces the frame-based formula, so editors can ease, hold or reverse with the graph editor.
- **Frame rate.** Start and Duration are in frames of the comp; a 24 fps and a 60 fps comp with the same seconds look the same if editors set the same seconds (the UI shows both frames and timecode).
- **Motion footage.** Layout is recomputed per source frame. Symbol identity is kept stable across frames where a cell's choice does not change, so moving footage shimmers only where the picture changes. Hysteresis on tone (±0.03) stops cells flickering between two symbols. It is stateless, so MFR holds: with Steady Motion on, pre-render also checks out the source at fixed offsets (t−2, t−1, t+1, t+2, inside the layer), and each cell decides on a temporal mean in which a neighbour counts only as far as its luminance agrees with the current frame (weight (1−(d/0.06)²)², zero beyond 0.06). Where the picture changes the current frame wins; where it is static grain averages out. That tone is then quantised to bands 0.06 wide with edges on the Blank Threshold, so a cell changes symbol only when its smoothed tone crosses a band edge. A frame whose neighbours are all identical to it (a still, a held frame) renders exactly as without them.
- **Seeds.** One seed, hashed with cell index and a purpose tag (variant, runner-up pick, jitter, link). Same seed + same source + same parameters = identical pixels on every machine and thread.

## Architecture

A C++ effect on the After Effects SDK, written as a SmartFX plugin with a GPU render path and a CPU fallback that produce the same pixels.

- **SmartFX.** `PF_Cmd_SMART_PRE_RENDER` checks out the Source Layer (full frame, since cells need whole-frame sampling and the link layout spans the frame); `PF_Cmd_SMART_RENDER` draws. Supports 8, 16 and 32 bpc (`PF_OutFlag2_FLOAT_COLOR_AWARE`), linear-light aware.
- **Multi-Frame Rendering.** Flag `PF_OutFlag2_SUPPORTS_THREADED_RENDERING`. No mutable globals; the layout cache is thread-safe (keyed, read-mostly, with a lock only on insert). Sequence data holds only static settings and is flattened for project save.
- **GPU path.** AE's GPU effect API (`PF_OutFlag2_SUPPORTS_GPU_RENDER_F32`) with Metal on macOS and DirectX 12 / CUDA on Windows. Symbols are drawn as instanced quads sampling the atlas; links as instanced line segments with a dash/tick shader; Photo ink as a compute pass doing source-in. Layout runs on the CPU and uploads a cell buffer (position, symbol, variant, rotation, scale, arrival) and a link buffer.
- **CPU path.** Same buffers, drawn by a small SIMD rasteriser (atlas blits with bilinear filtering, analytic anti-aliased lines). Used when GPU is off or unavailable, and as the reference in tests.
- **Layout cache.** Key = hash(source frame identity + all layout parameters). Up to 64 entries, LRU, about 1 MB each at 1080p and 20 px cells. Purged on `PF_Cmd_GET_FLATTENED_SEQUENCE_DATA` and on memory pressure from `PF_Cmd_ACQUIRE_MEMORY` callbacks.
- **Atlas.** Rebuilt only when Line Weight, Cell Size × Largest Symbol or the Look colours change; shared across threads, immutable once built.
- **UI.** Standard AE params (sliders, popups, colours, layer, checkboxes) with `PF_ParamFlag_SUPERVISE` to show and hide Custom colour params and the Progress overrides. No custom UI in v1.
- **Shared core.** Layout and CPU drawing live in a plain C++ library with no AE headers, so it can be unit-tested and later wrapped for Premiere Pro or OFX.

## Performance targets

The target is real-time 1080p preview on the reference Mac with default settings; the prototype already draws a 1280 × 720 frame in under 15 ms in a browser, so these are conservative.

| Case | Reference machine | Target per frame |
| --- | --- | --- |
| 1080p, 20 px cells, still source, GPU | MacBook Pro M2 Pro | ≤ 20 ms (preview at 24 fps) |
| 1080p, 20 px cells, moving source, GPU | MacBook Pro M2 Pro | ≤ 35 ms |
| 4K, 20 px cells, moving source, GPU | MacBook Pro M2 Pro | ≤ 120 ms |
| 4K, 8 px cells (about 130,000 cells), GPU | Windows, RTX 4070 | ≤ 150 ms |
| 1080p, defaults, CPU path | MacBook Pro M2 Pro | ≤ 150 ms |

**Limits.** At most 250,000 cells per frame; below that cell size the effect clamps and shows a warning in the Info panel. Links are capped at 3 per symbol, so the link buffer is bounded at 1.5× the cell count.

## Platforms, build and packaging

Ship for the current After Effects release and the one before it, on macOS (Apple silicon and Intel, universal binary) and Windows x64.

- **Build.** CMake, one tree. Xcode for the `.plugin` bundle (arm64 + x86\_64), Visual Studio 2022 for the `.aex`. The PiPL resource is generated from one source file. CI builds both on every commit.
- **Signing.** macOS: Developer ID signed and notarised. Windows: Authenticode signed.
- **Install.** A ZXP/UXP-free installer: a signed `.pkg` on macOS and an `.exe` on Windows that copy into the shared MediaCore plug-ins folder, so every installed AE version picks it up. Uninstall removes only our files.
- **Match name.** `TORUS_SchematicResolve`, stable forever, so projects keep working across versions.
- **Versioning.** Semantic versions in the PiPL and the Effect Controls header. A parameter is never removed or reordered in a released version; new parameters go at the end of their group with `PF_ParamFlag_USE_VALUE_FOR_OLD_PROJECTS` so old projects render unchanged.
- **Licensing.** No licence checks in the effect. The source is released under the licence in `LICENSE`.

## Testing and acceptance

v1 is done when every box below is ticked on both platforms.

**Automated**

- [ ] Core library unit tests: tone mapping, edge share, symbol choice, link building and timing formulas match the prototype's outputs on the two test stills (golden layouts checked in).
- [ ] Golden-frame tests: 12 reference frames (3 looks × build, hold, resolve, end) render within 1/255 per channel of the checked-in images, on GPU and CPU.
- [ ] GPU and CPU paths agree within 2/255 per channel on every golden frame.
- [ ] Determinism: the same frame rendered 100 times on 16 threads gives identical hashes.
- [ ] 8, 16 and 32 bpc all render the golden frames, compared after conversion.

**In After Effects**

- [ ] Multi-Frame Rendering on: render queue output is byte-identical to MFR off.
- [ ] Half and Quarter resolution previews look like the full render scaled down (cell size scales with downsample).
- [ ] A project saved in v1.0 opens and renders unchanged in v1.x.
- [ ] Media Encoder render of the comp matches the render queue.
- [ ] Performance targets met on the reference machines.
- [ ] No crash or leak across a 2-hour soak: a 10-minute 4K comp rendered 12 times with parameters animated.

**Sign-off**

- [ ] A process engineer reviews the symbol set and the line conventions and signs off.
- [ ] An editor builds one real production shot with it and confirms the controls are enough.

## Milestones and estimate

| Phase | Weeks | Work | Gate to pass |
| --- | --- | --- | --- |
| 1 · Core library | 1–3 | Layout + CPU drawing in plain C++; golden tests against the prototype | Matches prototype |
| 2 · AE shell, CPU | 4–6 | SmartFX effect with all 40 controls; Multi-Frame Rendering; 8, 16 and 32 bpc | Goldens render in AE |
| 3 · GPU + video | 7–10 | Metal, DirectX 12 and CUDA paths; moving footage with no shimmer | Meets perf targets |
| 4 · Ship | 11–12 | Installers, signing; engineer sign-off; 2-hour soak test; first real shot | Acceptance list done |

The estimate assumes one senior developer who has shipped an After Effects plugin before; two developers (core and SDK shell in parallel) bring it to about 8 weeks. Each gate must pass before the next phase starts. The engineer review in phase 4 needs about 2 days of a process engineer's time. These are planning estimates, not quotes.

## Risks and open questions

**Risks**

| Risk | Effect | Mitigation |
| --- | --- | --- |
| Symbols or line conventions an engineer would call wrong | Credibility with engineering audiences | Engineer sign-off before release; library is one data file, cheap to correct |
| Moving footage shimmers as cells change symbol | Unusable on video, stills only | Tone hysteresis and stable symbol identity; test on 3 real clips in milestone 3 |
| GPU and CPU paths drift apart | Different pixels in preview and render | CPU path is the reference; parity test on every golden frame in CI |
| AE SDK GPU API changes between versions | Broken GPU path after an AE update | CPU fallback always ships; GPU path behind a capability check |
| Native plugin skills are scarce | Schedule | Shared core is plain C++ and testable without AE; the SDK shell is small and isolated |

**Open questions**

- Is Premiere Pro needed in v1, or can it wait for v2?
- Should the default symbol set lean toward one process area (for example energy and utilities) rather than generic process plant?
- Do we want shape-layer or SVG export of the drawing, so designers can hand-edit a frame?
