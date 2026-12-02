#!/bin/zsh
# In-AE checks for Schematic Resolve (macOS, After Effects 2027).
#   plugin/tests/ae/run.sh WORKDIR
# 1. Builds comps_b8/16/32.aep in WORKDIR through the running After Effects
#    (osascript DoScriptFile; the scripts only save projects, so "Allow Scripts
#    to Write Files and Access Network" can stay off).
# 2. Renders every check with aerender (TIFF Sequence with Alpha).
# 3. Converts to PNG and compares with sr_compare against the cpu_ goldens,
#    the CLI, and between renders.
# Needs build/core/sr_render and sr_compare, and After Effects running.
set -u
W=${1:?usage: run.sh WORKDIR}; W=${W:A}; mkdir -p $W
H=${0:A:h}; R=${H:h:h:h}; C=$R/build/core/sr_compare; G=$R/core/tests/golden
AE="Adobe After Effects 2027"; AER="/Applications/$AE/aerender"; TIF="TIFF Sequence with Alpha"

for b in 8 16 32; do
  sed -e "s|__BPC__|$b|" -e "s|__SRC__|$G/src_photo.png|" -e "s|__PROJ__|$W/comps_b$b.aep|" $H/comps.jsx.tmpl > $W/comps_b$b.jsx
  osascript -e "tell application \"$AE\" to DoScriptFile \"$W/comps_b$b.jsx\"" >/dev/null
  [[ -f $W/comps_b$b.aep ]] || { echo "could not build comps_b$b.aep"; exit 1; }
done

ren() { # project comp start end outpattern [aerender args...]
  local p=$1 c=$2 s=$3 e=$4 o=$5; shift 5; mkdir -p ${o:h}
  "$AER" -project "$W/$p" -comp "$c" -s $s -e $e -OMtemplate "$TIF" -output "$o" "$@" > "${o:h}/log_${c}_$s.txt" 2>&1
}
for b in 8 16 32; do
  for look in ink blue torus; do for pf in build:30 hold:65 resolve:98 end:143; do
    ren comps_b$b.aep look_$look ${pf#*:} ${pf#*:} "$W/r/b$b/g/${look}_${pf%%:*}_[#####].tif"
  done; done
  ren comps_b$b.aep keyframed 24 24 "$W/r/b$b/kf/kf_[#####].tif"
done
for b in 8 32; do
  ren comps_b$b.aep look_ink 0 143 "$W/r/b$b/mfr_on/f_[#####].tif" -mfr ON 100
  ren comps_b$b.aep look_ink 0 143 "$W/r/b$b/mfr_off/f_[#####].tif" -mfr OFF 100
  ren comps_b$b.aep ink_half 30 98 "$W/r/b$b/half/f_[#####].tif" -RStemplate "Current Settings"
  ren comps_b$b.aep ink_quarter 30 98 "$W/r/b$b/quarter/f_[#####].tif" -RStemplate "Current Settings"
done
ren comps_b8.aep sample_key 65 65 "$W/r/b8/key/key_[#####].tif"

mkdir -p $W/cli
$R/build/core/sr_render --image $G/src_photo.png --set build_progress=50 --frame 24 --out $W/cli/kf50_f24.png
$R/build/core/sr_render --image $G/src_photo.png --set look=blueprint --set show_key=on --set tag_prefix=12 --frame 65 --out $W/cli/key_f65.png

png() { local p=${1:r}.png; [[ -f $p ]] || sips -s format png "$1" --out "$p" >/dev/null; echo $p; }
echo "== goldens (AE vs cpu_)"
for b in 8 16 32; do for look in ink blue torus; do for pf in build:30 hold:65 resolve:98 end:143; do
  t=$W/r/b$b/g/${look}_${pf%%:*}_$(printf %05d ${pf#*:}).tif
  printf "b%-2s %-5s %-7s " $b $look ${pf%%:*}; [[ -f $t ]] && $C $(png $t) $G/cpu_${look}_${pf%%:*}.png || echo MISSING
done; done; done
echo "== keyframed Build Progress at frame 24 vs CLI build_progress=50"
for b in 8 16 32; do printf "b%-2s " $b; $C $(png $W/r/b$b/kf/kf_00024.tif) $W/cli/kf50_f24.png; done
echo "== MFR on vs off, frames 0-143"
for b in 8 32; do worst=0; n=0
  for f in $W/r/b$b/mfr_on/*.tif(N); do s=$($C $(png $f) $(png $W/r/b$b/mfr_off/${f:t})); n=$((n+1)); m=${${s##*max }%% *}; (( m > worst )) && worst=$m; done
  echo "b$b frames $n, worst max diff $worst"; done
echo "== Half / Quarter vs the full render box-filtered"
for b in 8 32; do for rs in half:2 quarter:4; do for f in 30 65 98; do
  printf "b%-2s %-7s f%-3s " $b ${rs%%:*} $f
  $C $(png $W/r/b$b/${rs%%:*}/f_$(printf %05d $f).tif) $(png $W/r/b$b/mfr_on/f_$(printf %05d $f).tif) --box ${rs#*:}
done; done; done
echo "== Symbol Key sample vs CLI"; $C $(png $W/r/b8/key/key_00065.tif) $W/cli/key_f65.png
