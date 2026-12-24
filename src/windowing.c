#include <stdio.h>
#include "gfx.h"
#include "sound.h"

#define WHEEL_BURST_GAP (150 * SDL_NS_PER_MS) // wheel events closer together than this are one burst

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
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24); // the held models are drawn into the window's own framebuffer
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

// One swipe on a trackpad, or one spin of a smooth wheel, sends dozens of events and goes on by momentum.
// Such a burst is passed on once. Event times tell bursts apart, so a slow frame can't split or join them.
static void wheel_turned(const SDL_MouseWheelEvent *wheel) {
    static Uint64 last;
    static bool passed_on;
    if (wheel->timestamp >= last + WHEEL_BURST_GAP) passed_on = false;
    last = wheel->timestamp;
    float step = wheel->y;
    // macOS turns Shift + wheel into sideways scrolling, and crouching is Shift.
    if (step == 0 && (SDL_GetModState() & SDL_KMOD_SHIFT)) step = wheel->x;
    if (passed_on || step == 0) return;
    passed_on = true;
    on_mouse_wheel(step);
}

extern bool window_pointer_shown(void) {
    return !SDL_GetWindowRelativeMouseMode(window);
}

extern void window_show_pointer(vec2s at) {
    SDL_SetWindowRelativeMouseMode(window, false);
    if (!(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)) return; // the pointer is another app's
    const float density = SDL_GetWindowPixelDensity(window);
    SDL_WarpMouseInWindow(window, at.x / density, at.y / density);
}

extern void window_hide_pointer(void) {
    SDL_SetWindowRelativeMouseMode(window, true);
}

// A mouse event's place, in pixels.
static vec2s pixel_at(float x, float y) {
    const float density = SDL_GetWindowPixelDensity(window);
    return (vec2s){ x * density, y * density };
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
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
                audio_fade_to(1.0f, 0.2f);
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                viewport_update();
                post_resize(pixel_width, pixel_height);
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (!window_pointer_shown()) on_mouse_button(event.button.button);
                else if (event.button.button == SDL_BUTTON_LEFT)
                    on_pointer_clicked(pixel_at(event.button.x, event.button.y), event.button.clicks > 1);
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                wheel_turned(&event.wheel);
                break;
            case SDL_EVENT_MOUSE_MOTION:
                if (window_pointer_shown()) {
                    on_pointer_moved(pixel_at(event.motion.x, event.motion.y), event.motion.state & SDL_BUTTON_LMASK);
                    break;
                }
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
    Uint64 current_frame = SDL_GetTicksNS();
    timer->delta_time = (float)(current_frame - timer->last_frame) / SDL_NS_PER_SECOND;
    timer->last_frame = current_frame;

    ++timer->fps_frames;
    Uint64 elapsed = current_frame - timer->fps_window_start;
    if (elapsed >= SDL_NS_PER_SECOND) {
        char title[64];
        snprintf(title, sizeof(title), "cavedive - %.0f fps", timer->fps_frames / ((float)elapsed / SDL_NS_PER_SECOND));
        SDL_SetWindowTitle(window, title);
        timer->fps_window_start = current_frame;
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
