#!/usr/bin/env bash
# The validation run before the Windows build (GitHub Actions runs it on Linux; it also runs locally).
# Fails on the first category with a problem, after reporting everything in that category.
#
# Usage: tools/ci_check.sh <JUCE 8.0.6 modules folder> [Eigen folder]
#   The Eigen folder defaults to NAM core's own submodule copy.
set -euo pipefail

JUCE="${1:?usage: tools/ci_check.sh <JUCE modules folder> [Eigen folder]}"
NAM=third_party/NeuralAmpModelerCore
EIGEN="${2:-$NAM/Dependencies/eigen}"

COMMON=(-std=c++20 -w -ISource -I"$JUCE" -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
        -DJUCE_USE_CURL=0 -DJUCE_WEB_BROWSER=0 -DJUCE_PLUGINHOST_VST3=1)
NAMFLAGS=(-I"$NAM" -I"$NAM/Dependencies" -I"$EIGEN" -I"$NAM/Dependencies/nlohmann"
          -DNAM_SAMPLE_FLOAT -DRIGBENCH_NAM_FAST_TANH=1)

# ---- 1. Every source file compiles (syntax only: no linking, no Windows) ---------------------------
echo "== 1. Syntax check against JUCE"
fail=0
for f in Source/*.cpp Source/Core/*.cpp Source/Nodes/*.cpp; do
    extra=()
    [[ "$f" == Source/NamProcessor.cpp ]] && extra=("${NAMFLAGS[@]}")
    if g++ "${COMMON[@]}" "${extra[@]}" -fsyntax-only "$f"; then
        echo "ok    $f"
    else
        echo "FAIL  $f"
        fail=1
    fi
done
[[ $fail -eq 0 ]] || { echo "Syntax check failed."; exit 1; }

# ---- 2. Graph harnesses: built, run, and their output compared with the known-good results ---------
echo "== 2. Graph harnesses"
work="$(mktemp -d)"
HFLAGS=("${COMMON[@]}" -O1 -DJUCE_STANDALONE_APPLICATION=0)
g++ "${HFLAGS[@]}" -c tools/juce_unity.cpp -o "$work/juce.o"
g++ "${HFLAGS[@]}" -c Source/Core/Graph.cpp -o "$work/graph.o"
g++ "${HFLAGS[@]}" -c tools/stub.cpp -o "$work/stub.o"
g++ "${HFLAGS[@]}" -c Source/Core/Library.cpp -o "$work/library.o"

expect() {   # expect <harness> <text that must appear in its output>...
    local name="$1"; shift
    g++ "${HFLAGS[@]}" "tools/$name.cpp" "$work/graph.o" "$work/library.o" "$work/juce.o" "$work/stub.o" -o "$work/$name" -lpthread -ldl
    local out; out="$("$work/$name")"
    for want in "$@"; do
        if ! grep -qF -- "$want" <<< "$out"; then
            echo "FAIL  $name: expected \"$want\" in:"; echo "$out"; exit 1
        fi
    done
    echo "ok    $name"
}

# Delay compensation: a 100-sample path and a 0-sample path line up, and sum to 2.0 (README section 25).
expect test "compensated latency 100" "out  nonzero at 100 = 2.000000" "out2 nonzero at 100 = 1.000000"
# Note path: notes and pitch bend reach an instrument once; CC 7 is not a note-path message.
expect t2 "pushed on=1 cc7=0 pb=1" "events 3 offs 1" "events after 2nd block 3"
# A node with no connections does not stop the graph from committing or running.
expect t3 "commit 1 ''" "ok"
# Scene files: a broken file is never written over; a valid one keeps its other fields; file references match as on Windows.
expect t4 "broken: written 0 unchanged 1 readable 0" "good: written 1 kept 1 added 1" "new: written 1 readable 1" "same: 1 0 1 0"
# Footswitch debounce (150 ms, per switch, safe across the counter wrap) and the event log (queued, flushed, old files removed).
expect t5 "debounce: 1 0 1 1 0" "wrap: 1 0 1" "log: before-flush 0 old-deleted 1 recent-kept 1" "log: lines 2 first 1 second 1 stamped 1"
# Tuner pitch detection (open strings, drop D, a sharp string; silence and noise have no pitch), the tuner smoothing
# (steady reading, octave jumps ignored, a new note taken after 3 readings) and the EQ glide (no click).
expect t6 "pitch: found 9 of 9, worst error under 1.5 cents 1" "notes: E2 A2 +12 G3 -30" "no pitch: silence 1 noise 1" \
          "smoother: wobble under half of raw 1, no octave jump 1, new note after 3 readings 1, clears after 9 quiet 1" \
          "eq glide: smooth 1 jump-would-click 1 settles 1 same-end 1" "eq off: skipped 1 untouched 1"
# Which connections a scene preset switches on (no dry leak from an amp added in parallel, no break from a pedal added
# in series), and the presets held in memory.
expect t7 "parallel: 1 1 1 0" "series: 1 1 1" "known: 1 1 0" "listed-off: 0 1" "two-new: 1 0" "cache: found 1 fields 1" \
          "cache: held 1 reread 1" "cache: own-write 1 deleted 1 by-slot-gone 1" "cache: scene preset 1 by-slot 1 missing 1"
# Crash record: a session with no "RigBench closed" line is found, also across two daily log files (README section 44).
expect t8 "scan: clean 1 crashed 0 empty 1 clean-then-crash 0 crash-then-clean 1" \
          "files: none 1 midnight-crash 0 midnight-clean 1 unclosed 0 closed 1"
# Invalid audio (NaN, inf, absurd levels) never latches an output: the faulty node is silenced and reset, the output
# limiter never sees it, and the guitar is back on the next block (README section 43).
expect t9 "nan: stuck 0 finite 1 faults 1 resets 1 resumed 1" "inf: stuck 0 finite 1 faults 1 resets 1 resumed 1" \
          "huge: stuck 0 finite 1 faults 1 resets 1 resumed 1" "output alone: trips 1 finite 1 stuck 0" \
          "guard: zero 0 1e4 0 over 1 -inf 1 nan 1 denormal 0 neg 0"
# Safe saving: a full disk (a 4 KB file-size limit) leaves the old file intact and reports failure; a damaged file
# falls back to its .bak, and a damaged file never replaces a good backup (README section 45).
expect t11 "full disk: first 1 returned 0 original-intact 1 temp-gone 1" "backup: saved 1 bak-is-previous 1" \
           "damaged: used-backup 1 entry 3" "after repair: bak-kept 1 used-backup 0 entry 4"
# The Stage tab without a screen: a touch acts only when it goes down and up on the same target (README section 53);
# the footswitch grid matches the mockup at 1600 x 1000, and part names lose their "<song> - " prefix (README section 54);
# the footswitch layout survives settings.json, and an old "slots" count still works (README section 55); guitar tags
# come from settings, match only at the end of a name, and an empty list draws and warns nothing (README section 56);
# a part change shows as loading until it arrives, then "not loaded" after 3 s for 5 s (README section 57).
expect t12 "touch: tap 4 shown 4 slide-off -1 shown-after-slide -1 back-on 105 slide-on -1 cancelled -1 down-after 0" \
          "grid: mockup 1 even 1 top 1 one-row 1 partial 1 over 8 shape 2x4 1x3 2x5" "names: 1 1 1 1 1 1 1" \
          "layout: round-trip 1 old-slots 1 none 1 bad 1 max 4x5 one-row 1,2,3,4,5" \
          "tags: match 1 strip 1 warn 'Guitar change: HB' same '' untagged '' off '' longest 1 none 1 saved-empty 1 round-trip 1 missing 1 colours 1"  \
          "pending: waits 1 arrives 1 times-out 1 1 once 1 shown-5s 1 1 late 1 replaced 1 nothing 1 wrap 1"
# MIDI made by a plugin (Jam Origin MIDI Guitar) reaches the instrument it feeds, once, with its channel and timing,
# and not through a connection that is off or from a node that is off. Held-note tracking releases exactly the
# notes still sounding (no stuck notes, README section 51).
expect t13 "connected: notes 1 channel 4 position 10" "edge off: notes 0" "source off: notes 0" \
          "held: before 2 offs 2 right 1 pedal-ups 2 all-off 2 after 0 any 0" "panic: all-off channels 16" "cc123 clears: 1"

# ---- 3. The generated song library is consistent ------------------------------------------------------
echo "== 3. Library generator and validator"
python3 -I tools/gen_poppunk_library.py
python3 -I tools/validate_library.py /tmp/popunk/RigBench   # captures and IRs are not in the repo, so they list as missing

echo "All checks passed."
