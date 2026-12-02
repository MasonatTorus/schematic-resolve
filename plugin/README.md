# Schematic Resolve: After Effects effect

A SmartFX effect shell around `core/` (spec: Architecture).

| Path | What | Needs the AE SDK |
| --- | --- | --- |
| `src/ParamTable.*` | The 41 Effect Controls and 8 group topics, in the spec's order: names, types, ranges, defaults, flags, stable disk IDs | no |
| `src/ParamMapping.*` | Effect Controls values to `sr::Params`; Custom-colour visibility | no |
| `tests/test_params.cpp` | Table against the spec, defaults against the core (`sr_plugin_tests`) | no |
| `src/EffectInfo.h` | Name, match name `TORUS_SchematicResolve`, version, out flags | yes |
| `pipl/gen_pipl.cpp` | Generates the PiPL `.r` from `EffectInfo.h` (one source for code and PiPL) | yes |
| `src/SchematicResolve.cpp` | Entry points, PARAMS_SETUP from the table, SMART_PRE_RENDER / SMART_RENDER, MFR flags, 8/16/32 bpc | yes |
| `resources/` | `Info.plist` template and `PkgInfo` for the `.plugin` bundle | no |

The effect compiles against the After Effects 2027 SDK (27.0) with the
command-line tools only, and renders in After Effects 2027 on macOS on the CPU
path; see "Verified in After Effects" below.

## Building the effect (macOS)

The command-line tools are enough: clang builds universal (arm64 + x86_64)
binaries, and `Rez`, `codesign` and `notarytool` are all present. Full Xcode is
not needed for the CPU effect; it is needed in phase 3 for the Metal compiler.

1. Sign in at <https://developer.adobe.com/after-effects/> with your Adobe
   account, open the After Effects SDK download, and download the macOS SDK
   for the current After Effects release (and the one before, for testing).
2. Unzip it outside the repository, e.g. `~/SDKs/AfterEffectsSDK/`. The folder
   to use is the one that contains `Examples/Headers/AE_Effect.h`.
   Do not commit the SDK: its licence does not allow redistribution.
3. Build:

   ```sh
   cmake -S . -B build-ae -DAE_SDK_DIR="$HOME/SDKs/AfterEffectsSDK" \
         -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
   cmake --build build-ae --target SchematicResolve -j
   ```

4. Sign ad hoc (Developer ID signing and notarisation come in phase 4) and
   install. The per-user MediaCore folder needs no password, and After
   Effects loads effects from it:

   ```sh
   codesign --force --deep --sign - build-ae/plugin/SchematicResolve.plugin
   D="$HOME/Library/Application Support/Adobe/Common/Plug-ins/7.0/MediaCore"
   mkdir -p "$D" && rm -rf "$D/SchematicResolve.plugin"
   cp -R build-ae/plugin/SchematicResolve.plugin "$D/"
   ```

   For all users of the machine, copy it instead to
   `/Library/Application Support/Adobe/Common/Plug-ins/7.0/MediaCore/`
   (needs `sudo`), or to the `Plug-ins` folder inside the After Effects
   application folder.

5. Start After Effects and apply **Effect > Torus > Schematic Resolve**.

Windows: the same CMake with Visual Studio 2022 and `-DAE_SDK_DIR=...`
builds `SchematicResolve.aex`; PiPLtool comes with the SDK.

## How the shell behaves

- Timing: frames since the layer's in point. Build Progress and Resolve
  Progress override the timing only while they have keyframes; this is read
  with AEGP calls in `SMART_PRE_RENDER` and works with Multi-Frame Rendering
  on, so there is no separate Timing popup.
- Linear working space (Project Settings > Linearize Working Space): the
  effect reads the comp's working-space profile. When its approximate gamma
  is about 1, pixels are encoded to display-referred values before sampling
  and decoded again on output, so tone does not depend on the project. The
  curve comes from the profile description, "<base profile> (linear)": a
  stated gamma ("Rec.709 Gamma 2.4", used when the working space is None) is
  a pure power, anything else the sRGB curve. Primaries are not converted.
  At 8 bpc each linear code is read as the middle of the display range that
  rounds to it (one dark code spans many display levels: code 0 of a 2.4
  power covers display 0 to 0.1), not as its linear point.
- Cell Size clamp (more than 250,000 cells): the core clamps silently. The
  only standard SDK route for a message is `return_msg` with
  `PF_OutFlag_DISPLAY_ERROR_MESSAGE`, which raises a modal dialog for every
  frame rendered, including under aerender and MFR, so the shell does not use it.
- Memory: no `PF_Cmd_ACQUIRE_MEMORY`; the engine's 64-entry layout cache is
  the bound.
- Moving footage (Steady Motion, Source group, on when applied, off in
  projects saved before it existed): `SMART_PRE_RENDER` also checks out the
  source at t-2, t-1, t+1 and t+2 (inside the layer), so a frame depends only
  on fixed inputs and MFR holds. Each neighbour is hashed as AE supplies it
  and converted only if the engine has not sampled it yet; consecutive frames
  share three of the four. The core decides each cell on a bilateral temporal
  mean of luminance, quantised to 0.06 tone bands (spec, Motion footage). A
  still, whose neighbours are identical, renders exactly as with it off. Off
  skips the extra checkouts, which matters when the upstream layer is costly
  to render (scrubbing renders up to five upstream frames per frame).


## Verified in After Effects

After Effects 2027 (27.0 build 78), macOS, Apple silicon, CPU path, 1 December
2026. Renders went through aerender from projects built by script; frames were
compared with `sr_compare` (8-bit units; 16 and 32 bpc output written as 8-bit
TIFF). `tests/ae/run.sh WORKDIR` repeats the build, render and compare steps.

These checks ran on the earlier test stills, which were replaced before the
public release (with `prototype/photo.jpg` and `prototype/pattern.png`). The
After Effects sample renders in `samples/` were removed with them and will be
regenerated, and the figures below re-measured, at the next After Effects run.

| Check | Result |
| --- | --- |
| Effect > Torus > Schematic Resolve, applies to a layer | pass |
| 40 controls in 8 groups, defaults as the spec | pass (read back by script) |
| 12 golden frames vs `cpu_` goldens, 8 bpc | pass: max 1/255, mean 0.000 |
| same, 16 bpc | pass: max 1/255, mean at most 0.183 |
| same, 32 bpc | pass: max 1/255, mean at most 0.187 |
| Keyframed Build Progress (0 to 100 over frames 0 to 48), frame 24 vs CLI `build_progress=50` | pass: max 0 (8 bpc), 1 (16, 32 bpc) |
| MFR on vs off, frames 0 to 143, 8 and 32 bpc | pass: identical |
| Half resolution vs full render box-filtered, frames 30 to 98 | 4x4 block mean at most 2.97/255, level within 0.3/255 |
| Quarter resolution vs full render box-filtered, frames 30 to 98 | 4x4 block mean at most 4.88/255 (limit 4), level within 0.6/255; see below |
| Saved project reopened and re-saved, then rendered | pass: identical |
| Symbol Key with Tag Prefix 12 vs CLI | pass: max 1/255 |
| Linear working space, sRGB + Linearize (32 bpc) | pass: AE passes linear pixels; output max 1/255 vs the CLI (24.7/255 4x4 mean with the conversion off) |
| Linear working space, None + Linearize (Rec.709 Gamma 2.4) | pass: 0.33/255 4x4 mean, in display terms |
| Linearize off, None + Linearize, sRGB + Linearize, each at 8, 16 and 32 bpc: 3 looks x frames 30, 65, 98, 143 vs `cpu_` goldens (`tests/ae/linear.sh`) | pass, 108 of 108: off max 1/255; sRGB + Linearize 4x4 mean at most 0.46; None + Linearize at most 0.41 in the frame's linear codes; AE vs the core fed the same linear buffer (`sr_linear_sim`) mean 0.000 at 8 bpc, 0.18 at 16 |
| Linear working space, ACES CG Linear (AP1) | close: 2.1/255 4x4 mean in display terms (primaries not converted) |
| OCIO colour management (ACES 1.2) | not verified: the footage layer itself renders empty under aerender |
| Steady Motion: a project saved before the control existed loads it off; a new instance is on | pass (read back by script) |
| Moving footage, 72 frames of scene16 (map, slow drift) and scene13 (grainy photo), 1080p 8 bpc, Steady Motion on and off: MFR on vs off | pass: identical (max 0), all frames |
| same, AE output vs the core rendered from the source pixels AE supplied | pass: max 1/255, all frames |
| same, share of static cells (raw luminance moved < 0.01) changing symbol per frame, off to on | scene13 5.25% to 1.33%, scene16 5.55% to 3.11%; cells held still over the clip: scene13 4.74% to 0.69% |
| same, mean render time per frame, MFR off (instrumented build) | scene16 68.6 to 73.5 ms, scene13 59.1 to 64.1 ms (+5 ms with Steady Motion) |
| Soak (`tests/ae/soak.sh`): 10-minute 3840x2160 24 fps comp of looped scene13 footage, Steady Motion on, Cell Size, Contrast, Density, Build Progress and Resolve Progress keyframed, rendered by aerender to PSD, 2 h budget | 1 full pass of 14,400 frames in 30 min, no errors, aerendercore RSS 1.8 to 8.2 GB with no trend, footprint 13 to 14 GB; pass 2 ran while the Mac was put to sleep (dark wakes, thermal-emergency sleeps) and ended at frame 9,696 when aerendercore crashed in After Effects' Photoshop output writer (not in the effect); its 9,696 frames match pass 1 exactly |
| Custom colours show and hide with Look, through the Effect Controls popup | pass (screenshots); a change made by script hides them but leaves a blank row gap until the panel re-lays out |

Half and Quarter: the core solves the layout on the full-resolution cell
grid and draws symbols from a full-resolution atlas, so from a box-filtered
source Half and Quarter match the full render scaled down (core test: same
cells, symbols and links; 4x4 block mean at most 2.6/255). After Effects'
reduced source is not a box average of the full frame (Quarter source vs box
filter: 4x4 block mean 5.2/255; Half 2.6/255), so per-cell tone shifts (mean
0.022 at Quarter, 0.006 at Half) and nearby symbols are chosen in some cells
(same symbol in 61% of cells at Quarter, 83% at Half). The AE output is
identical to the core rendered from the pixels AE supplied, so the remaining
difference is in the source pixels.

aerender reads After Effects' disk cache: a frame rendered once comes back
from the cache after the plugin binary changes. Compare builds on frames not
rendered before (or change a control that does not alter the frame, such as
a Resolve Start beyond the comp).

New projects can come up with Project Settings > Linearize Working Space on.
Test projects should set `linearizeWorkingSpace` explicitly. With working
space None and Linearize on, After Effects writes the rendered file in linear
codes (no profile to convert to), so even a plain footage comp is about
37/255 off its display-referred source; compare such frames with
`sr_compare --linear-b 2.4` (golden to linear codes) or `--linear-a 2.4`.
An 8-bit linear buffer loses the darks: ink on paper at 8 bpc measures 0.60
4x4 mean in display terms (0.33 at 16 and 32 bpc), and the dark Torus orange
paper 1.0 to 1.4 in display terms once AE writes it as 8-bit linear codes
(0.06 to 0.13 in those codes). Before midpoint decoding, ink at 8 bpc was
2.39 in display terms.

## Open before phase 3

- Quarter resolution in After Effects stays above the 4/255 block tolerance
  because of AE's own source downsampling (see above); identical layouts
  would need the full-resolution source.
- Linear working spaces with other primaries (ACEScg) and OCIO projects.
- Script-driven Look changes leave a blank gap in the Effect Controls panel.
- sRGB + Linearize at 8 bpc: a few isolated pixels differ by up to about
  230/255 (4x4 block mean at most 0.46, so they are single-pixel stroke
  edges, not tone); not investigated further.
