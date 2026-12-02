#!/bin/zsh
# Working-space checks in After Effects (macOS, After Effects 2027):
#   plugin/tests/ae/linear.sh WORKDIR
# For 8, 16 and 32 bpc, three projects: Linearize Working Space off (working
# space None), on with working space None (the effect sees "Rec.709 Gamma
# 2.4 (linear)"), and on with sRGB IEC61966-2.1. Renders the three looks at
# frames 30, 65, 98 and 143 with aerender and compares them with the cpu_
# goldens. With working space None and Linearize on, After Effects writes the
# frame's linear codes as they are (it has no profile to convert to), so the
# golden is encoded the same way for the check (sr_compare --linear-b 2.4);
# at 8 and 16 bpc the frame is also compared with sr_linear_sim, the core
# given the same linear host buffer.
# Needs build/core/sr_compare and sr_linear_sim, After Effects running, and
# "Allow Scripts to Write Files and Access Network" on (the build logs).
# STEADY=0 or 1 (default 1) sets Steady Motion, which does not change a
# still: flip it to get frames the disk cache has not seen.
set -u
W=${1:?usage: linear.sh WORKDIR}; W=${W:A}; mkdir -p $W
H=${0:A:h}; R=${H:h:h:h}; C=$R/build/core/sr_compare; SIM=$R/build/core/sr_linear_sim; G=$R/core/tests/golden
AE="Adobe After Effects 2027"; AER="/Applications/$AE/aerender"; TIF="TIFF Sequence with Alpha"
STEADY=${STEADY:-1}
setups=("off::false" "on::true" "srgb:sRGB IEC61966-2.1:true")
looks=(ink:1:drafting_ink blue:2:blueprint torus:3:torus_orange)
phases=(build:30 hold:65 resolve:98 end:143)

for b in 8 16 32; do for s in $setups; do
  n=${s%%:*} rest=${s#*:}; ws=${rest%%:*} lin=${rest##*:}; P=$W/lin_b${b}_$n
  sed -e "s|__BPC__|$b|" -e "s|__WS__|$ws|" -e "s|__LIN__|$lin|" -e "s|__STEADY__|$STEADY|" \
      -e "s|__SRC__|$G/src_photo.png|" -e "s|__PROJ__|$P.aep|" -e "s|__LOG__|$P.log|" $H/linear.jsx.tmpl > $P.jsx
  rm -f $P.aep
  osascript -e "tell application \"$AE\" to DoScriptFile \"$P.jsx\"" >/dev/null
  [[ -f $P.aep ]] || { echo "could not build ${P:t}.aep: $(cat $P.log 2>/dev/null)"; exit 1; }
  echo "${P:t}: $(cat $P.log)"
done; done

png() { local p=${1:r}.png; [[ -f $p ]] || sips -s format png "$1" --out "$p" >/dev/null; echo $p; }
fails=0
for b in 8 16 32; do for s in $setups; do
  n=${s%%:*}; P=lin_b${b}_$n; O=$W/r/$P; mkdir -p $O
  for l in $looks; do for ph in $phases; do
    look=${l%%:*} f=${ph#*:} name=${ph%%:*}
    out=$O/${look}_${name}_$(printf %05d $f).tif
    [[ -f $out ]] || "$AER" -project $W/$P.aep -comp look_$look -s $f -e $f -OMtemplate "$TIF" \
      -output "$O/${look}_${name}_[#####].tif" > $O/log_${look}_$f.txt 2>&1
    [[ -f $out ]] || { echo "$P $look $name MISSING"; fails=$((fails+1)); continue; }
    a=$(png $out); ok=1
    if [[ $n == on ]]; then
      # Linear 8-bit codes: compared in their own terms (the golden encoded
      # the same way), with the display-terms figure for information; one
      # code in the darks spans many display levels.
      res=$($C $a $G/cpu_${look}_${name}.png --linear-b 2.4)
      disp=$($C $a $G/cpu_${look}_${name}.png --linear-a 2.4)
      blur=${${res#*4x4-mean }%% *}
      (( blur <= 1.0 )) || ok=0
      line="b$b $n $look $name vs cpu_ (linear codes): $res | display terms: 4x4-mean ${${disp#*4x4-mean }%% *}"
    else
      # Display-referred: within 1/255 (sRGB + Linearize: AE converts the
      # frame back to display; 8 bpc rounds through linear, 4x4 mean <= 1).
      res=$($C $a $G/cpu_${look}_${name}.png)
      blur=${${res#*4x4-mean }%% *}; mx=${${res##*max }%% *}
      if [[ $n == off ]]; then (( mx <= 1 )) || ok=0; else (( blur <= 1.0 )) || ok=0; fi
      line="b$b $n $look $name vs cpu_: $res"
    fi
    if [[ $n == on && $b != 32 ]]; then
      $SIM $G/src_photo.png $f $b 2.4 $O/sim_${look}_${name}.png --set look=${${l#*:}#*:}
      sres=$($C $a $O/sim_${look}_${name}.png); smx=${${sres##*max }%% *}; smean=${${sres#mean }%% *}
      line="$line | vs sr_linear_sim: mean $smean max $smx"
      (( smean <= 0.25 )) || ok=0
    fi
    (( ok )) && echo "PASS $line" || { echo "FAIL $line"; fails=$((fails+1)); }
  done; done
done; done
echo "== $fails failed"
(( fails == 0 ))
