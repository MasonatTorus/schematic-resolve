#!/bin/bash
# Removes the Schematic Resolve panel and renderer. Rendered frames in ~/Documents/Schematic Resolve Renders are kept.
set -u
rm -f "$HOME/Library/Preferences/Adobe/After Effects/"*/Scripts/ScriptUI\ Panels/Schematic\ Resolve.jsx
rm -rf "$HOME/Library/Application Support/Schematic Resolve"
echo "Removed the Schematic Resolve panel and renderer. Restart After Effects."
