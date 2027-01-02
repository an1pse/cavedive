# cavedive

A first-person mining game in a dark voxel cave, written in [Blood](https://github.com/anomalyco/blood) and drawn with Metal through SDL3. You are a prisoner with a quota: 500 agate, dug from the cave and turned in to the machine. It pays a wage for each, to spend on better gear. You see only by the light you bring, so don't get caught in the dark without any. Every new game is a new cave.

<div align="center">
    <img src="assets/gamescreenshot.png" alt="Gameplay of cavedive" />
</div>

## Build and run

You need macOS 15 or later on Apple silicon, Blood 0.0.26, Clang 16 or later, and CMake 3.16 or later. SDL3 is in the repository, and CMake builds it once, which takes minutes.

```console
tools/bundle.sh
open build/cavedive.app
```

The game is developed and tested on an Apple M2. There is no build for other platforms.

## Controls

| Input | Action |
| --- | --- |
| W, A, S, D | Move |
| Mouse | Look around |
| Space | Jump, or jump off a ladder |
| Hold left Shift | Crouch: slower and quieter. The settings can make it a toggle. |
| Hold left click | Dig the block under the crosshair |
| Right click | Place the lamp, ladder or beacon in your hand, or swing the blade |
| 1, 2, 3, 4 | Take the tool, a lamp, a ladder, or a beacon in hand |
| Mouse wheel | Switch to the next item |
| E | Use the machine |
| Escape | Pause, or close a screen |

In menus, point and click, or move with W and S or the arrow keys and select with Enter or Space. **New game** asks you to select it again. The game also pauses when you switch to another window.

The pause menu's **Settings** hold the sound volume, whether crouching is held or toggled, and the field of view (vertical, 40 to 90 degrees). Drag a slider, or move it with A and D or the left and right arrows.

## How to play

### Digging and turning in

A ring around the crosshair fills as you dig. If you let go or look away, the dig starts over. A red crosshair means that you need a better tool, your pack is full, a specter is near, the drill has overheated, or the block can't be dug.

You start with a drill, a small tool that cuts with a beam and digs only soft rock. The machine sells a better drill and a best drill for harder rock. Agate needs the same tool as the rock around it, and its rim shows which rock that is.

The machine states your sentence the first time you use it. Turn in your agate there: each one counts toward the quota and pays 10CR. The machine's screen shows how much of the sentence you have served. It sells bigger packs, a lantern, lamps, ladders and beacons.

From a tenth of the sentence on, something goes wrong, and it gets worse until nine tenths. Violet rises up the machine's green screen, its lines slip, its hum sinks, and the ceiling lights falter. The machine says that all systems are in order. A row also appears that it can't see, and it refuses to sell what is on it.

The load that completes the quota is different: bring it into the machine's room and the room closes around you, and what you do there decides how the sentence ends. There are two ends, and one of them is easy to miss. Either ends the game and deletes its save, after a page that asks you to confirm.

Its two monitors watch you. They follow the row you are on, narrow when it refuses you, and widen when you turn in agate.

### Light

- **Lamp.** You start with one in hand. It lights your way and burns no fuel, but you can't dig rock while you hold it. Place it, dig in its light, then dig the lamp to pick it up again. If you have no lamp and can't afford one, the machine gives you one.
- **Lantern.** You wear it, so it shines whatever you hold. It holds five minutes of fuel. It burns none in the machine room, or near a placed lamp, and using the machine refills it.
- **Darkness.** Away from the machine room and placed lamps, the DARK meter drains when you have neither a lamp in hand nor a burning lantern. It lasts 30 seconds. Only the machine room, or the light of the machine or a placed lamp, refills it. The meter is the word itself: its letters go out from the K to the D, and the whole word pulses when only the D is left.

When the meter is empty, you wake up at the machine, which keeps a tenth of your credits. What you have turned in still counts, and you keep your gear, lamps, ladders, and beacons, those in stock and those placed. What you carried stays in a cache where you fell. Dig the cache to get it back.

### Specters

A few specters are always in the dark tunnels around you: four at first, and up to twelve as you serve your sentence. When you leave them behind, others come near you, out of your sight. They also come to hear farther, run faster and search longer. They are blind and hunt by sound: walking is heard nearby, and jumping farther. The drill's beam is silent. Crouched steps and jumps aren't heard, unless you come down more than 3 blocks, but one right beside you notices you anyway. A hit takes a quarter of the DARK meter, one letter, which then doesn't refill for 3 seconds. No block can be dug close to one. Light burns them, and the machine room destroys them, but they come back. Some gather around a cache that you left behind, more the further you are in your sentence.

- **Drill.** Hold left click for a second and a half on a specter within 3 blocks. One that hasn't noticed you won't, unless it hears you or comes right beside you. One that hunts you is slowed, but keeps coming. The beam is silent, but the dying specter's cry calls the others nearby. A specter killed this way comes back.
- **Overheating.** Kills less than 20 seconds apart are a streak. The drill overheats after one, the better drill after two, and the best drill after three. For 20 seconds it neither digs nor kills, while its emitter glows and cools. A newly bought drill comes cool.
- **Severance Blade.** For sale only once the last load is in your pack. Right click a specter within 3 blocks to cut it down. It calls no others and never overheats. What it kills doesn't come back.

### Ladders

A ladder reaches up to 8 blocks, and where you look decides its form:

- Look at a wall to place a ladder up it.
- Look steeply down at an edge to hang a ladder down the drop.
- Stand at an edge and look ahead to build a bridge across the gap.

A red crosshair means that no form fits there. To climb, walk into the ladder and hold W, or hold S to climb down. To climb down from a ledge, back over the edge with S. If you walk over it with W, you fall. Dig any part of a ladder to get all of it back.

### Compass and beacons

A strip along the top of the screen shows where you face. A square marks the machine, and a diamond marks each beacon, in the beacon's colour. A target more than 84 degrees to the side sits pinned at the end of the strip, with an arrow to turn toward. A small arrow above or below a marker means that the target is more than 3 blocks above or below you.

The machine sells beacons for 50CR. You can place up to six, and each takes the first free colour of magenta, cyan, yellow, violet, white and coral. A beacon lights nothing, but the compass points to it from anywhere. Dig a beacon to get it back.

## Saves

The game saves when you close the machine's screen and when you quit. There is one save, `save.bin`, which is in `~/Library/Application Support/an1pse/cavedive-blood/`. The game's earlier version in C kept its save in `an1pse/cavedive/`; copy its `save.bin` over to go on with it.

To start over, press Escape and choose **New game** twice (a double-click counts once). This deletes the save, but keeps your settings, which are in `settings.txt` beside it. If the game can't read a save, it renames the file to `save.bad` and starts a new game.

## Development

Run the tests, once `tools/bundle.sh` has built SDL3:

```console
blood test --release
```

Set `CAVEDIVE_DEBUG=1` to fly with F (Space goes up, Left Ctrl goes down) and to place stone with middle click. With it, K also puts a calm specter 12 steps away (not one of the cave's own, and not saved), C gives 5000CR, and T goes on through the story: 50 agate more turned in each time up to 450, the last load in the pack (in the machine room, that seals it), the hunt with the blade, its 10th, 19th and 20th kill (after the 19th one specter is left, and the compass shows where), and back to the start. What C and T give is saved, so use a scratch save. `CAVEDIVE_MUTE=1` starts without sound. `CAVEDIVE_SHOT=out.ppm` renders a repeatable screenshot and exits. The comment at the top of [`src/capture.blood`](src/capture.blood) lists the other variables for screenshots, and [CLAUDE.md](CLAUDE.md) has the rules for changing the code.
