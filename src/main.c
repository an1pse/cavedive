#include <stdio.h>
#include <stdlib.h>
#include "vixx.h"

const uint32_t max_fps = 60;
const uint32_t frame_delay = 1000 / max_fps;

// Debug aid: CAVEDIVE_SHOT=out.ppm saves the back buffer after a few frames and exits.
static void write_screenshot(const char *path) {
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    int w = vp[2], h = vp[3];
    unsigned char *pixels = malloc((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels);

    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); free(pixels); return; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = h - 1; y >= 0; --y)
        fwrite(pixels + (size_t)y * w * 3, 1, (size_t)w * 3, f);
    fclose(f);
    free(pixels);
}

int main(void) {
    const char *shot_path = getenv("CAVEDIVE_SHOT");
    int frame = 0;

    if (window_setup()) 
        return 1;

    shader_interface shader_interface = {0};
    camera_init();
    voxel_shader_create(&shader_interface);
    crosshair_init();
    
    printf("Building Chunks...\n");
    world_generate();
    printf("Meshing Chunks...\n");
    size_t vertex_count = 0;
    for (size_t i = 0; i < GRID_AREA; ++i) {
        chunk_mesh(&wrld.chunks[i]);
        vixx_mesh_buffer_create(&wrld.chunks[i]);
        vertex_count += wrld.chunks[i].vertex_count;
    }
    printf("Chunks Built! %zu vertices. Firing up world.\n", vertex_count);

    timer timer = {0};
    while (!window_should_close()) { 
        Uint32 start_frame = SDL_GetTicks();

        event_poll();
        timer_update(&timer);

        camera_move_speed_update(camera, timer);
        camera_move();
        camera_point();

        draw(&shader_interface);
        if (shot_path && ++frame == 30) {
            write_screenshot(shot_path);
            break;
        }
        window_swap();

        Uint32 end_frame = SDL_GetTicks() - start_frame;
        if (frame_delay > end_frame)
            SDL_Delay(frame_delay - end_frame);
    }

    close_window();
    return 0;
}
