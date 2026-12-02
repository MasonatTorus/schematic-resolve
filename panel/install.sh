#!/bin/bash
# Installs the Schematic Resolve panel for After Effects 2027 (per user, no sudo) and its renderer.
#   Panel:    ~/Library/Preferences/Adobe/After Effects/<ver>/Scripts/ScriptUI Panels/Schematic Resolve.jsx
#   Renderer: ~/Library/Application Support/Schematic Resolve/renderer/  (self-contained copy; this repo can be deleted afterwards)
# Usage: panel/install.sh [AE version folder, default 27.0]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
AEVER="${1:-27.0}"
PANEL_DIR="$HOME/Library/Preferences/Adobe/After Effects/$AEVER/Scripts/ScriptUI Panels"
RENDERER_DIR="$HOME/Library/Application Support/Schematic Resolve/renderer"

NODE="$(command -v node || true)"
[ -z "$NODE" ] && [ -x /opt/homebrew/bin/node ] && NODE=/opt/homebrew/bin/node
[ -z "$NODE" ] && [ -x /usr/local/bin/node ] && NODE=/usr/local/bin/node
[ -n "$NODE" ] || { echo "Node.js not found. Install it (brew install node) and run again." >&2; exit 1; }
CHROME="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
[ -x "$CHROME" ] || echo "Warning: Google Chrome not found at $CHROME; the renderer needs it (or set SR_CHROME)." >&2

mkdir -p "$RENDERER_DIR/fonts" "$PANEL_DIR"
cp "$HERE/renderer/render.js" "$HERE/renderer/harness.html" "$RENDERER_DIR/"
cp "$HERE/renderer/fonts/"* "$RENDERER_DIR/fonts/"
cp "$REPO/prototype/engine.js" "$RENDERER_DIR/engine.js"
cat > "$RENDERER_DIR/sr-render" <<LAUNCH
#!/bin/bash
# Launcher used by the After Effects panel (AE runs scripts without the shell PATH, so node's path is fixed here).
exec "$NODE" "$RENDERER_DIR/render.js" --engine "$RENDERER_DIR/engine.js" "\$@"
LAUNCH
chmod 755 "$RENDERER_DIR/sr-render"
cp "$HERE/Schematic Resolve.jsx" "$PANEL_DIR/"
cp "$HERE/uninstall.sh" "$RENDERER_DIR/../uninstall.sh"; chmod 755 "$RENDERER_DIR/../uninstall.sh"

echo "Installed panel:    $PANEL_DIR/Schematic Resolve.jsx"
echo "Installed renderer: $RENDERER_DIR (node: $NODE)"
echo "Restart After Effects, then open Window > Schematic Resolve.jsx."
