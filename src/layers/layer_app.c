#include "night_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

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

typedef struct NightTransform {
    NightVec3 position;
    NightVec3 scale;
    float cos_x, sin_x;
    float cos_y, sin_y;
    float cos_z, sin_z;
} NightTransform;

static NightTransform make_transform(NightVec3 position, NightVec3 rotation,
                                     NightVec3 scale) {
    NightTransform transform;
    transform.position = position;
    transform.scale = scale;
    transform.cos_x = cosf(rotation.x);
    transform.sin_x = sinf(rotation.x);
    transform.cos_y = cosf(rotation.y);
    transform.sin_y = sinf(rotation.y);
    transform.cos_z = cosf(rotation.z);
    transform.sin_z = sinf(rotation.z);
    return transform;
}

static NightVec3 transform_vertex(NightVec3 v, const NightTransform* transform) {
    v.x *= transform->scale.x;
    v.y *= transform->scale.y;
    v.z *= transform->scale.z;
    float y = v.y * transform->cos_x - v.z * transform->sin_x;
    float z = v.y * transform->sin_x + v.z * transform->cos_x;
    v.y = y;
    v.z = z;
    float x = v.x * transform->cos_y + v.z * transform->sin_y;
    z = -v.x * transform->sin_y + v.z * transform->cos_y;
    v.x = x;
    v.z = z;
    x = v.x * transform->cos_z - v.y * transform->sin_z;
    y = v.x * transform->sin_z + v.y * transform->cos_z;
    return night_vec3(x + transform->position.x,
                      y + transform->position.y,
                      v.z + transform->position.z);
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

    NightTransform transform = make_transform(position, rotation_rad, scale);
    NightVec3 tv[8];
    for (int i = 0; i < 8; ++i) {
        tv[i] = transform_vertex(verts[i], &transform);
    }
    for (int f = 0; f < 6; ++f) {
        NightColor fc = shade_color(color, face_shade[f]);
        night_fb_draw_triangle_3d(tv[faces[f][0]], tv[faces[f][1]], tv[faces[f][2]], fc);
        night_fb_draw_triangle_3d(tv[faces[f][0]], tv[faces[f][2]], tv[faces[f][3]], fc);
    }
}

NIGHT_API void night_app_draw_model(const NightModel* model, NightVec3 position,
                                    NightVec3 rotation_rad, NightVec3 scale,
                                    NightColor color) {
    if (!model || !model->triangle_vertices || model->vertex_count == 0 ||
        model->vertex_count % 3 != 0 ||
        !isfinite(position.x) || !isfinite(position.y) || !isfinite(position.z) ||
        !isfinite(rotation_rad.x) || !isfinite(rotation_rad.y) || !isfinite(rotation_rad.z) ||
        !isfinite(scale.x) || !isfinite(scale.y) || !isfinite(scale.z)) {
        return;
    }

    NightTransform transform = make_transform(position, rotation_rad, scale);
    for (size_t i = 0; i < model->vertex_count; i += 3) {
        NightVec3 a = transform_vertex(model->triangle_vertices[i], &transform);
        NightVec3 b = transform_vertex(model->triangle_vertices[i + 1], &transform);
        NightVec3 c = transform_vertex(model->triangle_vertices[i + 2], &transform);
        night_fb_draw_triangle_3d(a, b, c, color);
    }
}

static NightVec3 rotate_direction(NightVec3 v, NightVec3 rotation) {
    float cx = cosf(rotation.x), sx = sinf(rotation.x);
    float y = v.y * cx - v.z * sx;
    float z = v.y * sx + v.z * cx;
    v.y = y;
    v.z = z;

    float cy = cosf(rotation.y), sy = sinf(rotation.y);
    float x = v.x * cy + v.z * sy;
    z = -v.x * sy + v.z * cy;
    v.x = x;
    v.z = z;

    float cz = cosf(rotation.z), sz = sinf(rotation.z);
    x = v.x * cz - v.y * sz;
    y = v.x * sz + v.y * cz;
    return night_vec3_norm(night_vec3(x, y, v.z));
}

static float clamp_pbr_value(float value, float minimum, float maximum) {
    if (value < minimum) return minimum;
    if (value > maximum) return maximum;
    return value;
}

static bool append_pbr_vertex(NightVec3 position, NightVec3 normal,
                              NightPBRMaterial material) {
    if (g_night.pbr_vertex_count == SIZE_MAX / sizeof(*g_night.pbr_vertices)) {
        return false;
    }
    if (g_night.pbr_vertex_count == g_night.pbr_vertex_capacity) {
        size_t next_capacity = g_night.pbr_vertex_capacity
            ? g_night.pbr_vertex_capacity * 2
            : 36;
        if (next_capacity < g_night.pbr_vertex_capacity ||
            next_capacity > SIZE_MAX / sizeof(*g_night.pbr_vertices)) {
            return false;
        }
        NightPBRVertex* vertices = (NightPBRVertex*)realloc(
            g_night.pbr_vertices, next_capacity * sizeof(*vertices));
        if (!vertices) return false;
        g_night.pbr_vertices = vertices;
        g_night.pbr_vertex_capacity = next_capacity;
    }

    NightPBRVertex* vertex = &g_night.pbr_vertices[g_night.pbr_vertex_count++];
    vertex->position[0] = position.x;
    vertex->position[1] = position.y;
    vertex->position[2] = position.z;
    vertex->normal[0] = normal.x;
    vertex->normal[1] = normal.y;
    vertex->normal[2] = normal.z;
    vertex->base_color[0] = (float)material.base_color.r / 255.0f;
    vertex->base_color[1] = (float)material.base_color.g / 255.0f;
    vertex->base_color[2] = (float)material.base_color.b / 255.0f;
    vertex->base_color[3] = 1.0f;
    vertex->metallic = material.metallic;
    vertex->roughness = material.roughness;
    vertex->ambient_occlusion = material.ambient_occlusion;
    vertex->ray_visibility = 1.0f;
    return true;
}

NIGHT_API bool night_app_draw_cube_pbr(NightVec3 position, NightVec3 rotation_rad,
                                       NightVec3 scale, NightPBRMaterial material) {
    static const NightVec3 verts[8] = {
        {-0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f},
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f}
    };
    static const int faces[6][4] = {
        {0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7},
        {1, 5, 6, 2}, {3, 2, 6, 7}, {4, 5, 1, 0}
    };

    if (g_night.active_backend != NIGHT_BACKEND_DX11 ||
        g_night.window_style != NIGHT_WINDOW_STYLE_NATIVE ||
        !isfinite(material.metallic) || !isfinite(material.roughness) ||
        !isfinite(material.ambient_occlusion) ||
        !isfinite(position.x) || !isfinite(position.y) || !isfinite(position.z) ||
        !isfinite(rotation_rad.x) || !isfinite(rotation_rad.y) || !isfinite(rotation_rad.z) ||
        !isfinite(scale.x) || !isfinite(scale.y) || !isfinite(scale.z) ||
        fabsf(scale.x) < 1.0e-6f || fabsf(scale.y) < 1.0e-6f ||
        fabsf(scale.z) < 1.0e-6f) {
        return false;
    }

    material.metallic = clamp_pbr_value(material.metallic, 0.0f, 1.0f);
    material.roughness = clamp_pbr_value(material.roughness, 0.04f, 1.0f);
    material.ambient_occlusion = clamp_pbr_value(material.ambient_occlusion, 0.0f, 1.0f);
    if (!g_night.camera_set) {
        night_app_set_camera(night_vec3(0, 2, 5), night_vec3(0, 0, 0), 60.0f);
    }

    size_t initial_count = g_night.pbr_vertex_count;
    NightTransform transform = make_transform(position, rotation_rad, scale);
    for (int face = 0; face < 6; ++face) {
        NightVec3 edge_a = night_vec3_sub(verts[faces[face][1]], verts[faces[face][0]]);
        NightVec3 edge_b = night_vec3_sub(verts[faces[face][2]], verts[faces[face][0]]);
        NightVec3 local_normal = night_vec3_norm(night_vec3_cross(edge_a, edge_b));
        NightVec3 scaled_normal = night_vec3(
            local_normal.x / scale.x,
            local_normal.y / scale.y,
            local_normal.z / scale.z);
        NightVec3 normal = rotate_direction(scaled_normal, rotation_rad);
        const int triangles[2][3] = {
            {faces[face][0], faces[face][1], faces[face][2]},
            {faces[face][0], faces[face][2], faces[face][3]}
        };
        for (int triangle = 0; triangle < 2; ++triangle) {
            for (int corner = 0; corner < 3; ++corner) {
                NightVec3 world = transform_vertex(
                    verts[triangles[triangle][corner]], &transform);
                if (!append_pbr_vertex(world, normal, material)) {
                    g_night.pbr_vertex_count = initial_count;
                    fprintf(stderr, "[NightFramework] Could not grow the PBR vertex queue.\n");
                    return false;
                }
            }
        }
    }
    return true;
}

NIGHT_API bool night_app_draw_model_pbr(const NightModel* model, NightVec3 position,
                                        NightVec3 rotation_rad, NightVec3 scale,
                                        NightPBRMaterial material) {
    if (!model || !model->triangle_vertices || model->vertex_count == 0 ||
        model->vertex_count % 3 != 0 ||
        g_night.active_backend != NIGHT_BACKEND_DX11 ||
        g_night.window_style != NIGHT_WINDOW_STYLE_NATIVE ||
        !isfinite(material.metallic) || !isfinite(material.roughness) ||
        !isfinite(material.ambient_occlusion) ||
        !isfinite(position.x) || !isfinite(position.y) || !isfinite(position.z) ||
        !isfinite(rotation_rad.x) || !isfinite(rotation_rad.y) || !isfinite(rotation_rad.z) ||
        !isfinite(scale.x) || !isfinite(scale.y) || !isfinite(scale.z) ||
        fabsf(scale.x) < 1.0e-6f || fabsf(scale.y) < 1.0e-6f ||
        fabsf(scale.z) < 1.0e-6f) {
        return false;
    }

    material.metallic = clamp_pbr_value(material.metallic, 0.0f, 1.0f);
    material.roughness = clamp_pbr_value(material.roughness, 0.04f, 1.0f);
    material.ambient_occlusion = clamp_pbr_value(material.ambient_occlusion, 0.0f, 1.0f);
    if (!g_night.camera_set) {
        night_app_set_camera(night_vec3(0, 2, 5), night_vec3(0, 0, 0), 60.0f);
    }
    size_t initial_count = g_night.pbr_vertex_count;
    NightTransform transform = make_transform(position, rotation_rad, scale);
    for (size_t i = 0; i < model->vertex_count; i += 3) {
        NightVec3 a = transform_vertex(model->triangle_vertices[i], &transform);
        NightVec3 b = transform_vertex(model->triangle_vertices[i + 1], &transform);
        NightVec3 c = transform_vertex(model->triangle_vertices[i + 2], &transform);
        NightVec3 normal = night_vec3_norm(
            night_vec3_cross(night_vec3_sub(b, a), night_vec3_sub(c, a)));
        if (!isfinite(normal.x) || !isfinite(normal.y) || !isfinite(normal.z)) {
            g_night.pbr_vertex_count = initial_count;
            fprintf(stderr, "[NightFramework] PBR model contains invalid transformed vertices.\n");
            return false;
        }
        if (night_vec3_len(normal) < 1.0e-6f) continue;
        if (!append_pbr_vertex(a, normal, material) ||
            !append_pbr_vertex(b, normal, material) ||
            !append_pbr_vertex(c, normal, material)) {
            g_night.pbr_vertex_count = initial_count;
            fprintf(stderr, "[NightFramework] Could not grow the PBR model vertex queue.\n");
            return false;
        }
    }
    return true;
}

NIGHT_API void night_app_set_directional_light(NightDirectionalLight light) {
    float direction_length = night_vec3_len(light.direction);
    if (!isfinite(direction_length) || direction_length < 1.0e-6f ||
        !isfinite(light.intensity) || light.intensity < 0.0f) {
        fprintf(stderr, "[NightFramework] Invalid directional light parameters.\n");
        return;
    }
    light.direction = night_vec3_scale(light.direction, 1.0f / direction_length);
    g_night.directional_light = light;
}

NIGHT_API bool night_app_set_fog(NightColor color, float start_distance,
                                 float end_distance) {
    if (!isfinite(start_distance) || !isfinite(end_distance) ||
        start_distance < 0.0f || end_distance <= start_distance) {
        return false;
    }
    g_night.fog_color = color;
    g_night.fog_start = start_distance;
    g_night.fog_end = end_distance;
    g_night.fog_enabled = true;
    return true;
}

NIGHT_API void night_app_draw_rect_2d(NightRect rect, NightColor color) {
    night_fb_fill_rect(rect.x, rect.y, rect.w, rect.h, color);
}

NIGHT_API void night_app_draw_gradient_rect_2d(
    NightRect rect, NightColor top_left, NightColor top_right,
    NightColor bottom_left, NightColor bottom_right) {
    night_fb_fill_gradient_rect(rect.x, rect.y, rect.w, rect.h,
                                top_left, top_right, bottom_left, bottom_right);
}

NIGHT_API void night_app_draw_circle_2d(NightVec2 center, float radius, NightColor color) {
    night_fb_fill_circle(center.x, center.y, radius, color);
}
