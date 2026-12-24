#ifndef VIXX_H
#define VIXX_H

#include <math.h>
#include <stdint.h>
#include "winrend.h"
#include "mem.h"
#include "model_bounds.h" // generated: the world models' bounds and MODEL_GEM_STRIDE

#define CHUNK_SIZE 64
#define CHUNK_VOLUME (CHUNK_SIZE*CHUNK_SIZE*CHUNK_SIZE)
#define WORLD_SIZE 8
#define GRID_AREA (WORLD_SIZE*WORLD_SIZE)
#define WORLD_BLOCKS (WORLD_SIZE*CHUNK_SIZE)
#define WORLD_SEED 1337u

#define REACH 6.0f // how far the player can dig, place and aim
#define PLAYER_HALF_WIDTH 0.3f

// Mesh vertex: chunk-local position (3) + normal (3) + atlas UV (2).
#define VERTEX_FLOATS 8

// UV (0, 0) is the PNG's top-left corner, and v grows downward. Every u divides by ATLAS_W and every v by ATLAS_H.
#define ATLAS_W 256 // pixels
#define ATLAS_H 256
#define ATLAS_TILES_PER_ROW 8
#define ATLAS_TILE_TEXELS 16
#define ATLAS_TILE_U ((float)ATLAS_TILE_TEXELS / ATLAS_W) // a tile's size in UV units
#define ATLAS_TILE_V ((float)ATLAS_TILE_TEXELS / ATLAS_H)

static inline vec2s atlas_tile_origin(int tile) {
    return (vec2s){ tile % ATLAS_TILES_PER_ROW * ATLAS_TILE_U, tile / ATLAS_TILES_PER_ROW * ATLAS_TILE_V };
}

typedef uint8_t block_type;
enum {
    AIR, SOFT, STONE, HARD, AGATE_SOFT, BOUNDARY, LAMP, CACHE,
    MACHINE_BODY, MACHINE_SCREEN, MACHINE_PANEL, MACHINE_KEYS,
    AGATE_STONE, AGATE_HARD,
    // A wall ladder is named for the side its wall is on: LADDER_PX hugs a wall at +x.
    LADDER_PX, LADDER_NX, LADDER_PZ, LADDER_NZ, BRIDGE_X, BRIDGE_Z,
    BEACON, // tile 19; the coloured beacon tiles are 22 + colour
    BLOCK_COUNT
};

static inline bool block_is_wall_ladder(block_type b) { return b >= LADDER_PX && b <= LADDER_NZ; }
static inline bool block_is_bridge(block_type b) { return b == BRIDGE_X || b == BRIDGE_Z; }
static inline bool block_is_ladder(block_type b) { return block_is_wall_ladder(b) || block_is_bridge(b); }

static inline bool block_solid(block_type b) {
    return b != AIR && b != LAMP && b != CACHE && b != BEACON && !block_is_ladder(b);
}

static inline bool block_is_agate(block_type b) {
    return b == AGATE_SOFT || b == AGATE_STONE || b == AGATE_HARD;
}

// The hardness tier of rock, and of agate by the rock it sits in: 0 soft, 1 stone, 2 hard. -1 for any other block.
static inline int block_rock_tier(block_type b) {
    switch (b) {
    case SOFT:  case AGATE_SOFT:  return 0;
    case STONE: case AGATE_STONE: return 1;
    case HARD:  case AGATE_HARD:  return 2;
    default: return -1;
    }
}

// The kind of agate that sits in this rock; AIR if it isn't rock.
static inline block_type agate_for_rock(block_type rock) {
    switch (rock) {
    case SOFT:  return AGATE_SOFT;
    case STONE: return AGATE_STONE;
    case HARD:  return AGATE_HARD;
    default: return AIR;
    }
}

// The axis that a ladder's cells, and its rails, run along: 0 x, 1 y, 2 z.
static inline int ladder_axis(block_type b) { return b == BRIDGE_X ? 0 : b == BRIDGE_Z ? 2 : 1; }

// The faces of a cube, in the order that meshes and models list them. `right` and `up` are the texture's axes as seen from
// outside the cube, and right x up = normal.
static const struct { int normal[3], right[3], up[3]; } cube_faces[6] = {
    { { 0, 0, -1 }, { -1, 0,  0 }, { 0, 1,  0 } },
    { { 0, 0,  1 }, {  1, 0,  0 }, { 0, 1,  0 } },
    { { -1, 0, 0 }, {  0, 0,  1 }, { 0, 1,  0 } },
    { {  1, 0, 0 }, {  0, 0, -1 }, { 0, 1,  0 } },
    { { 0, -1, 0 }, {  1, 0,  0 }, { 0, 0,  1 } },
    { { 0,  1, 0 }, {  1, 0,  0 }, { 0, 0, -1 } },
};

// Two counter-clockwise triangles, as positions along (right, up).
static const int face_corners[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };

// The box a block is drawn as, relative to the centre of its cell. Aiming hits the same box. A lamp, a cache and a beacon are
// drawn as models, and take their bounds.
static inline void block_box(block_type b, float lo[3], float hi[3]) {
    const float panel = 0.5f - 2 / 16.0f, slab = 0.5f - 3 / 16.0f; // the inner sides of a wall ladder and a bridge
    for (int a = 0; a < 3; ++a) { lo[a] = -0.5f; hi[a] = 0.5f; }
    switch (b) {
    case LAMP:   lo[0] = MODEL_LAMP_LO_X;   lo[1] = MODEL_LAMP_LO_Y;   lo[2] = MODEL_LAMP_LO_Z;
                 hi[0] = MODEL_LAMP_HI_X;   hi[1] = MODEL_LAMP_HI_Y;   hi[2] = MODEL_LAMP_HI_Z;   break;
    case CACHE:  lo[0] = MODEL_CACHE_LO_X;  lo[1] = MODEL_CACHE_LO_Y;  lo[2] = MODEL_CACHE_LO_Z;
                 hi[0] = MODEL_CACHE_HI_X;  hi[1] = MODEL_CACHE_HI_Y;  hi[2] = MODEL_CACHE_HI_Z;  break;
    case BEACON: lo[0] = MODEL_BEACON_LO_X; lo[1] = MODEL_BEACON_LO_Y; lo[2] = MODEL_BEACON_LO_Z;
                 hi[0] = MODEL_BEACON_HI_X; hi[1] = MODEL_BEACON_HI_Y; hi[2] = MODEL_BEACON_HI_Z; break;
    case LADDER_PX: lo[0] = panel; break;
    case LADDER_NX: hi[0] = -panel; break;
    case LADDER_PZ: lo[2] = panel; break;
    case LADDER_NZ: hi[2] = -panel; break;
    case BRIDGE_X: case BRIDGE_Z: lo[1] = slab; break;
    default: break;
    }
}

// Blocks are centred on integer coordinates, so block i spans [i - 0.5, i + 0.5].
static inline int block_coord(float v) { return (int)floorf(v + 0.5f); }
static inline ivec3s block_containing(vec3s p) { return (ivec3s){ block_coord(p.x), block_coord(p.y), block_coord(p.z) }; }

#define BLOCK_INDEX(x, y, z) ((x) + CHUNK_SIZE * ((y) + CHUNK_SIZE * (z)))

typedef struct {
    vec3s min;
    vec3s max;
} vx_bounding_box;

typedef struct {
    float *items;
    size_t count;
    size_t capacity;
} vx_mesh;

// Box models, drawn from the generated data in models_data.h (tools/gen_models.py). Coordinates are in blocks. World models
// are relative to their cell's centre, with the floor at y = -0.5; the machine to the centre of the cell at
// wrld.machine_origin, spanning -0.5 to 2.5; held models stand in their own space, the body's back at the origin, pointing -z.
typedef enum { MODEL_LAMP, MODEL_CACHE, MODEL_BEACON, MODEL_MACHINE, MODEL_ROOM_LIGHT, // the held ones stay last and in order
               MODEL_DRILL0, MODEL_DRILL1, MODEL_DRILL2, MODEL_HELD_LAMP, MODEL_HELD_LADDER, MODEL_HELD_BEACON,
               MODEL_COUNT } model_id;
typedef enum { PART_BODY, PART_BIT, PART_GEM } model_part;
// Face order is that of cube_faces; uv is in atlas pixels (x0, y0, x1, y1).
typedef struct { float lo[3], hi[3]; uint16_t uv[6][4]; uint8_t part; } model_box;
typedef struct { const model_box *boxes; int count; float lo[3], hi[3]; } model_def;
extern const model_def MODELS[MODEL_COUNT];

// Writes one face of a box as 6 vertices. (u0, v0) is the texture's top left, as seen from outside the box.
extern void box_face(float *out, int face, const float lo[3], const float hi[3], float u0, float v0, float u1, float v1);
// Appends every face of every box of model m, moved by (x, y, z), to the mesh. PART_GEM faces take the art of beacon colour
// gem_colour (-1 counts as 0). Returns the vertices added.
extern int model_emit(vx_mesh *mesh, model_id m, int gem_colour, float x, float y, float z);
// The same for the boxes of one part of a held model: those of the drill's bit when bit is true, all the others when not.
extern int model_emit_bit(vx_mesh *mesh, model_id m, bool bit);

// Where the shader samples light for a point p on a face with normal n. With use_box, a p inside the box (lo, hi) moves along n to
// the box's face on that side; the shader's step past that face then lands in the cell outside. Otherwise p stays.
extern vec3s light_sample_point(vec3s p, vec3s n, bool use_box, vec3s box_lo, vec3s box_hi);

// The matrix of the held pass for this model in a window of this aspect, with a pose's dx and dy (units of HELD_OFFSET_NDC) applied.
// At rest, a held model's axis (x = y = 0, pointing -z) meets the crosshair's ray held_aim_dist blocks from its origin.
extern float held_aim_dist(model_id m); // longer than the model, so its tip stops short of the crosshair
extern mat4s held_mvp(model_id m, float aspect, float dx, float dy);

// The Severance Blade, TheWiseHedgehog's pixel art (assets/CREDITS.md) held in the left hand (blade_gl.c draws it).
// A mesh from a picture: one cube per pixel with alpha >= 128, one pixel thick, faces between two filled pixels left out.
// The picture is one unit tall, centred across, with its bottom row at y = 0. Returns the vertices added.
extern int sprite_extrude(vx_mesh *mesh, const uint8_t *rgba, int w, int h);
// Corners of the blade's picture, which lies across it: the tip at the top left, the grip's end at the bottom right.
#define BLADE_TIP ((vec3s){ -0.5f, 1.0f, 0.0f })
#define BLADE_END ((vec3s){ 0.5f, 0.0f, 0.0f })
// As held_mvp, for that mesh. swing: 0 at rest .. 1 at the end of the arc, both the rest pose.
extern mat4s blade_mvp(float aspect, float dx, float dy, float swing);

typedef struct {
    block_type blocks[CHUNK_VOLUME];
    vx_mesh mesh; // CPU-side vertices; released once uploaded
    vx_bounding_box bounding_box;
    GLuint VAO, VBO;
    GLsizei vertex_count;
    vec3s chunk_pos; // world position of block (0, 0, 0)
} vx_chunk;

// The machine room's ceiling lights: part of the room like the machine's own light, not blocks.
#define ROOM_LIGHTS 9
#define ROOM_LIGHT_LEVEL 15

typedef struct {
    vx_chunk *chunks; // GRID_AREA chunks, indexed cz * WORLD_SIZE + cx
    uint32_t seed;
    int machine_origin[3]; // lowest corner block
    int machine_light[3];  // air cell the machine's light comes from
    int room_min[3], room_max[3];    // the machine room's air, inclusive
    int room_lights[ROOM_LIGHTS][3]; // cells the ceiling lights shine from
    bool has_machine;
} vx_world;

typedef struct { int32_t index; uint8_t type; } world_edit; // index as in LIGHT_INDEX

typedef struct {
    world_edit *items;
    size_t count;
    size_t capacity;
} world_edit_list;

typedef struct {
    bool hit;
    int block[3];  // world coordinates of the block the ray hit, not always a solid one
    int normal[3]; // face the ray entered through; zero if the ray started inside its box
} voxel_hit;

typedef struct {
    vec3s position; // centre of the feet
    vec3s velocity;
    bool on_ground;
    bool flying;
    bool jumped_off; // rising from a jump off a ladder, still in its cells: until the player leaves them or falls, it doesn't hold
    bool crouched;   // by Shift, held or toggled
    bool crouch_on;  // toggled down; only with settings.toggle_crouch
    float crouch;    // 0 standing .. 1 fully down; moves over CROUCH_TIME
    bool jumped, landed; // in the last player_drive
    float fell;      // blocks from the top of the last fall or jump to where it landed; valid when landed
    float peak;      // the highest the feet have been since something last held them
} player_state;

typedef struct { float forward, strafe; bool jump, crouch; } player_input; // forward: W = 1, S = -1

#define NOISE_WALK 10.0f
#define NOISE_JUMP 14.0f
#define NOISE_DRILL 18.0f

// LIGHT_FIXED: placed lamps. LIGHT_GREEN: the machine. LIGHT_PLAYER: the lantern or the lamp in hand.
typedef enum { LIGHT_FIXED, LIGHT_GREEN, LIGHT_PLAYER, LIGHT_CHANNELS } light_channel;

#define LIGHT_INDEX(x, y, z) ((x) + WORLD_BLOCKS * ((y) + CHUNK_SIZE * (z)))

// The inverse of LIGHT_INDEX. Inline, because spreading light does this for every cell.
static inline void cell_from_index(uint32_t index, int cell[3]) {
    cell[0] = index % WORLD_BLOCKS;
    cell[1] = index / WORLD_BLOCKS % CHUNK_SIZE;
    cell[2] = index / (WORLD_BLOCKS * CHUNK_SIZE);
}

#define LAMP_LEVEL 14 // placed
#define HELD_LAMP_LEVEL 10
#define LANTERN_LEVEL 15
#define MACHINE_LEVEL 11
#define CLAIM_LEVEL 8 // light_claimed at or above this is safe territory

// How light looks. The voxel shader is built from these same numbers, and light_tint_at follows its maths.
// Plain literals only: they are pasted into the shader's source.
#define WARM_STRENGTH 3.5f
#define WARM_GREEN_DIM 0.55f // warm light's green and blue beside a red of 1: when dim, and what full brightness adds
#define WARM_GREEN_RISE 0.33f
#define WARM_BLUE_DIM 0.25f
#define WARM_BLUE_RISE 0.45f
#define GREEN_LIGHT_R 0.65f
#define GREEN_LIGHT_G 2.1f
#define GREEN_LIGHT_B 0.95f
#define AMBIENT_R 0.018f
#define AMBIENT_G 0.02f
#define AMBIENT_B 0.03f
#define FALLOFF 0.87f // brightness kept per level lost

// How many tiers each upgrade has. The numbers are in game.c, and the names of tools in menu.c.
#define TOOL_TIERS 3
#define PACK_TIERS 4

#define SPECTERS_WILD 60
#define SPECTERS_PER_CACHE_MAX 5

typedef enum { HELD_TOOL, HELD_LAMP, HELD_LADDER, HELD_BEACON } held_item;

typedef struct {
    int credits, stake; // stake: percent of the machine owned, 0..100
    int tool_tier;
    bool has_lantern; // worn, and lit while there is fuel
    int pack_tier;
    int lamps; // placeable lamps in stock, the one in hand included
    held_item held; // HELD_LAMP only while lamps > 0, HELD_LADDER only while ladders > 0, HELD_BEACON only while beacons > 0
    int carried;
    float fuel; // seconds of lantern left
    float dark; // 1 full .. 0 lost
    bool machine_owned;
    float game_time;
    int ladders; // placeable ladders in stock, the one in hand included
    int beacons; // placeable beacons in stock, the one in hand included
    int specters_left; // wild ones that the blade hasn't killed, 0..SPECTERS_WILD
    bool has_blade;
} game_state;

typedef struct {
    int target[3];
    float progress; // 0..1
    bool active;
} dig_state;

typedef enum { DIG_NONE, DIG_PROGRESS, DIG_BROKE } dig_result;

#define BOB_RATE 2.2f // radians of the held item's bob per metre walked
#define STRIDE (PI / BOB_RATE) // metres between footsteps: the held item's bob is at its lowest once a stride

// What the crosshair shows: how the dig goes while the button is held on a block, or with a ladder in hand whether one fits.
typedef enum { CROSSHAIR_IDLE, CROSSHAIR_DIGGING, CROSSHAIR_BLOCKED } crosshair_kind;

typedef struct {
    crosshair_kind kind;
    float progress; // 0..1, while digging
} crosshair_state;

// Where the model of what is in hand is drawn, in units of HELD_OFFSET_NDC (model.c) from its rest. dy is never
// negative: down is positive. `sprite` is the model: 0 to 2 the drills by tier, 3 the lamp, 4 the ladder, 5 the beacon, so
// MODEL_DRILL0 + sprite is its model_id. `spin` is how far the drill's bit has turned, in degrees from 0 to 360.
typedef struct { float dx, dy; int sprite; float spin; } held_pose;

// At rest, with nothing under way, only `shown` is set: to held_sprite.
typedef struct {
    int shown;      // the model on the screen, the old one until it has dropped out of sight
    float switch_t; // seconds left of a switch
    float walked;   // metres into the current bob
    float spin;     // degrees the bit has turned, from 0 to 360; it keeps its angle while the drill is still
} held_anim;

typedef struct {
    int pos[3];
    int units;
    int specters; // still to be killed at this cache, 0..SPECTERS_PER_CACHE_MAX
} mineral_cache;

typedef struct {
    mineral_cache *items;
    size_t count;
    size_t capacity;
} mineral_cache_list;

#define LADDER_MAX 8 // cells
#define LADDER_MAX_CHUNKS 4 // the most that ladder_affected_chunks returns

typedef enum { LADDER_NONE, LADDER_UP, LADDER_DOWN, LADDER_ACROSS } ladder_form;

// A ladder's cells run from its start towards +y, or for a bridge towards +x or +z.
typedef struct { ladder_form form; block_type type; int start[3]; int length; } ladder_plan;
typedef struct { int start[3]; block_type type; int length; } ladder_record;

typedef struct {
    ladder_record *items;
    size_t count;
    size_t capacity;
} ladder_list;

#define BEACON_MAX 6
#define BEACON_COST 50
// Colour index i is drawn with atlas tile 22 + i.
static const uint8_t BEACON_RGB[BEACON_MAX][3] = {
    { 230, 80, 200 }, { 80, 220, 230 }, { 240, 220, 70 }, { 150, 110, 255 }, { 240, 240, 240 }, { 255, 120, 90 } };

typedef struct { int pos[3]; int colour; } placed_beacon;

typedef struct {
    placed_beacon *items;
    size_t count;
    size_t capacity;
} beacon_list;

// Distance and the way through open cells, for bodies 1 wide and 2 high (flood.c). A cell (x, y, z) is the body's lower one.
#define FLOOD_RADIUS 24
#define FLOOD_NONE 255
typedef struct flood flood; // distances from one cell, up to FLOOD_RADIUS steps to the 6 neighbours

#define FONT_CELL 8       // atlas pixels, and the width and height of a character at scale 1
#define MENU_COLS 48      // a line's characters, terminator included
#define MENU_MAX_LINES 20 // at least as many as any screen has

typedef enum { MENU_NONE, MENU_MACHINE, MENU_PAUSE, MENU_SETTINGS } menu_kind; // the settings are a page of the pause menu
typedef enum { ACT_NONE, ACT_CLOSE, ACT_SAVE_QUIT, ACT_NEW_GAME, ACT_SAVE_SETTINGS } menu_action;

// How the machine takes the last thing done at its screen.
typedef enum { MOOD_NONE, MOOD_REFUSED, MOOD_SOLD } menu_mood;

typedef struct {
    menu_kind open;
    int selected;
    bool confirming; // NEW GAME was pressed once
    bool spared;     // the machine gave a free lamp as its screen opened
    int clicked;     // 1 + the item last clicked on this page; 0 for none
    vec2s clicked_at; // the pixel, valid with clicked
    bool dragging;   // the selected slider follows the pointer
    // What follows only shows, and menu_step moves it on.
    float time;      // seconds since this page opened
    float gaze;      // the item that the machine's eyes are on, between two of them while they move
    menu_mood mood;
    float mood_time; // seconds since the mood began
    int sold;        // units, with MOOD_SOLD
    float shutting;  // seconds until the eyes are shut, once the machine's screen has closed
    float shut_from; // how open they were then
} menu_state;

typedef struct { int x, y, w, h; } menu_box; // in pixels

// Where a screen's parts are, for drawing and for the pointer.
typedef struct {
    int scale;       // screen pixels per font pixel
    int lines, first; // how many menu_lines gives, and the line of the first item
    int text_x;      // the left edge of every line's text
    int text_dy;     // from the top of an item's box to its text
    menu_box frame;  // everything but the hood's sides
    menu_box line[MENU_MAX_LINES];
    menu_box pack;   // the machine's: the carried agate, under SELL
} menu_layout;

#define MENU_SLOT_CELLS 20 // a slider's length in characters

#define SETTING_STEP 5
#define FOV_MIN 40
#define FOV_MAX 90
// The player's preferences. They outlive the save, in a file of their own.
typedef struct {
    int volume;         // percent
    bool toggle_crouch; // a press of Shift crouches until the next, instead of holding it
    int fov;            // degrees, vertical
} game_settings;

typedef enum { ECON_TOOL, ECON_LANTERN, ECON_PACK, ECON_LAMP, ECON_LADDER, ECON_BEACON, ECON_BLADE, ECON_STAKE } econ_kind;

extern vx_world wrld;
extern world_edit_list world_edits; // every player edit since world_generate, in order
extern player_state player;
extern game_state game;
extern mineral_cache_list caches; // one entry per CACHE block
extern ladder_list placed_ladders; // every ladder cell is in exactly one
extern beacon_list placed_beacons; // one entry per BEACON cell
extern menu_state menu; // while one is open, the world takes no input
extern game_settings settings; // the defaults until settings_read

extern void world_generate(uint32_t seed);
extern vec3s world_spawn_point(void);
extern int gen_tier_at(int x, int y, int z);
extern bool gen_pinned(int x, int y, int z); // boundary rock or the machine, whatever the seed

extern void world_init_chunks(void);
extern void world_fill(block_type b);
extern bool block_is_machine(block_type b);
extern block_type world_get_block(int x, int y, int z);
extern bool world_solid_at(int x, int y, int z); // everything outside the world is solid
extern bool world_blocks_player(int x, int y, int z); // world_solid_at, or a bridge: what the player collides with and stands on
extern bool world_free_at(int x, int y, int z); // air inside the world
extern bool world_in_room(int x, int y, int z); // in the box of the machine room; false without a machine
extern bool world_write_block(int x, int y, int z, block_type block); // generation and save loading, never a player edit
extern bool world_set_block(int x, int y, int z, block_type block); // a player edit, kept in world_edits
extern voxel_hit world_raycast(vec3s origin, vec3s dir, float max_dist); // lamps, caches and ladders only where they're drawn
extern voxel_hit world_raycast_solid(vec3s origin, vec3s dir, float max_dist); // sees through lamps, caches and ladders
extern size_t world_affected_chunks(int x, int z, vx_chunk *out[3]);

extern void light_init(void); // dark grids, no player source; follow with light_rebuild_all
extern void light_rebuild_all(void);
extern void light_block_changed(int x, int y, int z); // call after every world_set_block
extern void light_set_player(int x, int y, int z, uint8_t level); // level 0 turns it off
extern uint8_t light_get(light_channel ch, int x, int y, int z);
extern uint8_t light_claimed(int x, int y, int z); // never counts the player's own light, lantern or lamp in hand
extern bool territory_claimed(int x, int y, int z); // safe ground: the whole machine room, or light_claimed at CLAIM_LEVEL or above
extern bool light_take_dirty(int lo[3], int hi[3]); // inclusive box of changes since the last call
extern float light_flicker(float game_time); // what warm light's brightness is multiplied by, around 1
extern vec3s light_tint_at(int x, int y, int z, float flicker); // what the voxel shader multiplies a texel by; can exceed 1

extern bool body_fits(int x, int y, int z); // neither this cell nor the one above stops the player (world_blocks_player)
// A goal where a body doesn't fit moves to the nearest cell within 2 where it does, below first; with none, every distance is
// FLOOD_NONE. From a pool of 8: valid until 8 other goals have been asked for. Asking again refills it after a player's edit.
extern const flood *flood_to(const int goal[3]);
extern bool flood_ready(const int goal[3]); // flood_to would answer from the pool, without filling
extern int flood_dist(const flood *f, int x, int y, int z); // steps to the goal; FLOOD_NONE if further or cut off
extern bool flood_next(const flood *f, const int at[3], int out[3]); // a neighbour one step nearer; false at the goal or off the flood
// Which bodies are joined to `from`, over the whole world. Also empties the flood pool: generating and loading write blocks
// without logging edits, so call it after either. Digging only joins more cells.
// It takes some 56 ms, so only specters_reset calls it, and flood pointers from before it are no longer valid.
extern void reach_fill(const int from[3]);
extern bool reach_has(int x, int y, int z); // as of the last reach_fill
extern bool reach_pick(uint32_t r, int out[3]); // the r'th of the reached cells, counting around; false if there are none

// Specters (specter.c): blind, hunting by sound. A specter's cell is the lower of the two its body is in.
typedef enum { SPECTER_CALM, SPECTER_HUNTING, SPECTER_SEARCHING, SPECTER_CALLED, SPECTER_DYING } specter_mood;
typedef enum { BY_DRILL, BY_BLADE, BY_LIGHT, BY_ROOM } specter_end;
#define SPECTER_HALF_WIDTH 0.3f
#define SPECTER_HEIGHT 1.9f
#define BURN_TIME 4.0f    // seconds of light that destroy one
#define DYING_SHOWN 0.8f  // seconds an entry stays after it died
#define BURNT_SHOWN 1.6f  // the same after burning away, which is slower
typedef struct {
    vec3s position;      // centre of the body's foot, like the player's
    float yaw;           // degrees, as the camera's
    specter_mood mood;
    float anger;         // eased over 0.33 s toward 0 when calm and 1 when hunting, called or searching: only for its look and sound
    float burn;          // seconds of light taken, 0..4
    float lunge;         // 0 at rest .. 1 at the moment of the hit
    float dying;         // seconds since it died
    bool wild;           // counts toward game.specters_left
    int home[3];         // its cache's cell, when not wild
    uint32_t seed;       // its own look, and no other's
    bool held;           // a capture's: stays just as it was put
    bool death_heard;    // sound_events.c's: its death has been played, or passed over
    // private to specter.c after this
    int to[3], from[3];  // the cell it is making for, and the one it drifted out of
    int goal[3];         // where it last heard something, or was called to
    int stop[3];         // with no way through to the goal, the nearest point it can reach, as of stop_edits
    size_t stop_edits;
    bool stopped;
    int post[3];         // where it gathered; it stays near while `posted`
    bool posted, lunging;
    float silent, waited, pause, retry, rest, swing;
} specter;
typedef struct { specter *items; size_t count, capacity; } specter_list;
extern specter_list specters;
// The player's feet, player_noise, and combat_drilled.
typedef struct { float dt; vec3s feet; float noise; uint32_t drilled; } specter_frame;

// Places game.specters_left wild ones afresh, none near `player`. Calls reach_fill, so the light must be in place.
extern void specters_reset(uint32_t seed, vec3s player);
extern void specters_clear(void); // none, and none come: captures
extern specter *specter_add(vec3s at, specter_mood mood); // a wild one, for probes and captures; valid until another is made
// The debug aid's: a calm one 12 steps from `feet` in the dark where no living one is, the most `front`ward, that
// specters_left doesn't count. False if there is no such cell.
extern bool specter_debug_place(vec3s feet, vec3s front);
extern int specters_update(const specter_frame *f);       // hits landed on the player in this step: 0 or 1
// Counts, returns and calls; the entry goes on dying for a while. Indices change only in specters_update.
extern void specter_kill(size_t i, specter_end by);
extern void specters_calm(void); // after a loss
extern bool specters_guard(int x, int y, int z); // a living one is within 4 blocks of this block

// Killing them (combat.c): the drill and its heat, and the blade.
#define COMBAT_REACH 3.0f
#define OVERHEAT_TIME 20.0f // seconds an overheated drill neither digs nor kills
#define SWING_TIME 0.35f    // seconds of one swing of the blade
// The index of the nearest living one whose body the look (a unit vector) meets within reach, nothing solid nearer; -1. The
// one with the seed `keep` comes before a nearer one, so that the drill holds its target; 0 for none.
extern int specter_aimed(vec3s eye, vec3s front, float reach, int keep);
// target: the seed of the one being drilled, 0 for none, since indices change. hot: seconds of overheating left; swing: seconds
// of the blade's swing left; tier: the drill that the heat is in.
// swing_held: the swing stands still, for captures.
typedef struct { int target; float progress, off_target, hot, since_kill, swing; int streak, tier; bool swing_held; } combat_state;
extern combat_state combat;
typedef enum { FIGHT_NONE, FIGHT_DRILLING, FIGHT_KILLED, FIGHT_OVERHEATED } fight_result; // overheating kills too
extern void combat_reset(void);
extern void combat_step(const game_state *g, float dt); // time passing: heat, streak, swing; a new tool tier cools it
extern void combat_cancel_fight(void); // a part-done fight starts over
extern uint32_t combat_drilled(void);  // the seed of the specter the drill is on, 0 for none or in the grace of a slip
// FIGHT_DRILLING also while the aim is off the target within its grace.
extern fight_result drill_fight(const game_state *g, int aimed, bool held, float dt); // `aimed` as from specter_aimed
extern int blade_strike(game_state *g, int aimed); // agate paid, or -1 if nothing was struck; starts the swing unless one is under way

// The ringed shroud (specter_shape.c): its cubes and orbs, about the foot of the body, y up and the front towards +z.
typedef enum { SHROUD_BODY, SHROUD_LEFT_ARM, SHROUD_RIGHT_ARM, SHROUD_HEM, SHROUD_STRAND } shroud_part;
// edge: 0 inside .. 1 loose; h, k: random. along: down an arm, the hem or a strand. On a strand, h is shared by the whole
// strand and k is how far below its root the cube hangs.
typedef struct { vec3s at; float size, edge, h, k, along; uint8_t part; } shroud_cube;
#define SHROUD_MAX_CUBES 1200
extern int shroud_build(shroud_cube out[], int max); // the same every time; how many there are
typedef struct { vec3s at; float radius; } shroud_orb;
#define SHROUD_ORBS 13 // 5 inside, 8 in the ring
extern void shroud_orbs(float time, float anger, uint32_t seed, shroud_orb out[SHROUD_ORBS]);

extern void chunk_mesh(vx_chunk *chunk);
extern void chunk_mesh_release(vx_chunk *chunk); // empties chunk->mesh and keeps its buffer for the next chunk_mesh

extern void game_new(game_state *g); // one lamp, in hand; dark full, every wild specter left, everything else zero
extern int econ_rate_hundredths(int stake); // what a carried unit sells for, in hundredths of a credit
extern int econ_sale_total(const game_state *g); // credits for all carried units, rounded down once
extern int econ_stake_cost(int stake); // price of the next percent
extern bool econ_sell(game_state *g);
extern bool econ_buy_stake(game_state *g);
extern bool econ_buy_tool(game_state *g);
extern bool econ_buy_lantern(game_state *g); // it comes full
extern bool econ_buy_pack(game_state *g);
extern bool econ_buy_lamp(game_state *g);
extern bool econ_buy_ladder(game_state *g);
extern bool econ_buy_beacon(game_state *g);
extern bool econ_buy_blade(game_state *g); // once
extern int stake_bonus(int stake); // the specters that gather at a cache, and the agate that a blade kill pays
extern int econ_next_cost(econ_kind kind, const game_state *g); // -1 when maxed
extern bool game_valid(const game_state *g); // a state that play can reach; loading accepts no other
extern int game_capacity(const game_state *g);
extern float game_fuel_max(const game_state *g); // 0 without the lantern
extern int game_light_level(const game_state *g); // what the player shines with, 0 for nothing
extern bool game_select(game_state *g, held_item h); // false if there is no lamp, ladder or beacon to take in hand
extern void game_toggle_held(game_state *g);
extern bool game_lifeline(game_state *g); // a free lamp for a player with none and too poor to buy one
extern float game_tool_speed(const game_state *g);
extern float dark_letter_lit(float dark, int letter); // how much of the word DARK's letter 0 to 3 is lit, 0 to 1
extern void survival_hit(game_state *g); // a specter's: a quarter of the dark meter
// `hurt`: hit a moment ago, so claimed ground doesn't refill.
extern void survival_step(game_state *g, bool claimed, bool hurt, float dt);
extern bool survival_lost(const game_state *g);
extern int game_apply_loss(game_state *g); // returns the carried units dropped

extern int held_sprite(const game_state *g); // what is in hand, as in held_pose
extern float held_bob(const held_anim *a); // the walking part of a pose's dy, as of the last held_step
// Moves the model of what is in hand one frame on. `walked` is the metres covered on the ground in this frame.
extern held_pose held_step(held_anim *a, const game_state *g, float walked, bool digging, float dt);

extern float dig_hardness(int x, int y, int z); // seconds at tool speed 1; negative if undiggable
extern int dig_required_tier(int x, int y, int z);
// The functions below change blocks and light. The caller re-meshes the chunks around the change.
extern dig_result dig_step(dig_state *d, game_state *g, const voxel_hit *hit, bool held, float dt);
extern crosshair_kind dig_crosshair(const game_state *g, const voxel_hit *hit, bool held); // ask before dig_step, which may remove the block
extern bool place_target(const voxel_hit *hit, int out[3]); // the cell place_block would fill; false if it would fill none
extern bool place_block(const voxel_hit *hit, block_type b); // only into air inside the world, clear of the player
extern bool place_lamp(game_state *g, const voxel_hit *hit); // the last one leaves the tool in hand
extern bool spawn_floor_mend(int out[3]); // puts rock back under the spawn point if there is only air, and returns where
extern bool cache_drop(int x, int y, int z, int units, int out[3]); // into the nearest air cell, returned in out
extern mineral_cache *cache_at(const int at[3]); // NULL if none; dropping and taking make it invalid
extern int cache_take(int x, int y, int z, int max_units); // units taken; an emptied cache disappears
// Losing: the machine takes its fee, the spawn point gets its floor back, and what was carried stays in a cache where the player
// fell. Returns how many cells changed, for the caller to re-mesh around.
extern int loss_settle(game_state *g, const int fell[3], int changed[2][3]);

// What a right click would place, from the eye, the look (a unit vector) and the player's feet. LADDER_NONE if nothing fits.
extern ladder_plan ladder_plan_for(vec3s eye, vec3s front, vec3s feet);
// Like digging, these two change blocks and light, and the caller re-meshes.
extern bool ladder_place(game_state *g, const ladder_plan *p); // the last one leaves the tool in hand
extern bool ladder_take(game_state *g, int x, int y, int z); // the whole ladder that this cell is part of
extern void ladder_cell(const ladder_record *r, int i, int out[3]);
extern const ladder_record *ladder_at(int x, int y, int z); // NULL if none; placing and taking make it invalid
// Every chunk to mesh again once this ladder is placed or taken, each listed once.
extern size_t ladder_affected_chunks(const ladder_record *r, vx_chunk *out[LADDER_MAX_CHUNKS]);
extern bool ladders_consistent(void); // records and ladder cells match; scans the whole world

// Beacons, like ladders, change blocks and light and the caller re-meshes. Each cell has exactly one entry in placed_beacons.
extern int beacon_colour_at(int x, int y, int z); // -1 if no entry
extern bool beacon_can_place(const game_state *g, const voxel_hit *hit); // stock, fewer than BEACON_MAX placed, and a free cell
extern bool beacon_place(game_state *g, const voxel_hit *hit); // takes the lowest free colour; the last one leaves the tool in hand
extern bool beacon_take(game_state *g, int x, int y, int z); // removes the cell and its entry, and puts the beacon back in stock
extern bool beacons_consistent(void); // entries and BEACON cells match, colours distinct; scans the whole world

// The compass: where the machine and each beacon lie across the view. North is -z, bearings run clockwise from north,
// and the heading is yaw + 90. The HUD only draws what these return.
#define COMPASS_SPAN 90.0f // degrees either side of the heading
#define COMPASS_PIN 84.0f // beyond this, a target is pinned at that end
#define COMPASS_VERTICAL 3.0f // blocks above or below the eye before the arrow shows
typedef enum { MARK_MACHINE, MARK_BEACON } compass_mark_kind;
typedef struct {
    compass_mark_kind kind;
    int colour; // beacons: 0..5
    float offset; // -1 left end .. 0 centre .. 1 right end: rel / COMPASS_SPAN, clamped to +-COMPASS_PIN / COMPASS_SPAN
    bool pinned; // |rel| > COMPASS_PIN
    int vertical; // 1 above, -1 below, 0 neither
} compass_mark;
extern float compass_heading(float yaw_deg); // 0..360, 0 = north
extern int compass_marks(vec3s eye, float yaw_deg, compass_mark out[], int max); // the machine first (if there is one), then beacons in list order

// Replaces the file at `path` in one step. On failure it is left as it was, and the reason goes to stderr.
extern bool save_write(const char *path, vec3s feet, float yaw, float pitch);
// Replaces the world, its edits and light, `game`, `caches`, `placed_ladders` and `placed_beacons`; light_init must have run. False changes nothing.
extern bool save_read(const char *path, vec3s *feet, float *yaw, float *pitch);
// Whether save_read would accept the file. Only probe_save needs it: a real load rebuilds the world, which is slow.
extern bool save_valid(const char *path);

extern void menu_open(menu_state *m, menu_kind k, game_state *g); // the machine also refills the fuel and may spare a lamp
// Buys and sells by itself. The rest is returned for the caller to do, closing the menu included.
extern menu_action menu_key(menu_state *m, game_state *g, SDL_Scancode key);
// Returns the line count, at most max. The selected item is on line *highlight.
extern int menu_lines(const menu_state *m, const game_state *g, char lines[][MENU_COLS], int max, int *highlight);
extern menu_layout menu_layout_for(const menu_state *m, const game_state *g, int px_w, int px_h);
extern menu_box menu_slot(const menu_layout *l, int line); // of the slider on that line
extern void menu_step(menu_state *m, float dt); // once a frame, open or not
extern void menu_shut(menu_state *m); // closes the menu
extern float menu_eyes(const menu_state *m); // how open the machine's eyes are: 0 shut, 1 open, above 1 wide
extern int menu_pack_shown(const menu_state *m, const game_state *g); // units in the pack; one just sold empties bit by bit
extern vec2s menu_spot(const menu_state *m, const game_state *g, int px_w, int px_h); // the middle of the selected row
// The pointer moved to `at`, in pixels; held: with the left button down.
extern void menu_point(menu_state *m, const game_state *g, vec2s at, bool held, int px_w, int px_h);
// The left button went down. again: soon after the last time, as in a double-click. Returns what menu_key returns.
extern menu_action menu_click(menu_state *m, game_state *g, vec2s at, bool again, int px_w, int px_h);

extern void settings_read(const char *path); // what is missing or damaged there gets its default
extern bool settings_write(const char *path);

extern void edit_update(float dt);
extern void edit_cancel_dig(void);
extern crosshair_state edit_crosshair(void); // as of the last edit_update
typedef struct {
    dig_result result;
    int target[3];
    int tier;      // the rock tier of the target before it was dug, -1 if it isn't rock
    bool button;   // the dig button is down
    bool in_reach; // the crosshair is on a block within REACH
    bool refused;  // red crosshair on a press: a specter guards the block, whatever is in hand; or the drill in hand is hot,
                   // or can't dig it: too hard, or agate with a full pack
    fight_result fight; // what the drill did to a specter in this frame
} dig_report;
extern dig_report edit_dig_report(void); // as of the last edit_update; meaningless while a menu is open
extern bool edit_aims_at_machine(void); // a machine block is under the crosshair, within reach

extern bool debug_enabled(void); // CAVEDIVE_DEBUG=1
extern void player_spawn(vec3s feet);
extern void player_place_eye(vec3s eye);
extern void player_update(float dt);
extern void player_drive(player_input in, float dt); // walking and climbing: what player_update does with the keys, unless flying
extern void player_physics(float dt); // moves the player as no input would, at the velocity it has
// How far off the player is heard this frame, in blocks; 0 for silent. walked and climbed are blocks moved in this frame.
extern float player_noise(const player_state *p, float walked, float climbed, float dt, bool drilling);
extern bool player_on_ladder(void); // in a wall ladder's cell, or with the feet right on top of one
extern void player_crouch_pressed(void); // Shift went down, outside a menu
extern void player_toggle_flying(void); // only with the debug switch
extern bool player_overlaps_block(int x, int y, int z);

#endif // VIXX_H
