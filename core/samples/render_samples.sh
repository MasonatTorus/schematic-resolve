#!/bin/sh
# Renders the review samples in this folder with the command line tool.
#   cmake -S . -B build && cmake --build build && core/samples/render_samples.sh
set -e
cd "$(dirname "$0")"
R=../../build/core/sr_render
B=../../prototype/photo.jpg
A=../../prototype/pattern.png
$R --image $B --frame 30 --out photo_ink_f030_build.png
$R --image $B --frame 65 --out photo_ink_f065_hold.png
$R --image $B --frame 98 --out photo_ink_f098_resolve.png
$R --image $A --set look=blueprint --frame 65 --out pattern_blueprint_f065_hold.png
$R --image $A --set look=torus_orange --set stencil_ink=flat --set order=centre_out --frame 40 --out pattern_torus_flat_centre_f040.png
$R --image $B --set look=redline --set draw_by=contours --set edge_sensitivity=70 --set rotation=45 --frame 65 --out photo_redline_contours_f065.png
$R --image $B --params sample_params.txt --frame 65 --out photo_custom_params_f065.png
$R --image $B --set show_key=on --set paper_texture=60 --frame 65 --out photo_key_texture_f065.png
