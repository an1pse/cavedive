#include <stdio.h>
#include "gfx.h"

static SDL_Window *window;
static SDL_GLContext context;
static int window_exit = 0;
static int pixel_width, pixel_height;

static void viewport_update(void) {
    SDL_GetWindowSizeInPixels(window, &pixel_width, &pixel_height);
    glViewport(0, 0, pixel_width, pixel_height);
}

extern int window_setup(void) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("Couldn't initialize SDL: %s\n", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif

    window = SDL_CreateWindow("cavedive", WIDTH, HEIGHT,
            SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    context = SDL_GL_CreateContext(window);
    if (!context) {
        SDL_Log("Couldn't create context: %s\n", SDL_GetError());
        return 1;
    }

    if (!SDL_SetWindowRelativeMouseMode(window, true)) {
        SDL_Log("Couldn't capture mouse: %s\n", SDL_GetError());
        return 1;
    }

    int version = gladLoadGL(SDL_GL_GetProcAddress);
    if (!version) {
        fprintf(stderr, "Couldn't load OpenGL\n");
        return 1;
    }
    printf("Loaded OpenGL %d.%d\n", GLAD_VERSION_MAJOR(version), GLAD_VERSION_MINOR(version));

    if (!SDL_GL_SetSwapInterval(1))
        SDL_Log("Couldn't enable vsync: %s\n", SDL_GetError());
    viewport_update();

    return 0;
}

extern void window_request_close(void) {
    window_exit = 1;
}

extern void event_poll(void) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_EVENT_QUIT:
                window_request_close();
                break;
            case SDL_EVENT_KEY_DOWN:
                if (!event.key.repeat)
                    on_key_down(event.key.scancode);
                break;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                on_focus_lost();
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                viewport_update();
                post_resize(pixel_width, pixel_height);
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                on_mouse_button(event.button.button);
                break;
            case SDL_EVENT_MOUSE_MOTION:
                camera.mouse_dx += event.motion.xrel;
                camera.mouse_dy += event.motion.yrel;
                break;
            default:
                break;
        }
    }
}

extern int window_should_close(void) {
    return window_exit;
}

extern float window_aspect(void) {
    return pixel_height > 0 ? (float)pixel_width / pixel_height : 1.0f;
}

extern void window_pixel_size(int *w, int *h) {
    *w = pixel_width;
    *h = pixel_height;
}

extern void timer_update(timer *timer) {
    timer->current_frame = GET_SECONDS;
    timer->delta_time = timer->current_frame - timer->last_frame;
    timer->last_frame = timer->current_frame;

    ++timer->fps_frames;
    float elapsed = timer->current_frame - timer->fps_window_start;
    if (elapsed >= 1.0f) {
        char title[64];
        snprintf(title, sizeof(title), "cavedive - %.0f fps", timer->fps_frames / elapsed);
        SDL_SetWindowTitle(window, title);
        timer->fps_window_start = timer->current_frame;
        timer->fps_frames = 0;
    }
}

extern void window_swap(void) {
    SDL_GL_SwapWindow(window);
}

extern void close_window(void) {
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
