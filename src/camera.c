#include "winrend.h"

camera2 camera = {0};

static void update_camera_vectors(void) {
    vec3s front;
    front.x = cosf(to_radian(camera.yaw)) * cosf(to_radian(camera.pitch));
    front.y = sinf(to_radian(camera.pitch));
    front.z = sinf(to_radian(camera.yaw)) * cosf(to_radian(camera.pitch));

    camera.front = glms_normalize(front);
    camera.right = glms_normalize(glms_vec3_cross(camera.front, camera.world_up));
    camera.up    = glms_normalize(glms_vec3_cross(camera.right, camera.front));
}

extern void update_frustum(void) {
    mat4s view_proj = glms_mat4_mul(camera.transforms.projection, camera.transforms.view);
    glms_frustum_planes(view_proj, camera.frustum.planes);
}

extern void camera_init(void) {
    camera.world_up = (vec3s){ 0.0f, 1.0f, 0.0f };
    camera.yaw      = -90.0f;
    camera.pitch    = 0.0f;
    camera.fovy     = to_radian(50.0f);

    update_camera_vectors();
}

extern void camera_point(void) {
    const float sens = 0.1f;
    camera.yaw   += camera.mouse_dx * sens;
    camera.pitch -= camera.mouse_dy * sens;
    camera.mouse_dx = 0.0f;
    camera.mouse_dy = 0.0f;

    if (camera.pitch > 89.0f)
        camera.pitch = 89.0f;
    if (camera.pitch < -89.0f)
        camera.pitch = -89.0f;

    update_camera_vectors();
}

