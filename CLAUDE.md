# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

It holds commands, traps, and rules that span files. For anything else, read the comments: `src/vixx.h` documents the types and every GL-free function, `src/gfx.h` the GL side, `src/app.h` the frame loop, and the constants at the top of each `.c` file are the tuning values. Don't copy those details into this file.

## Build and test

```console
cmake -S . -B build          # defaults to RelWithDebInfo
cmake --build build          # must stay free of warnings
ctest --test-dir build --output-on-failure
open build/cavedive.app
./build/cavedive.app/Contents/MacOS/cavedive     # log in the terminal
```

C11, OpenGL 4.1 core, SDL3, developed on Apple silicon. Windows is wired in CMake but untested. All dependencies are in the tree, in `vendored/SDL` and `include/`. `nob.h` is there only for its `da_*` array macros.

- **A normal run loads and overwrites the player's real save.** To try the game, set `CFFIXED_USER_HOME=/some/scratch/folder` first (macOS), or use a capture.
- Check the frame rate only in a game launched with `open`. A window started from the terminal stays unfocused and ignores vsync.

## Verifying changes

**Probes** (`probes/probe_<name>.c`) test everything GL-free without a window. A new one needs a `cavedive_probe(<name>)` line in `CMakeLists.txt`. A new GL-free source goes in `CAVEDIVE_CORE` there. `./build/probe_save full` is a slower check of damaged saves (3 minutes).

**Captures** cover rendering. Don't use macOS screenshots, which miss the game window.

```console
CAVEDIVE_SHOT=out.ppm ./build/cavedive.app/Contents/MacOS/cavedive   # 30 frames at a fixed step, then exits
python3 tools/ppm2png.py out.ppm out.png
tools/captures.sh build/cavedive.app <output folder> [folder to compare with]
```

- Captures are byte-deterministic. Before a refactoring, take a set with `captures.sh`, then compare after each step. The window must keep its size, so turn off a tiling window manager first.
- The comment at the top of `src/capture.c` lists the variables that set the camera, the held item, the stocks, the dark meter and the open menu. `CAVEDIVE_BEACON_DEMO=1` places three beacons in the spawn room, and `tools/captures.sh` has them as `beacon_demo` and `beacon_in_hand`. `CAVEDIVE_OBJECT_DEMO=1` places a lamp, a cache and a beacon on the floor, as `objects_demo`; `machine_close` looks at the machine from 3 blocks away, where its hood, keyboard and monitors must show lit.
- The spawn point is in claimed light, where the dark meter refills. To capture darkness, add `CAVEDIVE_CAMERA="256,46.12,259,-90,0"`, and keep `CAVEDIVE_DARK` well above 0, or the capture ends in a loss.
- A capture with the eye inside rock is black.

## Old saves must keep loading

- `gen.c` must make the same world from `WORLD_SEED`, or the edits in old saves land in different rock. `probe_gen` pins a hash of it.
- Any change of the save format, a new `game_state` field included, must raise `VERSION` in `save.c`, and `FIXED_BYTES` if the part before the edits changes. Decide what happens to older versions, and add a fixture written once by the new build.
- **Never regenerate `probes/fixtures/*.bin`.** If their tests fail, players' saves are broken.
- The save is version 4. Versions 2 and 3 still load, with no beacons, and refuse a beacon in hand or a `BEACON` cell, which they have no stock or entry for. The fixtures `version2.bin`, `version3.bin` and `version4.bin` are never rewritten.
- `game_valid` (`game.c`) must accept every state that play can reach. A state that it rejects can't be saved.
- Append new block types at the end of the enum, because saves and atlas tiles use the numbers. `BEACON` took tile 19, so the next one would land on tile 20, where `HELD_REGIONS` in `gen_models.py` allows held art: move that region first.

## Structure

- Headers include in one direction: `winrend.h` ← `vixx.h` ← `gfx.h` ← `app.h`. GL-free sources include only `vixx.h` (or `mem.h`). Only `app.c`, `session.c`, `input.c`, `capture.c` and `main.c` include `app.h`.
- The rules of play are GL-free (`game.c`, `dig.c`, `ladder.c`, `beacon.c`, `menu.c`): they change state, blocks and light. `edit.c` and `session.c` call them, then re-mesh.
- `app_run` (`app.c`) is the frame loop, and its order matters. Edits and losing come before `light_texture_sync`, so that their light shows in the same frame. The HUD, the held item and the menus come after `post_end`, so that the darkness effect doesn't touch them.
- Time is the frame's `dt` and `game.game_time`, never the wall clock, or captures stop being repeatable.
- While a menu is open, the world takes no input, and survival and game time stand still. Each input function checks `menu.open` itself.

**Memory.** Only `mem.c` calls `malloc`, `realloc` or `free`. Use the `permanent` arena for what lives as long as the program, and `scratch` within one function, with `scratch_end` on every way out. Growing lists use the `da_*` macros. Allocation never returns NULL. Include `vixx.h`, never `nob.h`.

## Rules for changing the world

- Blocks are centred on integer coordinates, so block `i` spans `[i - 0.5, i + 0.5]`. Convert with `block_coord` or `block_containing`.
- A player's edit is `world_set_block`, then `light_block_changed`, then `chunk_rebuild_around`. Generation and save loading use `world_write_block`, which isn't logged as an edit.
- After you replace the world, call `light_rebuild_all`, then `upload_world`.
- A `CACHE` block and its entry in `caches` exist together, as do ladder cells and their record in `placed_ladders`. Change them only through `cache_drop` and `cache_take`, or `ladder_place` and `ladder_take`. `world_generate` clears neither list.
- A `BEACON` block and its entry in `placed_beacons` exist together. Change them only through `beacon_place` and `beacon_take`. `world_generate` doesn't clear the list; `save_read` does, and restores it.
- A ladder spans up to 8 cells. Copy its record before `dig_step`, which makes the pointer invalid, and re-mesh what `ladder_affected_chunks` returns.
- "Solid" has three meanings. `block_solid` is for meshing and light. `world_blocks_player` adds bridges. `world_raycast` also hits lamps, caches, ladders and beacons, where they are drawn.
- Change `game.held` through `game_select` or `game_toggle_held`, because a lamp, ladder or beacon can be in hand only while one is in stock.
- Probes and captures rely on the coordinates of the machine room and the spawn point (`gen.c`).

## Rendering

- `light_tint_at` (`light.c`) repeats the voxel shader's light formulas, so change both together. The light constants in `vixx.h` must stay plain literals, because `shaders.c` pastes them into the shader.
- `LAMP`, `CACHE` and `BEACON` cells are baked into the chunk mesh as models (`model_emit`), lit like blocks, and `block_box` is their model's bounds. `MACHINE_*` cells mesh to nothing, and rock beside them still hides its faces. `machine_draw` (`model_gl.c`) draws the machine once, at the end of `draw`, with the shader's light box on: a point inside the box takes the light of the cell its face looks out into, since the machine's own cells hold none. The shader's `sample_point` and `light_sample_point` (`model.c`) must change together: the sample point leaves the box along the face's normal, except that an exit through the bottom or the back (rock) goes out the front (+z) face instead. So the inner side walls of the hood sample the cell beside the machine.
- Keep the near plane at 0.1. At 1.0 the player saw through nearby walls.
- `chunk_mesh` must stay fast: one dig re-meshes up to 3 whole chunks in a frame. Time it with idle gaps between calls, as in play. A tight loop reads several times too fast.
- `draw` expects blending to be off, and `ui_end` turns it off again.
- Every step of the darkness effect must change nothing at 0.
- Keep the HUD small. The owner rejected an Infiniminer-style HUD.
- The compass maths lives in `compass.c`, which is GL-free and has a probe. `hud.c` only draws what it returns.

## Atlas

`python3 tools/gen_atlas.py` draws `assets/atlas.png` and overwrites any repainting by hand. It is 256×256 RGBA, with v growing downward. In code, u divides by `ATLAS_W` and v by `ATLAS_H`, never one size for both.

| Where | What |
| --- | --- |
| y 0 to 63 | 16 px tiles, 8 per row. Block `b` has tile `b - 1`. |
| (64, 32) to (95, 63) | Held art, tiles 20, 21, 28 and 29 being unused |
| (127, 63) | The white pixel for untextured shapes, so tile 31 must stay unused |
| y 64 to 95 | The font, ASCII 32 to 95, in 8×8 cells, 16 per row |
| x 0 to 127, y 96 to 191 | Held art: the drills, lamp, ladder and beacon in hand, packed in shelves by `tools/gen_models.py` |
| x 128 to 255, y 0 to 255 | World model art, packed in rows from the top. The held art that doesn't fit elsewhere takes the free rows below it |
| (0, 192) to (95, 195) | The beacon's gems, 4×4 px facets, one 16 px column per colour (`MODEL_GEM_STRIDE`) |
| x 0 to 127, y 196 to 255 | More held art |

- Alpha 255 is lit, 200 is emissive, and 0 is cut out. Among the tiles only ladders may have cut-outs. In a solid block the player would see through the rock. The beacon's colours come from the gem art of its model (`MODEL_GEM_STRIDE`), not from tiles.
- Every tile keeps its pixel position, so `ATLAS_TILE_TEXELS` is a plain 16, not derived from `ATLAS_W`.
- **Models.** `tools/gen_models.py` defines the box models (lamp, cache, beacon, machine, and in hand the three drills, lamp, ladder and beacon) and paints their faces into the model regions, at 1 texel per model unit for the world and 2 for the held ones. `HELD_REGIONS` there lists where held art may go. `gen_atlas.py` runs it, so one `python3 tools/gen_atlas.py` makes the PNG and both generated headers, `src/models_data.h` and `src/model_bounds.h`. Regenerate and commit them with the PNG, and never edit them by hand. Repainting the PNG by hand is lost on the next run. Every box emits all 6 faces, and faces may share painted patches. Model art has no cut-outs.
- The tiles share one random stream. Give new art a generator of its own, or every later tile changes.
- **Held models** (`held_model_draw`, `model_gl.c`) are drawn after `post_end` with the depth buffer cleared, so a wall can't cut into them, through their own projection (`held_mvp`, `model.c`, probed): a fixed 60° vertical field of view and the window's aspect, read every frame. A model is turned so that its axis meets the crosshair's ray `held_aim_dist` blocks ahead, which is longer than the model: the bit points at what is aimed at and stops short of the crosshair. The drills are held close, low and to the right (`HELD_DRILL_AT`), so that the corner of the screen cuts off their backs, as the owner's references show; the lamp, ladder and beacon are held further out (`HELD_ITEM_AT`), to be seen whole. A pose's `dx` and `dy` shift the picture on the screen (`HELD_OFFSET_NDC`), not the model in space, because a drill's far end lies up to 2.5 blocks away and a shift in space would not take it off the screen in a switch. `held_pose.dy` is never negative, so that nothing lifts the model above its rest: the grip and the battery are cut off by the screen's bottom edge, and the drop of a switch takes the highest point below it. The bit's boxes are `PART_BIT`, drawn on their own and turned by `held_pose.spin`; the shroud is not part of the bit. The held shader shades a face by its normal alone, so held models don't need light data.
- The held models are written in the sketches' frame (y up, +z along the bit), and `hbox` in `tools/gen_models.py` mirrors z: in the game the body's back is at the origin and the model points down -z.
- **Where each model's art lives** in `gen_models.py`. A patch's random stream is seeded from its texture's name, settings and size (`patch_canvas`), so changing one texture never moves another's pixels.
  - Drills (`build_drill`, held): `panel` with `text`/`frame`/`vent` ops for the receiver, `cell`, `steel`, `fin`, `warn`, `hose`, `agate_glow`.
  - Lamp (`lamp_def`, shared by `build_lamp` and `build_held_lamp`): `panel`, `post`, `flame` (its hot core and wick are painted in it), `soot`.
  - Beacon (`beacon_def`, shared by `build_beacon` and `build_held_beacon`): `panel`, `ribs`; the gem is `gem_canvas` (world, per colour) or `gem_white` (held).
  - Cache (`build_cache`): `wood`, `crate_in`, `bracket`, `agate`.
  - Ladder in hand (`build_held_ladder`): `rail` (rivets at `RUNG_TEXELS`), and a `panel` for the rungs.
  - Machine (`build_machine`): `panel`, `base` (the four foot pads, in the 1 texel tall base slab), `plate`, `screen`, `glass_edge`, `tray`, `keytop`/`keyside` (four wear variants), `hazard`, `hood_in`.
  - A face that a player can see must not use `UNDER`, which is a capped 8 x 8 patch for faces that look at the floor or another box. Give it a texture of its own, which is then painted at 1 texel per unit.
  - Judge changes by the close captures of `tools/captures.sh` (`*_close`, `machine_keys`) and then the gameplay ones, where detail must not turn to noise.

## Sound

- `python3 tools/gen_sounds.py` writes every WAV in `assets/sounds/`; `--check` verifies them (format, peak, seams, size under 5 MB). Never edit a WAV by hand: regenerate and commit.
- Each file has a random stream of its own, seeded from its name, so changing one recipe never changes another file. A file deliberately replaced by a recording must be removed from the generator.
- The files are all normalised to the same peak. How loud each is next to the others is set in code, not in the files.
- Capture runs and probes never open an audio device: `app_run` starts audio only when `capture_active()` is false, and probes link no `audio.c`. `CAVEDIVE_MUTE=1` starts the game without sound.
- Everything that blocks the frame loop for long (a new game) calls `audio_fade_out_now` first, so the stream never runs dry at full volume.
- `sound_events.c` owns "what plays when", and its volumes table says how loud each sound is next to the others; `mixer.c` owns how it sounds (voices, distance, pan, fades). Both are GL-free and probed. `audio.c` is the only file that touches SDL's audio, so probes get `sound_get` from `probes/stubs.c`, which finds no sound, and the rules run on without any.
- A loop is kept on by the rules, not by the mixer's answer: with no device (`sound_get` is NULL) a loop must not restart every frame.
