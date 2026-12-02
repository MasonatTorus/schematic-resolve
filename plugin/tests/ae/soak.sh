#!/bin/zsh
# Soak test (spec, soak test), macOS, After Effects 2027:
#   plugin/tests/ae/soak.sh WORKDIR MOVIE
# Builds a 10-minute 3840x2160 24 fps comp of MOVIE (looped, scaled to fill)
# with Schematic Resolve applied, Steady Motion on and Cell Size, Contrast,
# Density, Build Progress and Resolve Progress keyframed (soak.jsx.tmpl), then
# renders it PASSES times through aerender, one pass after another, until all
# passes are done or BUDGET_MIN minutes have gone by (no pass is started that
# would end far past the budget).
#
# Per pass it records: completed or not, wall time, peak and end-of-pass
# memory of aerender and of aerendercore (the headless After Effects that
# aerender drives and that does the rendering; resident size sampled every
# 5 s, physical footprint every 30 s), errors in the aerender log, and a hash
# over the decoded pixels of every frame (ffmpeg md5 per frame; file bytes
# differ run to run by embedded timestamps). Frames are written as Photoshop
# files (lossless, RLE) and deleted as soon as they are hashed, so a pass
# never holds more than a few hundred MB on disk.
#
# aerender exits 0 even when aerendercore crashes, so a pass is complete only
# with every frame hashed; a crash report for aerendercore written during the
# pass and any system sleep during it (pmset log) are recorded too.
#
# Each pass renders its own copy of the project with a different Paper Colour,
# which the render ignores unless Look is Custom, so After Effects' disk
# cache cannot hand back frames from an earlier pass; identical hashes show
# the output did not change.
#
# The projects are built with a hidden, windowless After Effects (-noui),
# started here and quit again unless one is already running. Scripts need
# "Allow Scripts to Write Files and Access Network" on (the build logs).
# Env: PASSES (12), BUDGET_MIN (120), SECS (600), MFR_CPU (75: -mfr ON with
# this max CPU percent), HANG_SECS (600: no new frame for this long = hang).
set -u
W=${1:?usage: soak.sh WORKDIR MOVIE}; MOVIE=${2:?usage: soak.sh WORKDIR MOVIE}
W=${W:A}; MOVIE=${MOVIE:A}; mkdir -p $W
H=${0:A:h}
PASSES=${PASSES:-12} BUDGET_MIN=${BUDGET_MIN:-120} SECS=${SECS:-600} MFR_CPU=${MFR_CPU:-75} HANG_SECS=${HANG_SECS:-600}
AEAPP="/Applications/Adobe After Effects 2027/Adobe After Effects 2027.app"
AER="/Applications/Adobe After Effects 2027/aerender"
AEID=com.adobe.AfterEffects.application
FRAMES=$(( SECS * 24 ))
log() { print -r -- "$(date '+%H:%M:%S') $*" | tee -a $W/soak.log; }

free_gb() { df -g $W | awk 'NR==2 {print $4}'; }
(( $(free_gb) >= 60 )) || { log "only $(free_gb) GB free on the work volume; need 60"; exit 1; }
log "start: $PASSES passes of $FRAMES frames, budget $BUDGET_MIN min, $(free_gb) GB free"

# --- build the projects in a hidden After Effects -------------------------
doscript() { osascript -e 'with timeout of 600 seconds' -e "tell application id \"$AEID\" to DoScriptFile \"$1\"" -e 'end timeout' 2>&1; }
launched=0
if ! pgrep -x "After Effects" >/dev/null; then
  open -g -j -n -a "$AEAPP" --args -noui; launched=1
  print 'var f = new File($.fileName + ".ok"); f.open("w"); f.write("ok"); f.close();' > $W/ping.jsx
  for i in {1..60}; do sleep 5; rm -f $W/ping.jsx.ok; doscript $W/ping.jsx >/dev/null; [[ -f $W/ping.jsx.ok ]] && break; done
  [[ -f $W/ping.jsx.ok ]] || { log "After Effects did not answer scripts"; exit 1; }
fi
for p in {1..$PASSES}; do
  P=$W/soak_$p
  [[ -f $P.aep ]] && continue
  sed -e "s|__SRC__|$MOVIE|" -e "s|__PROJ__|$P.aep|" -e "s|__LOG__|$P.build.txt|" \
      -e "s|__PAPER__|$(( 199 + p ))|" -e "s|__SECS__|$SECS|" $H/soak.jsx.tmpl > $P.jsx
  doscript $P.jsx >/dev/null
  [[ -f $P.aep ]] || { log "could not build ${P:t}.aep: $(cat $P.build.txt 2>/dev/null)"; exit 1; }
done
log "built: $(head -1 $W/soak_1.build.txt)"
(( launched )) && osascript -e "tell application id \"$AEID\" to quit" >/dev/null 2>&1

# --- render passes --------------------------------------------------------
T=$W/passes.tsv
print "pass\tcompleted\tframes\twall_s\taerender_peak_MB\taerender_end_MB\tcore_peak_rss_MB\tcore_end_rss_MB\tcore_peak_footprint_MB\tcore_end_footprint_MB\tlog_errors\tcrash_report\tsleeps\thash" > $T
mb() { print $(( ${1:-0} / 1024 )); }               # ps rss (KB) to MB
fp_mb() {                                          # top MEM column (e.g. 5321M, 6G) to MB
  local m=$(top -l 1 -pid $1 -stats mem 2>/dev/null | tail -1 | tr -d ' +-')
  case $m in *G) print $(( ${m%G} * 1024 ));; *M) print ${m%M};; *K) print $(( ${m%K} / 1024 ));; *) print 0;; esac
}
hash_ready() {   # hash and delete frames last written at least 8 s ago (all with "all")
  local now=$(date +%s) f files=()
  for f in $O/f_*.psd(N); do
    [[ $1 == all ]] || (( now - $(stat -f %m $f) >= 8 )) && files+=$f
    (( $#files >= 96 )) && break
  done
  (( $#files )) || return 0
  print -l $files | xargs -P 4 -I{} sh -c 'm=$(nice -n 10 ffmpeg -v error -i "$1" -f md5 - 2>&1); echo "$(basename "$1") $m"; rm -f "$1"' _ {} >> $O.md5
}
t_start=$(date +%s); last_wall=0
for p in {1..$PASSES}; do
  el=$(( $(date +%s) - t_start ))
  if (( p > 1 && el + last_wall * 9 / 10 > BUDGET_MIN * 60 )); then
    log "budget: $(( el / 60 )) min elapsed, a pass takes $(( last_wall / 60 )) min; stopping before pass $p"; break
  fi
  (( $(free_gb) >= 30 )) || { log "only $(free_gb) GB free; stopping before pass $p"; break; }
  O=$W/pass_$p; rm -rf $O $O.md5 $O.mem; mkdir -p $O; : > $O.md5
  log "pass $p start"
  t0=$(date +%s); touch $O.start
  "$AER" -project $W/soak_$p.aep -comp soak -mfr ON $MFR_CPU -OMtemplate Photoshop \
    -output "$O/f_[#####].psd" > $O.log 2>&1 &
  ap=$!
  cp=""; pk_a=0; pk_c=0; pk_f=0; end_a=0; end_c=0; end_f=0; tick=0; hung=0
  last_n=0; last_t=$t0
  while kill -0 $ap 2>/dev/null; do
    sleep 5; tick=$((tick + 1))
    [[ -n $cp ]] || { cp=$(pgrep -n -x aerendercore); [[ -n $cp ]] && renice 10 -p $cp >/dev/null 2>&1; }
    a=$(ps -o rss= -p $ap 2>/dev/null | tr -d ' '); [[ -n $a ]] && { end_a=$a; (( a > pk_a )) && pk_a=$a; }
    if [[ -n $cp ]]; then
      c=$(ps -o rss= -p $cp 2>/dev/null | tr -d ' ')
      [[ -n $c ]] && { end_c=$c; (( c > pk_c )) && pk_c=$c; }
      if (( tick % 6 == 0 )); then
        f=$(fp_mb $cp); (( f > 0 )) && { end_f=$f; (( f > pk_f )) && pk_f=$f; }
        print "$(( $(date +%s) - t0 )) $(mb $c) $f" >> $O.mem
      fi
    fi
    hash_ready some
    n=$(( $(wc -l < $O.md5 2>/dev/null || print 0) + $(print -l $O/f_*.psd(N) | grep -c .) ))
    if (( n > last_n )); then last_n=$n; last_t=$(date +%s)
    elif (( $(date +%s) - last_t > HANG_SECS )); then
      log "pass $p: no new frame for $HANG_SECS s at $n frames: hang, killing"
      hung=1; kill $ap; [[ -n $cp ]] && kill $cp; sleep 5; [[ -n $cp ]] && kill -9 $cp 2>/dev/null; break
    fi
  done
  wait $ap; rc=$?
  wall=$(( $(date +%s) - t0 )); last_wall=$wall
  hash_ready all; while [[ -n $(print -l $O/f_*.psd(N)) ]]; do hash_ready all; done
  nf=$(grep -c "MD5=" $O.md5 2>/dev/null || print 0)
  bad=$(grep -v "MD5=" $O.md5 2>/dev/null | wc -l | tr -d ' ')
  errs=$(grep -i -c -E "error|crash|exception|fail" $O.log)
  hash=$(sort $O.md5 2>/dev/null | shasum -a 256 | cut -c1-16)
  crash=$(find ~/Library/Logs/DiagnosticReports -name 'aerendercore-*.ips' -newer $O.start 2>/dev/null | head -1)
  crash=${crash:+${crash:t}}; crash=${crash:-none}
  sleeps=$(pmset -g log | awk -v a="$(date -r $t0 '+%Y-%m-%d %H:%M:%S')" -v b="$(date '+%Y-%m-%d %H:%M:%S')" \
    '($1" "$2) >= a && ($1" "$2) <= b && $4 == "Sleep"' | wc -l | tr -d ' ')
  done_ok=no; (( rc == 0 && !hung && nf == FRAMES && bad == 0 )) && [[ $crash == none ]] && done_ok=yes
  print "$p\t$done_ok\t$nf\t$wall\t$(mb $pk_a)\t$(mb $end_a)\t$(mb $pk_c)\t$(mb $end_c)\t$pk_f\t$end_f\t$errs\t$crash\t$sleeps\t$hash" >> $T
  log "pass $p: completed=$done_ok rc=$rc frames=$nf wall=${wall}s core peak $(mb $pk_c) MB end $(mb $end_c) MB footprint peak ${pk_f} MB end ${end_f} MB, log errors $errs, crash report $crash, sleeps $sleeps, hash $hash"
  rmdir $O 2>/dev/null; rm -f $O.start
  pgrep -x aerendercore >/dev/null && { log "aerendercore still running after pass $p"; }
done
log "done"
column -t -s $'\t' $T | tee -a $W/soak.log
