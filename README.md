# cavedive
Simple Voxel Engine written in C/OpenGL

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
- Space: Jump (fly up while flying).
- Left Ctrl: Fly down.
- F: Toggle flying.

- Mouse Movement: Look Around.
- Left Click: Break the block under the crosshair (reach: 6 blocks).
- Right Click: Place a block against the face under the crosshair.
- Escape: Quit.

The window is resizable; use the green button or Ctrl+Cmd+F for fullscreen. The title bar shows the frame rate.

### Debugging
- `CAVEDIVE_SHOT=out.ppm` renders 30 frames, saves the last one as a PPM image and exits.
- `CAVEDIVE_CAMERA="x,y,z,yaw,pitch"` overrides the spawn camera.

### Notes
- The cave is generated from a fixed seed and sealed on all sides by boundary rock. You start in a room with tunnels leading out.
