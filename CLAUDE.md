# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

It holds commands, traps, and rules that span files. For anything else, read the comments: `src/vixx.h` documents the types and every GL-free function, `src/gfx.h` the GL side, `src/app.h` the frame loop, `src/sound.h` the sound, and the constants at the top of each `.c` file are the tuning values. Don't copy those details into this file.

## Build and test

```console
cmake -S . -B build          # defaults to RelWithDebInfo
cmake --build build          # must stay free of warnings
ctest --test-dir build --output-on-failure
open build/cavedive.app
./build/cavedive.app/Contents/MacOS/cavedive     # log in the terminal
```

C11, OpenGL 4.1 core, SDL3, developed on Apple silicon. Windows is wired in CMake but untested. All dependencies are in the tree, in `vendored/SDL` and `include/`.

- **A normal run loads and overwrites the player's real save.** To try the game, set `CFFIXED_USER_HOME=/some/scratch/folder` first (macOS), or use a capture.
- Check the frame rate only in a game launched with `open`. A window started from the terminal stays unfocused and ignores vsync.

## Verifying changes

**Probes** (`probes/probe_<name>.c`) test everything GL-free without a window. A new one needs a `cavedive_probe(<name>)` line in `CMakeLists.txt`. A new GL-free source goes in `CAVEDIVE_CORE` there. `./build/probe_save full` is a slower check of damaged saves (3 minutes).

**Captures** cover rendering. Don't use macOS screenshots, which miss the game window. The comment at the top of `src/capture.c` lists the variables that set the scene.

```console
CAVEDIVE_SHOT=out.ppm ./build/cavedive.app/Contents/MacOS/cavedive   # 30 frames at a fixed step, then exits
python3 tools/ppm2png.py out.ppm out.png
tools/captures.sh build/cavedive.app <output folder> [folder to compare with]
```

- Captures are byte-deterministic. Before a refactoring, take a set with `captures.sh`, then compare after each step. The window must keep its size, so turn off a tiling window manager first.
- The machine room, spawn point included, is claimed territory, where the dark meter refills. To capture darkness, add `CAVEDIVE_CAMERA="253,45.12,274,90,0"` (a black tunnel; `256,46.12,270,-90,0` looks back at the lit room, where the darkness effect shows), and keep `CAVEDIVE_DARK` well above 0, or the capture ends in a loss.
- A capture with the eye inside rock is black.
- `CAVEDIVE_NO_UI=1` leaves out the HUD and the menus. After a change to the interface, two sets taken with it must be identical.
- In `machine_close`, the machine's hood, keyboard and monitors must show lit.

## Old saves must keep loading

- `gen.c` must make the same world from `WORLD_SEED`, or the edits in old saves land in different rock. `probe_gen` pins a hash of it.
- Any change of the save format, a new `game_state` field included, must raise `VERSION` in `save.c`, and `FIXED_BYTES` if the part before the edits changes. Decide what happens to older versions, and add a fixture written once by the new build.
- **Never regenerate `probes/fixtures/*.bin`.** If their tests fail, players' saves are broken.
- `game_valid` (`game.c`) must accept every state that play can reach. A state that it rejects can't be saved.
- Append new block types at the end of the enum, because saves and atlas tiles use the numbers. The next one would land on tile 20, which `HELD_REGIONS` in `gen_models.py` gives to held art: move that region first.

## Structure

- Headers include in one direction: `winrend.h` ← `vixx.h` ← `gfx.h` ← `app.h`. GL-free sources include only `vixx.h`, `mem.h` or `sound.h`. Only `app.c`, `session.c`, `input.c`, `capture.c` and `main.c` include `app.h`.
- The rules of play are GL-free (`game.c`, `dig.c`, `ladder.c`, `beacon.c`, `menu.c`, `flood.c`, `specter.c`, `combat.c`): they change state, blocks and light. `edit.c` and `session.c` call them, then re-mesh.
- The order of `app_run` (`app.c`), the frame loop, matters. Edits and losing come before `light_texture_sync`, so that their light shows in the same frame. The HUD, the held item and the menus come after `post_end`, so that the darkness effect doesn't touch them.
- Time is the frame's `dt` and `game.game_time`, never the wall clock, or captures stop being repeatable.
- While a menu is open, the world takes no input, and survival and game time stand still. Each input function checks `menu.open` itself.
- The mouse pointer shows while a menu is open (`pointer_update`, `input.c`), except in captures. Where the rows, keys and sliders are is worked out once, in `menu_layout_for` (`menu.c`), for both drawing and clicking.
- What the machine says is decided only in `machine_speech` (`menu.c`): the owner plans a story in which the machine is aware, and its lines go there. How it reacts is a `menu_mood`, set by the rules. `menu_step` moves the menus' own clock, because game time stands still in them, and no animation may hold up input.
- The player's `settings` are in `settings.txt`, never in the save: a new game keeps them. Captures and placed cameras use the defaults.

**Memory.** Only `mem.c` calls `malloc`, `realloc` or `free`. Use the `permanent` arena for what lives as long as the program, and `scratch` within one function, with `scratch_end` on every way out. Growing lists use the `da_*` macros of `mem.h`, which are from tsoding's nob.h: keep the credit there. Allocation never returns NULL.

## Rules for changing the world

- Blocks are centred on integer coordinates, so block `i` spans `[i - 0.5, i + 0.5]`. Convert with `block_coord` or `block_containing`.
- A player's edit is `world_set_block`, then `light_block_changed`, then `chunk_rebuild_around`. Generation and save loading use `world_write_block`, which isn't logged as an edit.
- After you replace the world, call `light_rebuild_all`, then `upload_world`.
- Some blocks exist together with a list entry. Change them only through their functions: `cache_drop` and `cache_take` for `caches`, `ladder_place` and `ladder_take` for `placed_ladders`, `beacon_place` and `beacon_take` for `placed_beacons`. `world_generate` clears none of these lists.
- A ladder spans up to 8 cells. Copy its record before `dig_step`, which makes the pointer invalid, and re-mesh what `ladder_affected_chunks` returns.
- "Solid" has three meanings. `block_solid` is for meshing and light. `world_blocks_player` adds bridges. `world_raycast` also hits lamps, caches, ladders and beacons, where they are drawn.
- Specters (`specter.c`) know of the player only what the frame loop passes in, the noise among it, and only give back hits. `can_dig` asks `specters_guard`. They never change blocks. Captures hold none but that of `CAVEDIVE_SPECTER`.
- "Claimed" in the rules of play means `territory_claimed` (the whole machine room, or claimed light), never `light_claimed` alone. The room's nine ceiling lights are sources in `wrld`, not blocks.
- Change `game.held` through `game_select` or `game_toggle_held`, because a lamp, ladder or beacon can be in hand only while one is in stock.
- Probes and captures rely on the coordinates of the machine room and the spawn point (`gen.c`).

## Rendering

- Two pairs of functions repeat the same maths in C and in the voxel shader, so change both together: `light_tint_at` (`light.c`) and the shader's light formulas, and `light_sample_point` (`model.c`) and `sample_point`. The light constants in `vixx.h` must stay plain literals, because `shaders.c` pastes them into the shader.
- `LAMP`, `CACHE` and `BEACON` cells are baked into the chunk mesh as models. `MACHINE_*` cells mesh to nothing, and `machine_draw` draws the machine once, near the end of `draw`, followed by `room_lights_draw` for the ceiling fixtures.
- Specters are drawn last in `draw` (`specter_gl.c`), from the cubes of `specter_shape.c`; all their motion is in the vertex shader. It shares the voxel shader's light formulas through `LIGHT_GLSL` (`shaders.c`) and needs the light texture on unit 1.
- Keep the near plane at 0.1, or nearer in very wide views (`draw`). At 1.0 the player saw through nearby walls.
- `chunk_mesh` must stay fast: one dig re-meshes up to 3 whole chunks in a frame. Time it with idle gaps between calls, as in play. A tight loop reads several times too fast.
- `draw` expects blending to be off, and `ui_end` turns it off again.
- Every step of the darkness effect must change nothing at 0.
- Held models: `held_pose.dy` is never negative, because the screen's bottom edge hides the cut-off grip. The owner wants the drills close, low and to the right, with the corner of the screen cutting off their backs, and all three as small as the first (`probe_model` pins the bounds).
- The drill's beam (`held_beam_mvp`, `model.c`) runs from the posed tool's tip to the crosshair, so it needs no target. It is drawn only while `beam_running` (`sound_events.c`) says so, and it is never a light: it must not burn specters or claim territory. `CAVEDIVE_BEAM=1` shows it in a capture.
- `assets/sev_blade.png`, the Severance Blade, is TheWiseHedgehog's art under CC BY 4.0: not generated and not in the atlas. Keep its credit in `assets/CREDITS.md`, and list there any change to how the game shows it. `blade_gl.c` extrudes it pixel by pixel, and `blade_mvp` stands it up and turns it half round (the owner wants it mirrored), so its tip stays at the picture's top left and its grip at the bottom right.
- Keep the HUD small. The owner rejected an Infiniminer-style HUD.
- Green light is the machine's and warm light is the player's, on the machine's screen too. `screen.c` draws its glass twice, the second time warm and cut off with a scissor at the height that the stake has reached. Only that screen is green: the pause menu and the settings are keys, because the player can be far from the machine.

## Atlas and models

`python3 tools/gen_atlas.py` writes `assets/atlas.png`, and runs `tools/gen_models.py`, which writes `src/models_data.h` and `src/model_bounds.h`. Never edit the three by hand: regenerate and commit them together. The atlas is 256×256 RGBA, with v growing downward. In code, u divides by `ATLAS_W` and v by `ATLAS_H`, never one size for both.

| Where | What |
| --- | --- |
| y 0 to 63 | 16 px tiles, 8 per row. Block `b` has tile `b - 1`. |
| (64, 32) to (95, 63) | Held art, on tiles 20, 21, 28 and 29 |
| (127, 63) | The white pixel for untextured shapes, so tile 31 must stay unused |
| y 64 to 95 | The font, ASCII 32 to 95, in 8×8 cells, 16 per row |
| x 0 to 127, y 96 to 191 | Held art |
| (0, 192) to (95, 195) | The beacon's gems, one 16 px column per colour |
| x 0 to 127, y 196 to 255 | Held art |
| x 128 to 255, y 0 to 247 | World model art from the top, then held art in the free rows below it, then the art of `LATE_MODELS` (the ceiling light) |
| x 128 to 255, y 248 to 255 | The interface's icons, 8×8, in the order of `ui_icon_name` (`gfx.h`) |

- Alpha 255 is lit, 200 is emissive, and 0 is cut out. Only ladder tiles may have cut-outs: in a solid block the player would see through the rock. Model art has none.
- The tiles share one random stream. Give new tile art a generator of its own, or every later tile changes. Model patches are already seeded one by one.
- A model face that a player can see must not use `UNDER`, a capped 8×8 patch for faces that look at the floor or another box. Give it a texture of its own.
- Judge model changes by the close captures of `tools/captures.sh` (`*_close`, `machine_keys`) and then the gameplay ones, where detail must not turn to noise.

## Sound

- The owner wants the drill stealthy: specters never hear the beam, and the player hears a soft hum (the owner found a faint one too quiet). A beam kill still calls the others (`specter_kill`), which keeps the Severance Blade the only quiet kill.
- `python3 tools/gen_sounds.py` writes every WAV in `assets/sounds/`; `--check` verifies them. Never edit a WAV by hand: regenerate and commit. A file deliberately replaced by a recording must be removed from the generator.
- How loud each sound is next to the others is set in the volumes table of `sound_events.c`, not in the files, which are all normalised to the same peak.
- `sound_events.c` owns what plays when, and `mixer.c` how it sounds. Both are GL-free and probed. Only `audio.c` touches SDL's audio. Captures and probes never open a device, so `sound_get` returns NULL there and the rules must run on without any sound.
- A loop is kept on by the rules, not by the mixer's answer, or with no device it would restart every frame.
- Everything that blocks the frame loop for long (a new game) calls `audio_fade_out_now` first, so the stream never runs dry at full volume.
