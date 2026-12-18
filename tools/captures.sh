#!/usr/bin/env bash
# Renders the captures that a refactoring must not change. With a third argument, compares them with that folder's.
set -euo pipefail
game=$1/Contents/MacOS/cavedive out=$2 original=${3:-}
away="256,46.12,259,-90,0" # outside claimed light, with the machine in view
mkdir -p "$out"
shot() { # name, then the variables to set
    local name=$1; shift
    env "$@" CAVEDIVE_SHOT="$out/$name.ppm" "$game" > /dev/null
}
shot start
shot away CAVEDIVE_CAMERA="$away"
shot dark CAVEDIVE_CAMERA="$away" CAVEDIVE_DARK=0.5
shot drill CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0
shot better_drill CAVEDIVE_HELD=tool CAVEDIVE_TOOL=1
shot best_drill CAVEDIVE_HELD=tool CAVEDIVE_TOOL=2
shot wall_close CAVEDIVE_CAMERA="262.2,46.5,252,0,0" CAVEDIVE_LANTERN=1 CAVEDIVE_HELD=tool CAVEDIVE_TOOL=2 # face to a wall: the held model stays whole
shot lamp CAVEDIVE_HELD=lamp
shot lantern CAVEDIVE_CAMERA="$away" CAVEDIVE_HELD=tool CAVEDIVE_LANTERN=1
shot machine CAVEDIVE_MENU=machine
shot pause CAVEDIVE_MENU=pause
shot ladder_demo CAVEDIVE_LADDER_DEMO=1 CAVEDIVE_CAMERA="268,51.5,254.5,0,-28"
shot ladder_in_hand CAVEDIVE_LADDERS=1 CAVEDIVE_HELD=ladder
shot beacon_demo CAVEDIVE_BEACON_DEMO=1 CAVEDIVE_CAMERA="256,46.12,260,-90,-12"
shot beacon_in_hand CAVEDIVE_BEACONS=1 CAVEDIVE_HELD=beacon
shot objects_demo CAVEDIVE_OBJECT_DEMO=1 CAVEDIVE_CAMERA="256,46.1,259.5,-90,-25"
shot machine_close CAVEDIVE_CAMERA="256,46.6,255.6,-90,0"
[ -n "$original" ] || exit 0
for f in "$original"/*.ppm; do cmp "$f" "$out/$(basename "$f")"; done
echo "all captures identical"
