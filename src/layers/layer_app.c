#include "night_internal.h"
#include <math.h>

NIGHT_API void night_app_clear(NightColor color) {
    night_fb_clear(color);
}

NIGHT_API void night_app_set_camera(NightVec3 eye, NightVec3 target, float fov_deg) {
    float aspect = g_night.height > 0 ? (float)g_night.width / (float)g_night.height : 1.777f;
    float fov_rad = fov_deg * 3.14159265f / 180.0f;
    NightMat4 proj = night_mat4_perspective(fov_rad, aspect, 0.1f, 200.0f);
    NightMat4 view = night_mat4_look_at(eye, target, night_vec3(0.0f, 1.0f, 0.0f));
    g_night.view_proj = night_mat4_mul(proj, view);
    g_night.cam_eye = eye;
    g_night.camera_set = true;
}

static bool project_3d(NightVec3 p, float* ox, float* oy) {
    if (!g_night.camera_set) {
        night_app_set_camera(night_vec3(0, 2, 5), night_vec3(0, 0, 0), 60.0f);
    }
    NightMat4 m = g_night.view_proj;
    float x = m.m[0]*p.x + m.m[4]*p.y + m.m[8]*p.z  + m.m[12];
    float y = m.m[1]*p.x + m.m[5]*p.y + m.m[9]*p.z  + m.m[13];
    float w = m.m[3]*p.x + m.m[7]*p.y + m.m[11]*p.z + m.m[15];
    if (w <= 0.1f) return false;
    *ox = (x / w * 0.5f + 0.5f) * (float)g_night.fb_width;
    *oy = (1.0f - (y / w * 0.5f + 0.5f)) * (float)g_night.fb_height;
    return true;
}

NIGHT_API void night_app_draw_line_3d(NightVec3 a, NightVec3 b, NightColor color) {
    float x0, y0, x1, y1;
    if (project_3d(a, &x0, &y0) && project_3d(b, &x1, &y1)) {
        night_fb_draw_line(x0, y0, x1, y1, color);
    }
}

NIGHT_API void night_app_draw_grid(int32_t half_extent, float step, NightColor color) {
    float ext = (float)half_extent * step;
    for (int32_t i = -half_extent; i <= half_extent; ++i) {
        float p = (float)i * step;
        night_app_draw_line_3d(night_vec3(p, 0.0f, -ext), night_vec3(p, 0.0f, ext), color);
        night_app_draw_line_3d(night_vec3(-ext, 0.0f, p), night_vec3(ext, 0.0f, p), color);
    }
}

static NightVec3 transform_vertex(NightVec3 v, NightVec3 pos, NightVec3 rot, NightVec3 scale) {
    v.x *= scale.x; v.y *= scale.y; v.z *= scale.z;
    float cx = cosf(rot.x), sx = sinf(rot.x);
    float y1 = v.y * cx - v.z * sx;
    float z1 = v.y * sx + v.z * cx;
    v.y = y1; v.z = z1;

    float cy = cosf(rot.y), sy = sinf(rot.y);
    float x2 = v.x * cy + v.z * sy;
    float z2 = -v.x * sy + v.z * cy;
    v.x = x2; v.z = z2;

    return night_vec3(v.x + pos.x, v.y + pos.y, v.z + pos.z);
}

static NightColor shade_color(NightColor base, float factor) {
    int r = (int)((float)base.r * factor);
    int g = (int)((float)base.g * factor);
    int b = (int)((float)base.b * factor);
    if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
    return night_rgba((uint8_t)r, (uint8_t)g, (uint8_t)b, base.a);
}

NIGHT_API void night_app_draw_cube(NightVec3 position, NightVec3 rotation_rad, NightVec3 scale, NightColor color) {
    static const NightVec3 verts[8] = {
        {-0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f},
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f}
    };
    static const int faces[6][4] = {
        {0, 1, 2, 3}, /* Front */
        {5, 4, 7, 6}, /* Back */
        {4, 0, 3, 7}, /* Left */
        {1, 5, 6, 2}, /* Right */
        {3, 2, 6, 7}, /* Top */
        {4, 5, 1, 0}  /* Bottom */
    };
    static const float face_shade[6] = {1.0f, 0.65f, 0.78f, 0.88f, 1.15f, 0.5f};

    NightVec3 tv[8];
    for (int i = 0; i < 8; ++i) {
        tv[i] = transform_vertex(verts[i], position, rotation_rad, scale);
    }
    for (int f = 0; f < 6; ++f) {
        NightColor fc = shade_color(color, face_shade[f]);
        night_fb_draw_triangle_3d(tv[faces[f][0]], tv[faces[f][1]], tv[faces[f][2]], fc);
        night_fb_draw_triangle_3d(tv[faces[f][0]], tv[faces[f][2]], tv[faces[f][3]], fc);
    }
}

NIGHT_API void night_app_draw_rect_2d(NightRect rect, NightColor color) {
    night_fb_fill_rect(rect.x, rect.y, rect.w, rect.h, color);
}

NIGHT_API void night_app_draw_circle_2d(NightVec2 center, float radius, NightColor color) {
    night_fb_fill_circle(center.x, center.y, radius, color);
}
