# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

It holds commands, traps, and rules that span files. For anything else, read the comments: `src/state.blood` documents the shared types, each function has its doc above it, and the constants at the top of each `.blood` file are the tuning values. Don't copy those details into this file.

## Build and test

```console
export PATH="$HOME/.blood/bin:$PATH"
tools/bundle.sh              # SDL3 the first time (minutes), then build/cavedive.app in seconds
blood check                  # must stay free of diagnostics
blood lint                   # fix what is real; the advice left today is deliberate
blood test --release         # every test; without --release the ones that generate the world time out
blood test --release src/save/save_tests.blood   # one file
open build/cavedive.app
./build/cavedive.app/Contents/MacOS/cavedive     # log in the terminal
```

Blood 0.0.26 (pinned by `toolchain` in `package.blood`; pre-alpha: a new version can break the code), SDL3 from `vendored/SDL`, whose GPU API draws with Metal, macOS 15 on Apple silicon only. The language's own guide is `~/.blood/default/share/skill/SKILL.md`. Read its `references/traps.md` before writing Blood: overflow, a bad index and a division by zero stop the game, in release builds too.

- **A normal run loads and overwrites the player's real save.** To try the game, set `CFFIXED_USER_HOME=/some/scratch/folder` first (macOS), or use a capture.
- Check the frame rate only in a game launched with `open`. A window started from the terminal stays unfocused.

## Verifying changes

**Tests** (`<name>_tests.blood`, beside the file they test) cover everything GPU-free without a window. `CAVEDIVE_SAVE_FULL=k/n` makes `save_tests.blood` also load every damaged save that passes validation, part k of n, from 0: run three parts at the same time (5 minutes), with `--timeout 300` and `BLOOD_NO_VERDICT_CACHE=1`, because Blood remembers a test's verdict and doesn't see the variable change.

**Captures** cover rendering. Don't use macOS screenshots, which miss the game window. The comment at the top of `src/capture.blood` lists the variables that set the scene.

```console
CAVEDIVE_SHOT=out.ppm ./build/cavedive.app/Contents/MacOS/cavedive   # 30 frames at a fixed step, then exits
python3 tools/ppm2png.py out.ppm out.png
tools/captures.sh build/cavedive.app <output folder> [folder to compare with]
```

- Captures are byte-deterministic. Before a refactoring, take a set with `captures.sh`, then compare after each step. Only a change of renderer may differ, by as little as `python3 tools/captures_diff.py <old folder> <new folder>` allows. The window must keep its size, so turn off a tiling window manager first.
- The machine room, spawn point included, is claimed territory, where the dark meter refills. To capture darkness, add `CAVEDIVE_CAMERA="253,45.12,274,90,0"` (a black tunnel; `256,46.12,270,-90,0` looks back at the lit room, where the darkness effect shows), and keep `CAVEDIVE_DARK` well above 0, or the capture ends in a loss.
- A capture with the eye inside rock is black.
- `CAVEDIVE_NO_UI=1` leaves out the HUD and the menus. After a change to the interface, two sets taken with it must be identical.
- In `machine_close`, the machine's hood, keyboard and monitors must show lit.

## Old saves must keep loading

- `gen.blood` must make the same world from the same seed, or the edits in saves land in different rock. A new game takes its own seed (`World.generate_playable`); captures, tests and placed cameras use `WORLD_SEED`, the cave of every save before version 6, and `gen_tests.blood` pins a hash of it. Every sum there rounds in a set way: keep each `fma` of `gen.blood` and `noise.blood`, and add none.
- Any change of the save format, a new `Game` field included, must raise `SAVE_VERSION` in `save.blood`. Decide what happens to older versions, and add a fixture written once by the new build.
- **Never regenerate `probes/fixtures/*.bin`.** If their tests fail, players' saves are broken.
- `Game.valid` (`game.blood`) must accept every state that play can reach. A state that it rejects can't be saved. The story's fields (`stage`, `kills`, `told`, `last_at`) and their rules cover the whole story.
- Append new block types after the last constant (`world.blood`), because saves and atlas tiles use the numbers. The next one would land on tile 20, which `HELD_REGIONS` in `gen_models.py` gives to held art: move that region first.

## Structure

| Folder of `src/` | What |
| --- | --- |
| `src/` itself | The state, the frame loop and what joins the parts: `edit`, `session`, `input`, `capture` |
| `maths/` | Numbers, matrices, noise |
| `world/` | Blocks, generation, light, meshing, aiming, distances |
| `play/` | The rules of play, but for the menus |
| `ui/` | The menus, their rules included, the HUD and 2D drawing |
| `models/` | Box models, held items and the look of specters |
| `render/` | Shaders, the world's pass, textures, the darkness effect |
| `sound/`, `save/` | Sounds; the save and the settings |
| `platform/` | The bindings of SDL and its GPU API, what the drawing needs from it (`gpu_device.blood`), and the window |

- The folders only sort the files. Everything is in one namespace, `cave`, so each name is declared once in the whole package, `priv` ones included.
- There are no global variables. `Sim` (`state.blood`) is the state of play, and `App` (`app.blood`) holds it beside the window, the GPU's objects and the sound. A function takes the smallest part it needs. `App`'s methods are the only code that sees everything.
- The rules of play are GPU-free (`game`, `dig`, `ladder`, `beacon`, `menu`, `flood`, `specter`, `combat`, `seal`, `last`, `ending`): they change state, blocks and light. `edit.blood` and `session.blood` call them, then re-mesh. What needs the GPU, SDL or the disk says so in its `needs { .. }`.
- The order of `App.frame` (`app.blood`) matters. Edits and losing come before the light texture's `sync`, so that their light shows in the same frame. The HUD, the held item and the menus come after `Post.end`, so that the darkness effect doesn't touch them. Every upload comes before the first pass, because SDL allows none inside one, and the wait for the window's picture comes before the input is read (`App.loop_run`), so that the controls don't lag.
- Time is the frame's `dt` and `game.game_time`, never the wall clock, or captures stop being repeatable.
- While a menu is open, the world takes no input, and survival and game time stand still. Each input function checks `menu.open` itself.
- The mouse pointer shows while a menu is open (`App.pointer_update`, `input.blood`), except in captures. Where the rows, keys and sliders are is worked out once, in `menu_layout_for` (`menu.blood`), for both drawing and clicking.
- What the machine says is decided only in `menu.blood`: `machine_speech` for the line under the title, where the story's lines go, and `menu_sentence_lines` for the page shown until `told`. The machine is the player's parole officer: always sincere, and never aware that anything is wrong. How it reacts is a `MenuMood`, set by the rules. `menu_step` moves the menus' own clock, because game time stands still in them, and no animation may hold up input.
- The load that completes the quota is never taken while `stage` is Serving (`Game.turn_in`), so that the end can't come without the choice that the story offers.
- The story's `Stage` in `Game` is its only record. Every state that play or the debug key reaches must pass `Game.valid`, and none may be a dead end: the sentence can be completed in `Sealed`, `Hunting` and `Last`, and `Freed` has the ascension.
- The seal (`seal.blood`) is not made of blocks and isn't saved: `Sealed` says that it holds, `Sim.seal` only how it shows. Anything new that places or digs must ask `seal_holds`. Captures seal nothing by themselves (`CAVEDIVE_STAGE`).
- The last specter (`last.blood`) is an entry of `Specters.list` with `last` set, so that the aim, the blade, the compass and the guard over the rock find her. Whatever is new for specters must pass her over: she doesn't move, hear, burn or strike, and only the blade ends her. `Game.last_at` is her cell, chosen so that the player can walk there from the room, and she is put there again after a load. From the 19th kill on no other specter comes (`Game.emptied`).
- One voice speaks in white (`ENTITY_WHITE`) and is not the machine's: the blade's row, the hunt's count, the last specter's words and the ascension page. The owner wrote her words: keep them to the letter.
- The endings (`ending.blood`, `App.ending`) run over the open `Complete` or `Ascension` page. Once the picture is all black or all white (`Ending.done`) the save is deleted and `Session.over` stops every save until a new game.
- The player's `settings` are in `settings.txt`, never in the save: a new game keeps them. Captures and placed cameras use the defaults.

## Rules for changing the world

- Blocks are centred on integer coordinates, so block `i` spans `[i - 0.5, i + 0.5]`. Convert with `block_coord` or `block_containing`.
- A player's edit is `change_block` (`World.edit`, then `light_block_changed`), then `App.rebuild_around`. Generation and save loading use `World.write`, which isn't logged as an edit.
- After you replace the world, call `light_rebuild_all`, then `App.upload_world`.
- Some blocks exist together with a list entry. Change them only through their functions: `cache_drop` and `cache_take` for `caches`, `ladder_place` and `ladder_take` for `ladders`, `beacon_place` and `beacon_take` for `beacons`. `World.generate` clears none of these lists.
- A ladder spans up to 8 cells. Take its record with `ladder_at` before `dig_step`, which removes it, and re-mesh what `ladder_affected_chunks` returns.
- "Solid" has three meanings. `block_solid` is for meshing and light. `World.blocks_player` adds bridges. `World.raycast` also hits lamps, caches, ladders and beacons, where they are drawn.
- One number drives everything that decays: `Game.corruption`, 0 to 1, worked out from the sentence, the stage and the kills, and never saved. The rules read it directly. What only shows or sounds (the screen's violet, glitches, the hum, the fixtures) reads `Decay.shown` (`decay.blood`), which eases to it. The Blade's row goes by the real one.
- The machine doesn't know that it is corrupted: no line of its own may mention it. A glitch never touches a number, the selected row or the Blade's (`glitch.blood`), so that the player can always read a price.
- The machine's face keeps its height (`FACE_H`) and has room for the Blade's row from the start, so that no row moves from under the pointer when it appears.
- `Specters.wanted` is how many wild ones the tunnels around the player should hold, set each frame. `specter_keep_number` fills it up one a frame: they come 32 to 56 steps away, out of view, and those left behind go. None that is near goes, so there can be more for a while. They used to be spread over the whole cave, where the owner met one in 66 minutes, and ten times as many hardly helped. Before changing how many there are, measure how often a player meets one.
- `Flood.reach_fill` goes 64 steps from the player, and runs once a second and for each try to place one. After you replace the world, call `Flood.forget`, as `specters_reset` does.
- Specters (`specter.blood`) know of the player only what the frame loop passes in, the noise among it, and only give back hits. Digging asks `Specters.guard`. They never change blocks. Captures hold none but that of `CAVEDIVE_SPECTER`.
- "Claimed" in the rules of play means `territory_claimed` (the whole machine room, or claimed light), never `Light.claimed` alone. The room's nine ceiling lights are sources in `World`, not blocks.
- Change `game.held` through `Game.select` or `Game.toggle_held`, because a lamp, ladder or beacon can be in hand only while one is in stock.
- Tests and captures rely on the coordinates of the machine room and the spawn point (`gen.blood`).

## Rendering

- Two pairs of functions repeat the same maths in Blood and in the voxel shader, so change both together: `Light.tint_at` (`light.blood`) and the shader's light formulas, and `light_sample_point` (`model.blood`) and `sample_point`. `LIGHT_MSL` (`shaders.blood`) repeats the light constants of `light.blood` as text, and `shaders_tests.blood` fails when they differ. It also pins a hash of every shader: update it after a change on purpose.
- `LAMP`, `CACHE` and `BEACON` cells are baked into the chunk mesh as models. `MACHINE_*` cells mesh to nothing, and `Models.machine_draw` draws the machine once, near the end of `world_draw`, followed by `room_lights_draw` for the ceiling fixtures.
- Specters are drawn last in `world_draw` (`specter_gpu.blood`), from the cubes of `specter_shape.blood`; all their motion is in the vertex shader. It shares the voxel shader's light formulas through `LIGHT_MSL` (`shaders.blood`), and reads the light texture in the vertex stage, at slot 0. The voxel shader reads it in the fragment stage, at slot 1.
- Keep the near plane at 0.1, or nearer in very wide views (`world_draw`). At 1.0 the player saw through nearby walls. Depth runs from 0 to 1, in `mat4_perspective` and in `frustum_planes` alike.
- `chunk_mesh` must stay fast: one dig re-meshes up to 3 whole chunks in a frame. Time it with idle gaps between calls, as in play. A tight loop reads several times too fast.
- Each pipeline states its own blending, depth and culling (`pipeline_spec`, `shaders.blood`), so none depends on what was drawn before.
- A shader's uniforms hold only `float4` and `float4x4`, because Metal gives other types gaps or sizes of their own. `uniforms.blood` packs them.
- `flicker.y` of the voxel shader dims what glows. Only `room_lights_draw` sets it, for each fixture, and it must put it back to 0. The light itself never changes with it.
- Every step of the darkness effect must change nothing at 0.
- Held models: `HeldPose.dy` is never negative, because the screen's bottom edge hides the cut-off grip. The owner wants the drills close, low and to the right, with the corner of the screen cutting off their backs, and all three as small as the first (`model_tests.blood` pins the bounds).
- The drill's beam (`held_beam_mvp`, `model.blood`) runs from the posed tool's tip to the crosshair, so it needs no target. It is drawn only while `beam_running` (`sound_events.blood`) says so, and it is never a light: it must not burn specters or claim territory. `CAVEDIVE_BEAM=1` shows it in a capture.
- The blade's swing is one clock in `Combat`, in seconds from the press: the kill falls at `SWING_CONTACT`, and the pose (`blade_pose`), the trail, the view's kick and the other hand's dip follow from it. The kick turns only the camera that `world_draw` gets, never the aim. The owner judges its feel.
- The specters' shader also draws the seal (mode 3) and cuts a struck specter in two (`cut` and `blow`, all 0 for any other).
- The last specter has cubes of her own (`last_shape.blood`), drawn by the same shader with `clock.w` at 1. The owner chose her look from mockups: armless cracked marble in a violet shroud, her chest and hips always covered. Her head is a part of its own that turns about `LAST_HEAD_AT`, which the shader repeats as text.
- `assets/sev_blade.png`, the Severance Blade, is TheWiseHedgehog's art under CC BY 4.0: not generated and not in the atlas. Keep its credit in `assets/CREDITS.md`, and list there any change to how the game shows it. `blade_gpu.blood` extrudes it pixel by pixel, and `blade_mvp` stands it up and turns it half round (the owner wants it mirrored), so its tip stays at the picture's top left and its grip at the bottom right.
- Keep the HUD small. The owner rejected an Infiniminer-style HUD.
- Green light is the machine's, warm light the player's, violet the specters' and the corruption's, and white (`ENTITY_WHITE`) whoever put the Blade on sale. On the machine's screen `screen.blood` draws the glass twice, the second time violet and cut off with a scissor at the height that the corruption has reached. Only that screen is green: the pause menu and the settings are keys, because the player can be far from the machine.

## Atlas and models

`python3 tools/gen_atlas.py` writes `assets/atlas.png`, and runs `tools/gen_models.py`, which writes `src/models/models_data.blood`. Never edit the two by hand: regenerate and commit them together. The atlas is 256×256 RGBA, with v growing downward. In code, u divides by `ATLAS_W` and v by `ATLAS_H`, never one size for both.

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
| x 128 to 255, y 248 to 255 | The interface's icons, 8×8, at the places of `UiIcon.index` (`ui.blood`). Place 9 is free. |

- Alpha 255 is lit, 200 is emissive, and 0 is cut out. Only ladder tiles may have cut-outs: in a solid block the player would see through the rock. Model art has none.
- The tiles share one random stream. Give new tile art a generator of its own, or every later tile changes. Model patches are already seeded one by one.
- A model face that a player can see must not use `UNDER`, a capped 8×8 patch for faces that look at the floor or another box. Give it a texture of its own.
- Judge model changes by the close captures of `tools/captures.sh` (`*_close`, `machine_keys`) and then the gameplay ones, where detail must not turn to noise.

## Sound

- The owner wants the drill stealthy: specters never hear the beam, and the player hears a soft hum (the owner found a faint one too quiet). A beam kill still calls the others (`specter_kill`), which keeps the Severance Blade the only quiet kill.
- `python3 tools/gen_sounds.py` writes every WAV in `assets/sounds/`; `--check` verifies them. Never edit a WAV by hand: regenerate and commit. A file deliberately replaced by a recording must be removed from the generator.
- How loud each sound is next to the others is set in the volumes table of `sound_events.blood`, not in the files, which are all normalised to the same peak.
- `sound_events.blood` owns what plays when, and `mixer.blood` how it sounds. Both are GPU-free and tested. Only `audio.blood` touches SDL's audio. Captures and tests never open a device, so their `SoundBank` is empty and the rules must run on without any sound.
- `Mixer.set_rate` changes a loop's speed and pitch. At 1 a sound plays bit for bit as it is stored, and one-shots always do.
- A loop is kept on by the rules, not by the mixer's answer, or with no device it would restart every frame.
- Everything that blocks the frame loop for long (a new game) calls `Audio.fade_out_now` first, so the stream never runs dry at full volume.
