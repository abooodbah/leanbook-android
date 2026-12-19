#!/usr/bin/env bash
# Measures LeanBook and LeanDoc for Android 0.4.0 on a running emulator and
# prints a Markdown table (docs/SPEC.md section 7).
#
#   scripts/measure.sh measure/
#
# The folder holds empty.apk (the baseline module: one empty activity),
# leanbook.apk and leanbook-tests.apk, leandoc.apk and leandoc-tests.apk.
# The test APKs serve the files as content:// URIs, as a file manager does.
# The empty app's start time is subtracted, because on an emulator without a
# GPU even an empty app takes over a second. The two apps take turns, and
# their order flips every round, so neither is always timed after the
# other. Every number comes from am start -W, the "Fully drawn" line each
# app logs through reportFullyDrawn(), dumpsys meminfo and dumpsys gfxinfo,
# on the emulator, not a phone.
set -euo pipefail

DIR=${1:?usage: scripts/measure.sh FOLDER}
ROUNDS=${ROUNDS:-6}
STARTS_PER_ROUND=${STARTS_PER_ROUND:-3}
EMPTY_PKG=io.github.abooodbah.leanbook.baseline
LABELS=(leanbook leandoc)

declare -A TAG=([leanbook]=LeanBookTiming [leandoc]=LeanDocTiming)
declare -A PKG=(
  [leanbook]=io.github.abooodbah.leanbook
  [leandoc]=io.github.abooodbah.leandoc
)
# A small file, the biggest file, and a long file to scroll, per app.
declare -A SMALL=(
  [leanbook]="content://io.github.abooodbah.leanbook.books/file/small.epub application/epub+zip"
  [leandoc]="content://io.github.abooodbah.leandoc.fixtures/features/styles.docx application/vnd.openxmlformats-officedocument.wordprocessingml.document"
)
declare -A BIG=(
  [leanbook]="content://io.github.abooodbah.leanbook.books/file/image-heavy.epub application/epub+zip"
  [leandoc]="content://io.github.abooodbah.leandoc.fixtures/large-photos.docx application/vnd.openxmlformats-officedocument.wordprocessingml.document"
)
declare -A LONG=(
  [leanbook]="content://io.github.abooodbah.leanbook.books/file/thousand-pages.epub application/epub+zip"
  [leandoc]="content://io.github.abooodbah.leandoc.fixtures/features/long-300-pages.docx application/vnd.openxmlformats-officedocument.wordprocessingml.document"
)

log() { echo "[measure] $*" >&2; }

# The apps in the order they are timed in round $1: as listed in odd rounds,
# reversed in even rounds.
order() {
  if (( $1 % 2 )); then printf '%s\n' "${LABELS[@]}"; else printf '%s\n' "${LABELS[@]}" | tac; fi
}

# Opens "URI TYPE" in app $1 from a cold start; prints am start's output.
open_file() {
  local label=$1 uri type
  read -r uri type <<<"$2"
  adb shell am force-stop "${PKG[$label]}"
  adb logcat -c
  adb shell am start-activity -W -n "${PKG[$label]}/.MainActivity" -a android.intent.action.VIEW \
    -d "$uri" -t "$type" --grant-read-uri-permission | tr -d '\r'
}

# Milliseconds from "+1s234ms" or "+987ms".
to_ms() {
  sed -E 's/^\+//; s/^([0-9]+)s([0-9]+)ms$/\1 \2/; s/^([0-9]+)ms$/0 \1/' <<<"$1" |
    awk '{ print $1 * 1000 + $2 }'
}

# Waits for app $1's reportFullyDrawn() and prints its time, or NA.
fully_drawn() {
  local label=$1 limit=$2 line
  for _ in $(seq 1 $((limit * 10))); do
    line=$(adb logcat -d | grep -o "Fully drawn ${PKG[$label]}/\.MainActivity: +[0-9a-z]*" | head -n 1 || true)
    if [ -n "$line" ]; then
      to_ms "${line##*: }"
      return
    fi
    sleep 0.1
  done
  echo NA
}

numbers() { grep -E '^[0-9]+$' | sort -n || true; }

median() {
  local values
  values=$(numbers)
  if [ -z "$values" ]; then echo NA; return; fi
  awk '{ v[NR] = $1 } END { if (NR % 2) print v[(NR + 1) / 2]; else print int((v[NR / 2] + v[NR / 2 + 1]) / 2) }' <<<"$values"
}

# "LOW to HIGH" of the numbers on standard input, or NA.
range() {
  local values
  values=$(numbers)
  if [ -z "$values" ]; then echo NA; return; fi
  echo "$(head -n 1 <<<"$values") to $(tail -n 1 <<<"$values")"
}

minus() {
  if [[ "$1" =~ ^[0-9]+$ && "$2" =~ ^[0-9]+$ ]]; then echo $(($1 - $2)); else echo NA; fi
}

plus() {
  if [[ "$1" =~ ^[0-9]+$ && "$2" =~ ^[0-9]+$ ]]; then echo $(($1 + $2)); else echo NA; fi
}

# Each value on standard input minus $1, one per line.
each_minus() {
  local value
  while read -r value; do minus "$value" "$1"; done
}

pss_of() {
  adb shell dumpsys meminfo "$1" | tr -d '\r' |
    awk '/TOTAL PSS:/ { print $3; exit } /^ *TOTAL +[0-9]/ { print $2; exit }'
}

renderer_pss() {
  # WebView renderers are isolated processes; their PSS is read from the
  # system-wide "Total PSS by process" list.
  adb shell dumpsys meminfo | tr -d '\r' | awk '
    /Total PSS by process:/ { inside = 1; next }
    inside && /^ *$/ { inside = 0 }
    inside && /sandboxed_process/ { value = $1; gsub(/[,K:]/, "", value); total += value }
    END { print total + 0 }'
}

for label in "${LABELS[@]}"; do
  adb install -r -d "$DIR/$label.apk" >/dev/null
  adb install -r -d "$DIR/$label-tests.apk" >/dev/null
done

# The empty app first, on the same emulator.
adb install -r -d "$DIR/empty.apk" >/dev/null
values=""
for _ in $(seq 0 $((ROUNDS * STARTS_PER_ROUND))); do
  adb shell am force-stop "$EMPTY_PKG"
  total=$(adb shell am start-activity -W -n "$EMPTY_PKG/.EmptyActivity" | tr -d '\r' | sed -n 's/^TotalTime: *//p')
  values+="${total:-NA}"$'\n'
done
# The first start after install is a warm-up and is left out.
EMPTY=$(tail -n +2 <<<"$values" | median)
log "empty app: first frame $EMPTY ms"

# Each phase the app logged in this start, as "name ms" lines: the time
# after the activity was created, from the app's own timing log.
phases() {
  adb logcat -d -s "${TAG[$1]}:I" | tr -d '\r' | sed -n -E 's/.*phase (.+) ([0-9]+) ms$/\1|\2/p'
}

# The app's frames of this start that took 100 ms or more, from dumpsys
# gfxinfo framestats, split into the steps Android times: input and
# animation, layout, recording the drawing, syncing it to the render thread
# (where WebView hands over its frame), and the GPU.
long_frames() {
  adb shell dumpsys gfxinfo "${PKG[$1]}" framestats | tr -d '\r' | python3 -c '
import sys
header = None
for line in sys.stdin:
    cells = line.strip().rstrip(",").split(",")
    if cells[0] == "Flags":
        header = cells
        continue
    if not header or len(cells) != len(header) or cells[0] != "0":
        continue
    t = dict(zip(header, (int(c) for c in cells)))
    total = (t["FrameCompleted"] - t["IntendedVsync"]) / 1e6
    if total < 100:
        continue
    steps = [("input and animation", "IntendedVsync", "PerformTraversalsStart"),
             ("layout", "PerformTraversalsStart", "DrawStart"),
             ("record", "DrawStart", "SyncQueued"),
             ("sync", "SyncStart", "IssueDrawCommandsStart"),
             ("GPU", "IssueDrawCommandsStart", "FrameCompleted")]
    parts = ", ".join("%s %d" % (name, round((t[b] - t[a]) / 1e6)) for name, a, b in steps)
    print("frame %d ms: %s" % (round(total), parts))
' || true
}

# Cold starts with the small file.
declare -A FIRST=() DRAWN=() PHASE=()
PHASE_NAMES=("webview created" "book opened" "document sent" "page loaded" "reader ready" "rendered" "drawn")
for round in $(seq 1 "$ROUNDS"); do
  mapfile -t ordered < <(order "$round")
  for label in "${ordered[@]}"; do
    open_file "$label" "${SMALL[$label]}" >/dev/null # Warm-up.
    fully_drawn "$label" 20 >/dev/null
    for _ in $(seq 1 "$STARTS_PER_ROUND"); do
      total=$(open_file "$label" "${SMALL[$label]}" | sed -n 's/^TotalTime: *//p')
      drawn=$(fully_drawn "$label" 20)
      log "round $round $label: first frame ${total:-NA} ms, drawn $drawn ms"
      FIRST[$label]+="${total:-NA}"$'\n'
      DRAWN[$label]+="$drawn"$'\n'
      if [ "$round" = "$ROUNDS" ]; then
        adb logcat -d -s "${TAG[$label]}:I" | tr -d '\r' | sed -n -E 's/.*: (phase|action|rendered) /\1 /p' | sed "s/^/[measure] $label: /" >&2
        long_frames "$label" | sed "s/^/[measure] $label: /" >&2
      fi
      while IFS='|' read -r name ms; do
        [ -n "$name" ] && PHASE["$label|$name"]+="$ms"$'\n'
      done < <(phases "$label")
    done
  done
done

# LeanBook with a small book that opens on text, without a picture, to
# tell the reader's own start from the time a picture takes.
TEXT_BOOK="content://io.github.abooodbah.leanbook.books/file/epub2-ncx.epub application/epub+zip"
TEXT_DRAWN=""
open_file leanbook "$TEXT_BOOK" >/dev/null # Warm-up.
fully_drawn leanbook 20 >/dev/null
for _ in $(seq 1 "$ROUNDS"); do
  open_file leanbook "$TEXT_BOOK" >/dev/null
  drawn=$(fully_drawn leanbook 20)
  log "leanbook text book: drawn $drawn ms"
  TEXT_DRAWN+="$drawn"$'\n'
done

# Memory after opening the biggest file, app and WebView renderer together.
declare -A MEMORY=() BIG_DRAWN=()
for round in 1 2; do
  mapfile -t ordered < <(order "$round")
  for label in "${ordered[@]}"; do
    open_file "$label" "${BIG[$label]}" >/dev/null
    drawn=$(fully_drawn "$label" 120)
    sleep 8
    app=$(pss_of "${PKG[$label]}")
    renderer=$(renderer_pss)
    total=$(plus "${app:-NA}" "$renderer")
    log "round $round $label big file: drawn $drawn ms, app ${app:-NA} KB, renderer $renderer KB"
    MEMORY[$label]+="$total"$'\n'
    BIG_DRAWN[$label]+="$drawn"$'\n'
  done
done

# Scrolling: ten swipes through the long file, as a reader would.
declare -A FRAMES=() JANK=() P90=()
for label in "${LABELS[@]}"; do
  open_file "$label" "${LONG[$label]}" >/dev/null
  fully_drawn "$label" 90 >/dev/null
  sleep 5
  focus=$(adb shell dumpsys window | tr -d '\r' | grep -m 1 'mCurrentFocus=' || true)
  if ! grep -q "${PKG[$label]}" <<<"$focus"; then
    log "$label scrolling not measured, another window has focus: $focus"
    FRAMES[$label]="not measured"; JANK[$label]="not measured"; P90[$label]=NA
    continue
  fi
  adb shell dumpsys gfxinfo "${PKG[$label]}" reset >/dev/null
  for _ in $(seq 1 10); do
    adb shell input swipe 540 1800 540 600 250
    sleep 0.5
  done
  gfx=$(adb shell dumpsys gfxinfo "${PKG[$label]}" | tr -d '\r')
  FRAMES[$label]=$(sed -n 's/^Total frames rendered: *//p' <<<"$gfx" | head -n 1)
  JANK[$label]=$(sed -n 's/^Janky frames: *//p' <<<"$gfx" | head -n 1)
  P90[$label]=$(sed -n 's/^90th percentile: *//p' <<<"$gfx" | head -n 1)
  log "$label scrolling: frames ${FRAMES[$label]:-NA}, janky ${JANK[$label]:-NA}, p90 ${P90[$label]:-NA}"
done

cell() { echo "$(median <<<"$1") ($(range <<<"$1"))"; }

echo "All numbers are from an API 34 emulator in CI, not a phone. Times are medians in ms, with the range in brackets,"
echo "of $((ROUNDS * STARTS_PER_ROUND)) cold starts per app in $ROUNDS rounds whose order flips each round."
echo "The empty app's median first frame, $EMPTY ms, is taken off the start times."
echo
echo "| | LeanBook | LeanDoc for Android 0.4.0 |"
echo "| --- | --- | --- |"
echo "| File | small.epub (generated) | features/styles.docx (its test file) |"
echo "| First frame | $(cell "$(each_minus "$EMPTY" <<<"${FIRST[leanbook]}")") | $(cell "$(each_minus "$EMPTY" <<<"${FIRST[leandoc]}")") |"
echo "| Drawn (reportFullyDrawn) | $(cell "$(each_minus "$EMPTY" <<<"${DRAWN[leanbook]}")") | $(cell "$(each_minus "$EMPTY" <<<"${DRAWN[leandoc]}")") |"
echo "| Every drawn time, sorted | $(each_minus "$EMPTY" <<<"${DRAWN[leanbook]}" | numbers | paste -sd ' ') | $(each_minus "$EMPTY" <<<"${DRAWN[leandoc]}" | numbers | paste -sd ' ') |"
echo "| Drawn, epub2-ncx.epub (opens on text, no pictures; LeanBook only, $ROUNDS starts) | $(cell "$(each_minus "$EMPTY" <<<"$TEXT_DRAWN")") | |"
echo "| Biggest file | image-heavy.epub (generated) | large-photos.docx (made by its test provider) |"
echo "| Drawn, biggest file | $(cell "${BIG_DRAWN[leanbook]}") | $(cell "${BIG_DRAWN[leandoc]}") |"
echo "| PSS with the biggest file, app and renderer (KB) | $(cell "${MEMORY[leanbook]}") | $(cell "${MEMORY[leandoc]}") |"
echo "| Long file scrolled | thousand-pages.epub | features/long-300-pages.docx |"
echo "| Frames, janky frames, 90th percentile | ${FRAMES[leanbook]:-NA}, ${JANK[leanbook]:-NA}, ${P90[leanbook]:-NA} | ${FRAMES[leandoc]:-NA}, ${JANK[leandoc]:-NA}, ${P90[leandoc]:-NA} |"
echo
echo "Where the start goes: the phases each app logs, in ms after the activity was created, medians with the range."
echo "LeanBook logs \"book opened\" when the core has the book; LeanDoc logs \"document sent\" when the page has the document. NA: the app logs no such phase."
echo
echo "| Phase | LeanBook | LeanDoc for Android 0.4.0 |"
echo "| --- | --- | --- |"
for name in "${PHASE_NAMES[@]}"; do
  echo "| $name | $(cell "${PHASE[leanbook|$name]:-}") | $(cell "${PHASE[leandoc|$name]:-}") |"
done
