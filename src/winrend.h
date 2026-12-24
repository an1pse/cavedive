#ifndef WINREND_H
#define WINREND_H

#include <SDL3/SDL_video.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_timer.h>
#include "glad/gl.h"
#include "cglm/struct.h"
#include <stdbool.h>

#define WIDTH 1366
#define HEIGHT 768

#define PI 3.141592f
#define to_radian(angle) (angle * PI/180.0f)

#define BLACK 0.0f, 0.0f, 0.0f, 1.0f

// Times are SDL_GetTicksNS(), and only their differences become float seconds: a float that holds the seconds since
// launch is exact to only 1 to 2 ms after 4.5 hours, which makes motion uneven.
typedef struct {
    Uint64 last_frame;
    Uint64 fps_window_start; // fps is counted over one-second windows
    float delta_time;        // seconds
    int fps_frames;
} timer;

typedef struct {
    vec4s planes[6];
} frustum;

typedef struct {
    vec3s position;
    vec3s front;
    vec3s up;
    vec3s right;
    vec3s world_up;
    float yaw;
    float pitch;

    float mouse_dx; // relative mouse motion accumulated since the last camera_point
    float mouse_dy;

    struct {
        mat4s projection;
        mat4s view;
    } transforms;

    frustum frustum;
} camera2;

typedef struct {
    GLuint shader;
    GLuint atlas; // texture, bound to unit 0
    struct {
        GLint projection;
        GLint view;
        GLint chunk_offset;
        GLint flicker;
        GLint light_box_on, light_box_min, light_box_max;
    } uniforms;
} shader_interface;

extern camera2 camera;

extern void update_frustum(void);
extern void camera_init(void);
extern void camera_point(void);
extern void timer_update(timer *timer);

extern int window_setup(void);
extern int window_should_close(void);
extern void window_request_close(void);
extern float window_aspect(void);
extern void window_pixel_size(int *w, int *h);
extern bool window_pointer_shown(void); // not captured for looking around
extern void window_show_pointer(vec2s at); // at that pixel, if the window has the focus
extern void window_hide_pointer(void);
extern void event_poll(void);
extern void window_swap(void);
extern void close_window(void);

extern GLint uniform_find(GLuint program, const char *name); // exits if there is none
extern void voxel_shader_create(shader_interface *shader_interface);
extern GLuint ui_shader_create(void);
extern GLuint held_shader_create(void);
extern GLuint post_shader_create(void);
extern GLuint specter_shader_create(void);

extern void draw(shader_interface *shader_interface, float game_time);
extern void machine_draw(shader_interface *shader_interface); // the machine's model; near the end of draw
extern void room_lights_draw(shader_interface *shader_interface); // the ceiling fixtures; after machine_draw, with a machine
extern void on_mouse_button(Uint8 button);
// With the pointer shown, in pixels. held: with the left button down. again: the rest of a double-click.
extern void on_pointer_moved(vec2s at, bool held);
extern void on_pointer_clicked(vec2s at, bool again);
extern void on_mouse_wheel(float y); // once per burst of scrolling, with its first step (with Shift held, maybe a sideways one); never 0
extern void on_key_down(SDL_Scancode key);
extern void on_focus_lost(void);

#endif // WINREND_H
