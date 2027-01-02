#!/usr/bin/env bash
# Renders the captures that a refactoring must not change. With a third argument, compares them with that folder's.
set -euo pipefail
game=$1/Contents/MacOS/cavedive out=$2 original=${3:-}
away="253,45.12,274,90,0" # a dark tunnel south of the room, open for 24 blocks ahead
mkdir -p "$out"
shot() { # name, then the variables to set
    local name=$1; shift
    env "$@" CAVEDIVE_SHOT="$out/$name.ppm" "$game" > /dev/null
}
shot start
shot away CAVEDIVE_CAMERA="$away"
shot dark CAVEDIVE_CAMERA="256,46.12,270,-90,0" CAVEDIVE_DARK=0.5 # looks back at the lit room: the effect needs something to work on
shot drill CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0
shot better_drill CAVEDIVE_HELD=tool CAVEDIVE_TOOL=1
shot best_drill CAVEDIVE_HELD=tool CAVEDIVE_TOOL=2
shot wall_close CAVEDIVE_CAMERA="262.2,46.5,252,0,0" CAVEDIVE_LANTERN=1 CAVEDIVE_HELD=tool CAVEDIVE_TOOL=2 # face to a wall: the held model stays whole
shot lamp CAVEDIVE_HELD=lamp
shot lantern CAVEDIVE_CAMERA="$away" CAVEDIVE_HELD=tool CAVEDIVE_LANTERN=1
shot machine CAVEDIVE_MENU=machine
shot pause CAVEDIVE_MENU=pause
shot settings CAVEDIVE_MENU=settings
shot sentence CAVEDIVE_MENU=sentence
shot machine_served CAVEDIVE_MENU=machine CAVEDIVE_TURNED_IN=185 CAVEDIVE_CARRIED=14 CAVEDIVE_CREDITS=230
shot machine_most CAVEDIVE_MENU=machine CAVEDIVE_TURNED_IN=499 CAVEDIVE_CARRIED=60 CAVEDIVE_CREDITS=9999999 CAVEDIVE_TOOL=2
shot machine_glitch CAVEDIVE_MENU=machine CAVEDIVE_TURNED_IN=250 CAVEDIVE_CARRIED=12 CAVEDIVE_TIME=7.11 # two letters of a line swapped
shot machine_orbs CAVEDIVE_MENU=machine CAVEDIVE_TURNED_IN=450 CAVEDIVE_TIME=3.8 # the specters' orbs in the eyes
shot machine_no_line CAVEDIVE_MENU=machine CAVEDIVE_TURNED_IN=300 CAVEDIVE_PRESS=7 # the blade's row, which the machine can't see
shot machine_last CAVEDIVE_MENU=machine CAVEDIVE_STAGE=sealed CAVEDIVE_CREDITS=3200 # the last load is in the pack
shot machine_bought CAVEDIVE_MENU=machine CAVEDIVE_STAGE=sealed CAVEDIVE_CREDITS=3200 CAVEDIVE_PRESS=7 # the blade
shot machine_hunting CAVEDIVE_MENU=machine CAVEDIVE_STAGE=hunting CAVEDIVE_KILLS=12
shot complete CAVEDIVE_MENU=complete CAVEDIVE_STAGE=sealed
shot machine_refused CAVEDIVE_MENU=machine CAVEDIVE_PRESS=1 # the eyes narrow
shot machine_sold CAVEDIVE_MENU=machine CAVEDIVE_CARRIED=10 CAVEDIVE_PRESS=0 # they widen
shot pause_confirm CAVEDIVE_MENU=pause CAVEDIVE_PRESS=3
shot hud_full CAVEDIVE_CAMERA="$away" CAVEDIVE_LANTERN=1 CAVEDIVE_LADDERS=99 CAVEDIVE_BEACONS=99 CAVEDIVE_CARRIED=60
shot dark_most CAVEDIVE_CAMERA="$away" CAVEDIVE_DARK=0.9
shot dark_last CAVEDIVE_CAMERA="$away" CAVEDIVE_DARK=0.2
shot ladder_demo CAVEDIVE_LADDER_DEMO=1 CAVEDIVE_CAMERA="268,51.5,254.5,0,-28"
shot ladder_in_hand CAVEDIVE_LADDERS=1 CAVEDIVE_HELD=ladder
shot beacon_demo CAVEDIVE_BEACON_DEMO=1 CAVEDIVE_CAMERA="256,46.12,260,-90,-12"
shot beacon_in_hand CAVEDIVE_BEACONS=1 CAVEDIVE_HELD=beacon
shot objects_demo CAVEDIVE_OBJECT_DEMO=1 CAVEDIVE_CAMERA="256,46.1,259.5,-90,-25"
shot machine_close CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0 CAVEDIVE_CAMERA="256,46.6,255.6,-90,0"
# Close captures, one per model. The held ones look down a tunnel with the lantern lit, past the model.
tunnel="256,46.12,259,90,0"
shot room_light_close CAVEDIVE_CAMERA="260,46.12,262,-90,55" # a ceiling fixture, from below
shot room_light_dark CAVEDIVE_TURNED_IN=450 CAVEDIVE_CAMERA="256,46.12,266,-90,0" # the one beside the machine, on the right
shot drill_close CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0 CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
shot better_drill_close CAVEDIVE_HELD=tool CAVEDIVE_TOOL=1 CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
shot best_drill_close CAVEDIVE_HELD=tool CAVEDIVE_TOOL=2 CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
shot lamp_in_hand_close CAVEDIVE_HELD=lamp CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
shot ladder_in_hand_close CAVEDIVE_LADDERS=5 CAVEDIVE_HELD=ladder CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
shot beacon_in_hand_close CAVEDIVE_BEACONS=5 CAVEDIVE_HELD=beacon CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
# The placed objects, about 1.5 blocks away, with the drill in hand (the camera is to the right of each, so the drill doesn't hide it).
shot lamp_close CAVEDIVE_OBJECT_DEMO=1 CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0 CAVEDIVE_CAMERA="254.7,45.3,258.5,-90,-12"
shot cache_close CAVEDIVE_OBJECT_DEMO=1 CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0 CAVEDIVE_CAMERA="256.7,45.5,258.6,-90,-22"
shot beacon_close CAVEDIVE_OBJECT_DEMO=1 CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0 CAVEDIVE_DARK=0.9 CAVEDIVE_CAMERA="258.7,45.3,258.5,-90,-12"
shot machine_keys CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0 CAVEDIVE_CAMERA="256,46.6,257.6,-90,-20"
# A specter in the dark tunnel, held still: 3 blocks ahead by the lantern, and 10 blocks ahead in the dark, where only its
# mood must show. The tool is in hand, so that no lamp lights the tunnel.
look="253,45.12,274,90,-14"
shot specter_calm CAVEDIVE_HELD=tool CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="253,43.55,277,-90,calm"
shot specter_hunting CAVEDIVE_HELD=tool CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="253,43.55,277,-90,hunting"
shot specter_burning CAVEDIVE_HELD=tool CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="253,43.55,277,-90,burning"
shot specter_dying CAVEDIVE_HELD=tool CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="253,43.55,277,-90,dying"
shot specter_far CAVEDIVE_HELD=tool CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="253,43.55,284,-90,calm"
shot specter_far_hunting CAVEDIVE_HELD=tool CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="253,43.55,284,-90,hunting"
# The beam, on a wall 3 blocks ahead, in the dark, down the tunnel, and on a specter. Its colour is the same in every light.
shot beam CAVEDIVE_BEAM=1 CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0 CAVEDIVE_CAMERA="259.5,46.5,252,0,0"
shot beam_dark CAVEDIVE_BEAM=1 CAVEDIVE_HELD=tool CAVEDIVE_TOOL=2 CAVEDIVE_CAMERA="$away"
shot beam_close CAVEDIVE_BEAM=1 CAVEDIVE_HELD=tool CAVEDIVE_TOOL=1 CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
shot beam_specter CAVEDIVE_BEAM=1 CAVEDIVE_HELD=tool CAVEDIVE_TOOL=2 CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="253,43.55,277,-90,hunting"
# The overheated drill: its emitter glows, the more the hotter. The body looks as in best_drill_close.
shot drill_hot CAVEDIVE_HELD=tool CAVEDIVE_TOOL=2 CAVEDIVE_HOT=1 CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
shot drill_hot_half CAVEDIVE_HELD=tool CAVEDIVE_TOOL=2 CAVEDIVE_HOT=0.5 CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
# The Severance Blade in the left hand: at rest, close by the lantern, in a swing, and beside a held item.
shot blade CAVEDIVE_BLADE=1 CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0
shot blade_close CAVEDIVE_BLADE=1 CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0 CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
shot blade_swing CAVEDIVE_BLADE=contact CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0 CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
shot blade_windup CAVEDIVE_BLADE=windup CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0 CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
shot blade_through CAVEDIVE_BLADE=through CAVEDIVE_HELD=tool CAVEDIVE_TOOL=0 CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$tunnel"
shot specter_cut CAVEDIVE_BLADE=1 CAVEDIVE_HELD=tool CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="253,43.55,277,-90,cut"
shot blade_with_ladder CAVEDIVE_BLADE=1 CAVEDIVE_LADDERS=5 CAVEDIVE_HELD=ladder
shot blade_full_hud CAVEDIVE_BLADE=1 CAVEDIVE_LANTERN=1 CAVEDIVE_LADDERS=12 CAVEDIVE_BEACONS=12
# The seal across a tunnel's mouth: growing, whole, close, with the other mouths, and bursting.
mouth="257.5,46.12,256,0,-4"
shot seal_growing CAVEDIVE_STAGE=sealing CAVEDIVE_HELD=tool CAVEDIVE_CAMERA="$mouth"
shot seal CAVEDIVE_STAGE=sealed CAVEDIVE_HELD=tool CAVEDIVE_CAMERA="$mouth"
shot seal_close CAVEDIVE_STAGE=sealed CAVEDIVE_BLADE=1 CAVEDIVE_HELD=tool CAVEDIVE_CAMERA="261,46.12,256,0,0"
shot seal_room CAVEDIVE_STAGE=sealed CAVEDIVE_HELD=tool CAVEDIVE_CAMERA="251.5,47.5,251.5,45,-10"
shot seal_bursting CAVEDIVE_STAGE=bursting CAVEDIVE_HELD=tool CAVEDIVE_CAMERA="$mouth"
# The last specter: near by the lantern, from the side, in the dark, as she speaks, as the blade opens her, and as she goes.
her="253,43.55,277,-90"
shot last CAVEDIVE_STAGE=last CAVEDIVE_HELD=tool CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="$her,last"
shot last_side CAVEDIVE_STAGE=last CAVEDIVE_HELD=tool CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="253,43.55,277,-30,last"
shot last_far CAVEDIVE_STAGE=last CAVEDIVE_HELD=tool CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="253,43.55,284,-90,last"
shot last_speaks CAVEDIVE_STAGE=last CAVEDIVE_SPEECH=4 CAVEDIVE_HELD=tool CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="$her,last"
shot last_cut CAVEDIVE_BLADE=1 CAVEDIVE_HELD=tool CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="$her,last_cut"
shot last_freed CAVEDIVE_BLADE=1 CAVEDIVE_HELD=tool CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="$her,last_freed"
# The hunt: the nearest specters on the compass, and how many remain. Then the end of the sentence, as it goes.
shot hunt CAVEDIVE_STAGE=hunting CAVEDIVE_KILLS=7 CAVEDIVE_HELD=tool CAVEDIVE_LANTERN=1 CAVEDIVE_CAMERA="$look" CAVEDIVE_SPECTER="253,43.55,284,-90,calm"
for at in 1 2 2.7 4 7; do
    shot "ending_$at" CAVEDIVE_MENU=complete CAVEDIVE_STAGE=sealed CAVEDIVE_ENDING=$at
done
# The good one: the machine's page once she is freed, and the white.
shot ascension CAVEDIVE_MENU=machine CAVEDIVE_STAGE=freed
for at in 1.5 3 8; do
    shot "ascension_$at" CAVEDIVE_MENU=machine CAVEDIVE_STAGE=freed CAVEDIVE_ENDING=$at
done
[ -n "$original" ] || exit 0
for f in "$original"/*.ppm; do cmp "$f" "$out/$(basename "$f")"; done
echo "all captures identical"
