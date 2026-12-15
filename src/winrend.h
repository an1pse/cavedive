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
#define GET_SECONDS ((float)SDL_GetTicks()/1000.0f)

#define BLACK 0.0f, 0.0f, 0.0f, 1.0f

typedef struct {
    float current_frame;
    float delta_time;
    float last_frame;
    float fps_window_start; // fps is counted over one-second windows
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
    float fovy;
    float yaw;
    float pitch;
    float move_speed;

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
    struct {
        GLint projection;
        GLint view;
        GLint cam_pos;
        GLint chunk_offset;
    } uniforms;
} shader_interface;

extern camera2 camera;

#define camera_move_speed_update(cam, tmr) cam.move_speed = 10.0f * tmr.delta_time;

extern void update_frustum(void);
extern void camera_init(vec3s position);
extern void camera_move(void);
extern void camera_point(void);
extern void timer_update(timer *timer);

extern int window_setup(void);
extern int window_should_close(void);
extern float window_aspect(void);
extern void event_poll(void);
extern void window_swap(void);
extern void close_window(void);

extern void voxel_shader_create(shader_interface *shader_interface);
extern GLuint crosshair_shader_create(void);

extern void crosshair_init(void);
extern void draw(shader_interface *shader_interface);
extern void on_mouse_button(Uint8 button);

#endif // WINREND_H
