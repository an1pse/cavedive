# cavedive
A first-person mining game in a dark voxel cave, written in C and OpenGL. Dig up agate, sell it to the machine, and spend the credits on better gear or on a stake in the machine itself, until you own it. You see only by the light you bring, so don't get caught in the dark without any.

<div align="center">
    <img src="assets/cdgif.gif" />
</div>

### Requirements
- OpenGL 4.1 or later.
- CMake 3.16 or later.
- GCC, Clang or any compiler that supports C11.

### Warnings.
This program is developed and tested on an Apple M2 device. Other platforms are yet to be tested.

### Compiling

Make sure you have CMake installed in your system.

```console
$> cmake -S . -B build
$> cmake --build build
```

The build defaults to RelWithDebInfo. Run the app with `open build/cavedive.app`, or with
`./build/cavedive.app/Contents/MacOS/cavedive` to see its log in the terminal.

### Controls
- W: Move Forward.
- A: Move Left.
- S: Move Backward.
- D: Move Right.
- Space: Jump.

- Mouse Movement: Look Around.
- Hold Left Click: Dig the block under the crosshair (reach: 6 blocks). A ring around the crosshair fills as you dig. Letting go or looking away starts over. If the crosshair turns red, you need a better tool, your pack is full, or the block can't be dug at all. The shovel digs soft rock only; the machine sells drills. Agate needs the same tool as the rock around it, and its rim shows which rock that is.
- 1: Take your digging tool in hand.
- 2: Take a lamp in hand, if you have one.
- Mouse Wheel: Switch between the two. One swipe on a trackpad is one switch, but a second swipe made while the first still coasts doesn't switch. Switching stops the dig in progress.
- Right Click: With a lamp in hand, place it against the face under the crosshair. With the tool in hand, it does nothing. You start with one lamp, in hand; placing your last one puts the tool in your hand.
- With a lamp in hand you can dig nothing but placed lamps. Dig a placed lamp, with either item in hand, to pick it up again.
- E: Use the machine, when you look at it from within reach. E or Escape closes its screen.
- Escape: Pause (resume, save and quit, new game). The game also pauses when you switch to another window.

In the machine's screen and the pause screen, W/S or the arrow keys move and Enter or Space selects. At the machine you sell what you carry, buy better gear, a lantern and lamps to place, and buy a stake in the machine, which raises the price it pays. Using it also refills your lantern. If you have no lamp and can't afford one, it spares you a free lamp each time its screen opens. Own all of it and the machine is yours.

The window is resizable; use the green button or Ctrl+Cmd+F for fullscreen. The title bar shows the frame rate.

The lower right of the screen shows what you hold, as bright as the light where you stand. The bottom left shows your lantern's fuel, once you own one, how much you carry, and how many lamps you have to place.

### Saving
- The game saves when you close the machine's screen and when you quit, whether with "Save and quit", the window's close button or Cmd+Q. The next launch continues from there.
- There is one save: `save.bin` in `~/Library/Application Support/an1pse/cavedive/` on macOS.
- To start over, press Escape and choose "New game" twice. This deletes the save.
- If a save can't be read, the game renames it to `save.bad` (then `save.bad.2` and so on) in the same folder and starts a new game.

### Staying out of the dark
- You hold either a lamp or your tool. A lamp in your hand lights your way and burns no fuel, but you can't dig with it. Put it down and dig in its light, then pick it up and move on.
- The tool gives no light. Without a burning lantern, taking it in hand leaves you with only the light around you.
- The lantern, sold by the machine, is worn: it shines brighter, whatever you hold. It burns fuel, five minutes' worth. Close to the machine, or well inside the light of a lamp you placed, it burns none. Using the machine refills it.
- Away from the machine and your placed lamps, with the tool in hand and no burning lantern, the DARK meter drains. As it falls, the view turns grey, cold and dark from the edges inward. It lasts 30 seconds. A lamp in your hand or a burning lantern stops it where it is; only the light of the machine or a placed lamp refills it.
- When the meter is empty, you lose: you wake up at the machine with your lantern full, if you have one, and the machine keeps a quarter of your credits. Your stake, gear and lamps are safe.
- What you carried stays in a cache where you fell. Dig the cache to get it back.

### Debugging
- `CAVEDIVE_SHOT=out.ppm` renders 30 frames, saves the last one as a PPM image and exits.
- `CAVEDIVE_CAMERA="x,y,z,yaw,pitch"` overrides the spawn camera.
- `CAVEDIVE_DARK=<0..1>` starts a `CAVEDIVE_SHOT` capture with the tool in hand, no lantern and the dark meter at that value. At the start position the meter refills, so add a `CAVEDIVE_CAMERA` away from the machine, such as `"256,46.12,259,-90,0"`.
- `CAVEDIVE_HELD=tool|lamp`, `CAVEDIVE_TOOL=0|1|2` and `CAVEDIVE_LANTERN=1` start a `CAVEDIVE_SHOT` capture with that item in hand, that tool, and a full lantern. They combine with each other and with `CAVEDIVE_DARK`.
- `CAVEDIVE_MENU=machine|pause` starts a `CAVEDIVE_SHOT` capture with that screen open.
- Runs with `CAVEDIVE_SHOT` or `CAVEDIVE_CAMERA` never load or change the save.
- `CAVEDIVE_DEBUG=1` turns on the debug controls: F toggles flying (Space goes up, Left Ctrl goes down), and middle click places a stone block.

### Notes
- The cave is generated from a fixed seed and sealed on all sides by boundary rock. You start in a room with tunnels leading out.
