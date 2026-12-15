#include <math.h>
#include "vixx.h"

#define REACH 6.0f

static void chunk_rebuild_around(int x, int z) {
    vx_chunk *affected[3];
    size_t n = world_affected_chunks(x, z, affected);
    for (size_t i = 0; i < n; ++i) {
        chunk_mesh(affected[i]);
        chunk_upload(affected[i]);
    }
}

// Left click breaks the block under the crosshair; right click places one against the face it hit.
extern void on_mouse_button(Uint8 button) {
    voxel_hit hit = world_raycast(camera.position, camera.front, REACH);
    if (!hit.hit) return;

    int target[3] = { hit.block[0], hit.block[1], hit.block[2] };
    block_type value;
    if (button == SDL_BUTTON_LEFT) {
        value = AIR;
    } else if (button == SDL_BUTTON_RIGHT) {
        if (!hit.normal[0] && !hit.normal[1] && !hit.normal[2]) return;
        for (int i = 0; i < 3; ++i) target[i] += hit.normal[i];
        int eye[3] = { (int)floorf(camera.position.x + 0.5f), (int)floorf(camera.position.y + 0.5f), (int)floorf(camera.position.z + 0.5f) };
        if (target[0] == eye[0] && target[1] == eye[1] && target[2] == eye[2]) return;
        value = SOLID;
    } else {
        return;
    }

    if (world_set_block(target[0], target[1], target[2], value))
        chunk_rebuild_around(target[0], target[2]);
}
