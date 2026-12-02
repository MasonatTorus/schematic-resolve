#!/bin/bash
# Drives After Effects 2027 with osascript to test the installed panel's render path on a scratch comp.
# AE must be running with an UNSAVED untitled project (phase A closes it without saving and starts a new one).
# Results appear as text in an "SR Report" comp in AE (DoScript returns no value and alerts are unreliable),
# so take a screenshot after each phase. Check frames land in $T/check (TIFF).
# Works with "Allow Scripts to Write Files and Access Network" OFF: the renderer is run from this shell (phase B)
# instead of via system.callSystem, which is the one step that needs the preference.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
T="${1:-$(mktemp -d /tmp/sr-aetest.XXXX)}"; mkdir -p "$T/src" "$T/check"
AE="Adobe After Effects 2027"
cp "$HOME/Library/Preferences/Adobe/After Effects/27.0/Scripts/ScriptUI Panels/Schematic Resolve.jsx" "$T/panel.jsx"
cp "$REPO/prototype/photo.jpg" "$T/"
osascript -e "tell application \"$AE\" to DoScript \"\$.global.SR_TEST_DIR='$T';\"" >/dev/null
osascript -e "tell application \"$AE\" to DoScriptFile (POSIX file \"$HERE/ae_phaseA.jsx\")" >/dev/null
R="$HOME/Library/Application Support/Schematic Resolve/renderer/sr-render"
echo '{"look":"ink","seed":1928}' > "$T/s1.json"; echo '{"look":"blue","seed":7}' > "$T/s2.json"
"$R" --input "$T/src" --settings "$T/s1.json" --out "$T/out1" --width 1920 --height 1080 --frames 121 | tail -1
"$R" --input "$T/src" --settings "$T/s2.json" --out "$T/out2" --width 1920 --height 1080 --frames 121 | tail -1
osascript -e "tell application \"$AE\" to DoScriptFile (POSIX file \"$HERE/ae_phaseC.jsx\")" >/dev/null
ls "$T/check"; echo "Test dir: $T"
