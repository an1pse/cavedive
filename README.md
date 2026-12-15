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

The build defaults to RelWithDebInfo. The app is produced at `build/RelWithDebInfo/cavedive.app`; run it with
`./build/RelWithDebInfo/cavedive.app/Contents/MacOS/cavedive`.

### Controls
- W: Move Forward.
- A: Move Left.
- S: Move Backward.
- D: Move Right.
- Space/Left Ctrl: Move Up/Down.

- Mouse Movement: Look Around.

### Notes
- Block editing was removed during cleanup and will return with voxel raycasting.
