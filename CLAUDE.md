# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build and run

```console
cmake -S . -B build          # defaults to RelWithDebInfo; exports compile_commands.json
cmake --build build
open build/cavedive.app                          # launches focused
./build/cavedive.app/Contents/MacOS/cavedive     # launches with its log in the terminal
```

C11, OpenGL 4.1 core (forward-compatible on macOS), SDL3. Developed on Apple silicon; WIN32 is wired in CMake but untested. The game target builds with `-Wall -Wextra -Wno-missing-braces` and is expected to build warning-free. `-Wno-missing-braces` exists only for cglm's `(vec3s){ x, y, z }` literals. Vendored headers in `include/` are marked SYSTEM.

Dependencies are all in-tree: SDL 3.4.14 source in `vendored/SDL` (built by `add_subdirectory`), cglm, glad (its own static target), `stb_perlin.h`, `stb_image.h` (v2.34, PNG only, implemented in `atlas.c`), and `nob.h`, which is used only for its `da_*` dynamic-array macros (`NOB_IMPLEMENTATION` is never defined).

## Verifying changes

There is no full test suite (`tests/` is gitignored), but headless probes run under CTest, and captures cover rendering:

- **Frame captures.** `CAVEDIVE_SHOT=out.ppm` renders 30 frames at a fixed 1/60 s frame time, writes the back buffer and exits. `CAVEDIVE_CAMERA="x,y,z,yaw,pitch"` places a flying player with its eye at that point. `CAVEDIVE_DARK=<0..1>` starts with no fuel and the dark meter at that value; it only works together with `CAVEDIVE_SHOT`, and anything but a number from 0 to 1 stops the program with an error. `CAVEDIVE_MENU=machine|pause` opens that screen at the start, under the same rules. Captures are byte-deterministic, so `cmp` before and after a change is a regression check. Use these instead of screenshots: macOS screen capture misses the game window.
- **Headless probes.** `probes/probe_<name>.c` files test world, generation, raycast, meshing, light, physics, digging, menus and game rules without a window. CMake builds each as `probe_<name>` (same warning flags as the game, no SDL or glad linked) and CTest runs them:
  ```console
  cmake --build build && ctest --test-dir build --output-on-failure
  ```
  `probes/probe.h` has `CHECK`, `CHECK_INT`, `CHECK_NEAR` and `PROBE_END`; `probes/stubs.c` stubs the SDL input calls. A new probe is a new `probes/probe_<name>.c` plus a `cavedive_probe(<name>)` line in `CMakeLists.txt`. Probes compile `CAVEDIVE_CORE`, the GL-free source list that the game also compiles; a new GL-free source goes there. `world_fill(b)` builds a uniform test world, and `player_physics(dt)` can be called directly.
- **Capture conversion.** `python3 tools/ppm2png.py shot.ppm shot.png` turns a capture into a PNG that can be viewed.

For frame-rate checks, launch with `open`. A window started from the terminal stays unfocused, and its swaps don't block on vsync, so the fps in the title reads in the thousands.

## Architecture

**Three headers, one direction.** `winrend.h` holds the window, GL, camera, timer and shader types. `vixx.h` holds world, chunk, mesh, raycast, player, light, game, dig, cache and menu types, plus the atlas layout that meshing needs, and includes `winrend.h`, so source files include `vixx.h`. `gfx.h` holds GL-side declarations (the atlas loader, the light texture, the UI batcher, the HUD and the menu screens) and includes `vixx.h`; only GL code includes it. The globals are `camera` (camera.c), `wrld` (world.c), `player` (player.c), `game` (game.c), `caches` (dig.c) and `menu` (menu.c).

**Callbacks.** `winrend.h` declares `draw`, `on_mouse_button` and `on_key_down`. `main.c` calls `draw`, and `windowing.c` calls the other two from the event loop. They are implemented in `vx_render.c`, `edit.c` and `main.c`. Window resize and closing are handled in `windowing.c` itself; `window_request_close` ends the frame loop from anywhere else. `on_key_down` routes every key press (repeats are dropped): to the open menu, or else Escape opens the pause screen, E opens the machine's screen if `edit_aims_at_machine`, and F goes to `player_toggle_flying`. Clicks that place something go through `on_mouse_button`; digging needs the button held, so `edit_update` polls the mouse every frame instead. `CAVEDIVE_DEBUG=1` (`debug_enabled`) turns on F for flying and middle click for placing stone.

**Frame order** (`main.c`): `event_poll` → `timer_update` → `camera_point` (mouse look, dropped while a menu is open) → `player_update` (input and physics, then sets `camera.position` to feet + eye height) → `edit_update` (digging) → `light_set_player` (the carried lamp, at the eye's block) → `light_texture_sync` → `draw` (the world) → `hud_draw`, or `screen_draw` while a menu is open → swap. Placing happens inside `event_poll` and digging in `edit_update`, both before `light_texture_sync`, so their light reaches the GPU in the same frame. `game.game_time` adds up the frame times.

**Coordinates.** Blocks are unit cubes centred on integer coordinates. Block `i` spans `[i - 0.5, i + 0.5]`, so world-to-block is `floorf(v + 0.5f)`. Raycasting, collision and bounding boxes all depend on this convention.

**World.** The world is a fixed `WORLD_SIZE`×`WORLD_SIZE` grid of 64³ chunks, one chunk tall. Chunks are stored at `chunks[cz * WORLD_SIZE + cx]`, and blocks within a chunk at `BLOCK_INDEX(x, y, z) = x + 64 * (y + 64 * z)`. Blocks are `uint8_t` (`AIR`, `SOFT`, `STONE`, `HARD`, `AGATE`, `BOUNDARY`, `LAMP`, `CACHE`, then the four `MACHINE_*` types). `block_solid` is false for `AIR`, `LAMP` and `CACHE`; meshing and collision use it, while raycasts hit every non-`AIR` block. Read blocks through `world_get_block(x, y, z)`, which works across chunk borders and returns `AIR` outside the world. Write them with `world_set_block` for a player edit, or `world_write_block` for generation and save loading, which must never count as edits. Collision and meshing ask `world_solid_at`, which treats everything outside the world as solid.

**Generation.** `world_generate(seed)` (`gen.c`) rebuilds every block in place from the seed, keeping the chunks' GL buffers. Air is where two Perlin fields are both near zero, which makes winding tunnels through about 12% of the volume (`WORM_BAND` sets it). Rock type comes from `gen_tier_at`, a function of position and `wrld.seed` only; agate has no tier of its own, so ask `gen_tier_at`. The world's six outer layers are `BOUNDARY`. The machine room at the world's centre is pinned: probes and captures rely on its coordinates (constants at the top of `gen.c`). It's always in soft rock, and four random-walk tunnels lead out of it. They never carve the machine or the room's floor.

**Meshing and upload.** For a solid block, `chunk_mesh` emits a face only where `world_solid_at` says the neighbour isn't solid. That works across chunk borders and leaves out the world's outer faces. `LAMP` and `CACHE` cells emit all six faces of a small cube centred in the cell (half-size 0.15 and 0.25). Each vertex is 8 floats (`VERTEX_FLOATS`): the chunk-local position, the normal and the atlas UV. The chunk origin goes to the `chunk_offset` uniform once per draw. `chunk_upload` creates the chunk's VAO/VBO on first use, reuses them after that, and frees the CPU copy of the mesh, so `mesh` is empty between rebuilds and `vertex_count` is what gets drawn.

**Light.** `light.c` keeps block light (levels 0–15) in three CPU grids the size of the world, with no GL: `LIGHT_FIXED` (placed `LAMP` blocks, `LAMP_LEVEL`), `LIGHT_GREEN` (the machine, `MACHINE_LEVEL` at `wrld.machine_light` while `has_machine` is set) and `LIGHT_PLAYER` (the carried lamp, set with `light_set_player`). Light spreads through non-solid cells and loses one level per step; solid cells hold 0. `light_claimed` is the brighter of the first two and never counts the player's lamp. Call `light_init` once the grids are needed, and `light_rebuild_all` after generating or loading a world or moving the machine light. After every `world_set_block`, call `light_block_changed`: it recomputes all three channels within 15 blocks of the change, which is further than any light reaches. The grids are laid out by `LIGHT_INDEX(x, y, z) = x + 512 * (y + 64 * z)`, the order a 3D texture upload expects. `light_take_dirty` returns the inclusive box covering every change since the last call.

**Light texture.** `light_gl.c` copies the grids into one 512×64×512 `GL_RG8` 3D texture with linear filtering: red is the brighter of `LIGHT_FIXED` and `LIGHT_PLAYER`, green is `LIGHT_GREEN`, and each level is stored times 17. `light_texture_init` uploads everything and reuses the texture on later calls, so call it again after replacing the world. `light_texture_sync` uploads the dirty box once per frame and is the only other caller of `light_take_dirty`. Two distant changes in one frame share one box, at worst the whole 32 MB.

**Atlas.** `assets/atlas.png` is 128×128 RGBA, drawn by `python3 tools/gen_atlas.py`; running it again overwrites any repainting by hand. CMake copies it into the bundle's Resources, and `atlas_load` exits if it's missing. UV (0, 0) is the top-left pixel and v grows downward. The layout:
- Top half: 16 px tiles, 8 per row. The tile of block `b` is `b - 1`, so the tiles follow the `block_type` enum from `SOFT`. A block shows its own tile on every face, except that `MACHINE_SCREEN` and `MACHINE_KEYS` show theirs only on the machine's front (+Z) and the `MACHINE_BODY` tile elsewhere (`face_tile` in `vx_meshing.c`). `atlas_tile_origin` gives a tile's UV. Tiles must be opaque: alpha 255 is lit, alpha 200 is emissive (drawn at full brightness).
- From y = 64: the font, ASCII 32–95 in 8×8 cells, 16 per row. Glyphs are 5×7, white on transparent, in columns 1–5 and rows 0–6 of the cell.
- Pixel (127, 63): opaque white, for drawing untextured shapes (`ATLAS_WHITE_UV` in `gfx.h`, `WHITE_TEXEL` in `gen_atlas.py`). It sits in the corner of the last tile, so that tile must stay unused.

Tiles touch each other, so the mesher insets UVs by 1/32 texel. Without that, rounding at face edges picks up pixels of the next tile.

**Editing.** `world_raycast` (Amanatides & Woo) returns the hit block and the entry face. To edit, call `world_set_block`, then re-mesh and re-upload every chunk that `world_affected_chunks` returns, then call `light_block_changed`. The affected chunks are the owning chunk plus any 6-neighbour chunk that meshes a face against the block, at most 3.

The rules live in `dig.c`, which is GL-free: it changes blocks and light, and `edit.c` re-meshes and uploads. `dig_step` runs every frame, so it must stay cheap. It adds progress while the button is held on one block, and returns `DIG_BROKE` when the block is gone. Hardness values are at the top of `dig.c`, tool speeds in `game.c`. Agate and caches can't be dug with a full pack. `place_block` holds the placement rules (an air cell inside the world, clear of the player), shared by `place_lamp` and the debug stone.

A `CACHE` block holds dropped mineral, and its units are in `caches`. Block and entry always exist together, so create and empty them only through `cache_drop` and `cache_take`. `cache_drop` picks the nearest air cell within 2 blocks on each axis, or returns false. Its caller must re-mesh around the returned cell. `world_generate` doesn't clear `caches`. `probes/probe_dig.c` covers all of this.

**Rendering.** `draw` binds the voxel program, sets the uniforms, binds the light texture to unit 1 and the atlas to unit 0 (left active), frustum-culls each chunk against its bounding box, and draws with depth testing and back-face culling on. It turns both on every frame but expects blending to be off already. The near plane must stay small (0.1). With 1.0, walls within reach were clipped, and culling then removed the back faces behind them, so the player saw through walls.

Block light is the only light. The voxel fragment shader samples the light texture level with the centre of the cell the face looks into, snapping to that centre along the normal only. For a full block that's the next cell; for the small `LAMP` and `CACHE` cubes it's their own. Along the face, filtering blends in the solid blocks beside it, which hold 0, and that darkens corners without separate ambient occlusion. The look is set by the constants at the top of the fragment shader in `shaders.c` (`WARM_STRENGTH`, `GREEN_LIGHT`, `AMBIENT`, `FALLOFF`), tuned against captures. Warm light flickers with the game time passed to `draw`, never wall clock, so captures stay deterministic. A capture with the eye inside rock is black: the carried lamp can't light from a solid block.

**UI.** `ui.c` batches flat rects and font text into one draw call: `ui_begin(px_w, px_h)`, then `ui_rect` and `ui_text` from back to front, then `ui_end(crt)`. Coordinates are window pixels (`window_pixel_size`) from the top left, and quad edges are rounded to whole pixels. Glyphs are crisp only at a whole-number `scale`. Text is drawn in uppercase, and characters that the font lacks leave a blank cell. `ui_end(1)` darkens every third pixel row for the CRT screens. `ui_end` sets the GL state it needs and turns blending off again afterwards.

**HUD.** `hud.c` draws the whole HUD through the batcher: fuel cells and the carried count at the bottom left, the crosshair, and the `DARK` meter only while fuel is empty and `dark` is below 1. It stays that small on purpose: the owner rejected an Infiniminer-style HUD. Its layout constants are in font pixels, scaled by `max(2, px_h / 270)`.

**Menus.** `menu.c` is GL-free and holds what the machine and pause screens say and do; `screen.c` draws them over the world as a green CRT. `menu_key` buys and sells by itself, but never closes the menu: it returns a `menu_action`, and `menu_act` in `main.c` is the one place that carries those out. Open a menu with `open_menu` in `main.c`, which also stops the dig in progress. While `menu.open` isn't `MENU_NONE`, the world takes no input: `player_update`, `edit_update` and `on_mouse_button` check it themselves. Gravity still applies. The Space press that closed a menu doesn't jump.

`menu_lines` returns the screen as text, at most 47 characters a line, in the font's characters. `screen.c` picks the largest whole scale up to `max(2, px_h / 240)` at which 47 columns and all the lines fit the window, and draws the title at double size once the machine is owned. A new tier in `game.c` needs a name in `menu.c`. `MINERAL_NAME` is at the top of `menu.c`. NEW GAME resets only `game` and the player so far, not the world or `caches`, and SAVE AND QUIT only quits. `probes/probe_menu.c` covers the menus and the player's side of input routing.

**Game rules.** `game.c` is GL-free and owns the `game` state (credits, stake, tiers, lamps, carried units, fuel, dark meter) and every rule on it: selling, buying, survival drain and refill, and the cost of losing. Prices, tier tables, rates and drain speeds are named constants at the top of `game.c`. `survival_step` clamps `dt` to 0.1 s so a frame hitch can't kill the player, and ignores `dt <= 0`. `probes/probe_game.c` covers it.

**Player.** The player is an axis-aligned box 0.6 wide and 1.8 tall, with the eye at 1.62. It moves one axis at a time in 1/240 s sub-steps and backs out of the first solid block each move enters, leaving a 0.001 gap. `on_ground` comes from probing just below the feet after each sub-step. Tuning constants are at the top of `player.c`. Flying is a debug aid: F toggles it (`player_toggle_flying`) only with `CAVEDIVE_DEBUG=1`, and `CAVEDIVE_CAMERA` starts in it.
