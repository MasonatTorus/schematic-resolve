# Schematic Resolve panel (After Effects 2027, macOS)

A stopgap for the native effect: a dockable ScriptUI panel that renders the Schematic Resolve transition for the selected layer with the web prototype's engine, and drops the result into the comp as a PNG sequence.

## Install

```sh
panel/install.sh            # AE 2027 (folder 27.0); pass another version folder as $1 if needed
```

No sudo. It installs:

| What | Where |
| --- | --- |
| Panel | `~/Library/Preferences/Adobe/After Effects/27.0/Scripts/ScriptUI Panels/Schematic Resolve.jsx` |
| Renderer (self-contained copy, incl. `engine.js`) | `~/Library/Application Support/Schematic Resolve/renderer/` |
| Uninstaller | `~/Library/Application Support/Schematic Resolve/uninstall.sh` |

Needs Node.js (found at install time; its path is written into the `sr-render` launcher) and Google Chrome in `/Applications`. Once installed, this repo can be deleted.

## The one preference it needs

**After Effects > Settings > Scripting & Expressions > Allow Scripts to Write Files and Access Network** must be on. The panel writes temporary files and runs the renderer; without the setting it shows a message saying where to turn it on, and does nothing else.

## Use

1. Restart After Effects after installing, then open **Window > Schematic Resolve.jsx** (bottom of the Window menu). Dock it anywhere.
2. Select one layer in the active comp.
3. Set Look, Shapes Draw By, Stencil Ink, Cell Size, Connecting Lines, Build Start/Duration, Resolve Start/Duration (frames, from the layer's in point), Resolve Mode and Random Seed, then press **Render**.

The panel exports the layer as it appears in the comp, at comp size (one frame for a still, or the frames from the in point for moving footage). It renders `max(Build Start + Build Duration, Resolve Start + Resolve Duration) + 1` frames and imports them as a sequence at the comp frame rate. The sequence goes directly above the layer, starting at its in point. The last frame is the fully resolved source, so the original layer takes over when the sequence ends. Press Render again with new settings and the earlier result for that layer is replaced (layer, footage item and its frames), not stacked.

Results are written to `~/Documents/Schematic Resolve Renders/<comp>_<layer>_<time>/frames/` (plus `settings.json` and `render.log`). Imported items go in a project folder called "Schematic Resolve Renders". Rendering 121 frames at 1080p takes about 25 s, and After Effects is busy while it runs.

Limits of the stopgap: the drawing fills the whole comp frame, including areas the layer does not cover (they read as black). Moving footage is redrawn per frame, with no anti-shimmer. Each render is a fixed set of frames, so change the settings and render again rather than keyframing them.

## Renderer on its own

```sh
node panel/renderer/render.js --input prototype/photo.jpg --settings s.json --out out/ --width 1920 --height 1080 [--frames N]
```

`--input` is an image (PNG, JPEG, WebP or TIFF) or a folder of numbered frames. Settings use the prototype's parameter ids (`look`, `draw`, `inkSrc`, `cell`, `conn`, `bStart`, `bDur`, `rStart`, `rDur`, `rMode`, `seed`, and the rest of `PRM` in `prototype/engine.js`), and missing keys keep the prototype defaults. It runs `prototype/engine.js` unchanged in headless Chrome over the DevTools protocol (no npm packages). Output is deterministic for a given seed. `samples/` holds frames 20, 60 and 120 of `prototype/photo.jpg` at 1920x1080 with default settings.

## Uninstall

```sh
~/Library/Application\ Support/Schematic\ Resolve/uninstall.sh     # or panel/uninstall.sh
```

This removes the panel and the renderer. Renders in `~/Documents/Schematic Resolve Renders` are kept, so delete them by hand if you want them gone. Restart After Effects afterwards.

## Testing in After Effects

`tests/run_ae_test.sh` drives a running After Effects (with an unsaved, untitled project) via `osascript`. It builds a test comp, exports the source with the panel's code, renders, and places the result twice (the second render must replace the first). It then renders check frames from the comp.
