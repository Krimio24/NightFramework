#ifndef NIGHT_MATH_H
#define NIGHT_MATH_H

#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NightVec2 {
    float x, y;
} NightVec2;

typedef struct NightVec3 {
    float x, y, z;
} NightVec3;

typedef struct NightVec4 {
    float x, y, z, w;
} NightVec4;

typedef struct NightMat4 {
    float m[16]; /* Column-major 4x4 matrix */
} NightMat4;

static inline NightVec3 night_vec3(float x, float y, float z) {
    NightVec3 v = {x, y, z};
    return v;
}

static inline NightVec3 night_vec3_add(NightVec3 a, NightVec3 b) {
    return night_vec3(a.x + b.x, a.y + b.y, a.z + b.z);
}

static inline NightVec3 night_vec3_sub(NightVec3 a, NightVec3 b) {
    return night_vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}

static inline NightVec3 night_vec3_scale(NightVec3 v, float s) {
    return night_vec3(v.x * s, v.y * s, v.z * s);
}

static inline float night_vec3_dot(NightVec3 a, NightVec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline NightVec3 night_vec3_cross(NightVec3 a, NightVec3 b) {
    return night_vec3(
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    );
}

static inline float night_vec3_len(NightVec3 v) {
    return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
}

static inline NightVec3 night_vec3_norm(NightVec3 v) {
    float len = night_vec3_len(v);
    if (len < 1e-6f) return night_vec3(0.0f, 0.0f, 0.0f);
    return night_vec3_scale(v, 1.0f / len);
}

static inline NightMat4 night_mat4_identity(void) {
    NightMat4 r = {{
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1
    }};
    return r;
}

static inline NightMat4 night_mat4_mul(NightMat4 a, NightMat4 b) {
    NightMat4 r = {{0}};
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            r.m[col * 4 + row] =
                a.m[0 * 4 + row] * b.m[col * 4 + 0] +
                a.m[1 * 4 + row] * b.m[col * 4 + 1] +
                a.m[2 * 4 + row] * b.m[col * 4 + 2] +
                a.m[3 * 4 + row] * b.m[col * 4 + 3];
        }
    }
    return r;
}

static inline NightMat4 night_mat4_translate(float x, float y, float z) {
    NightMat4 r = night_mat4_identity();
    r.m[12] = x;
    r.m[13] = y;
    r.m[14] = z;
    return r;
}

static inline NightMat4 night_mat4_rotate_y(float rad) {
    NightMat4 r = night_mat4_identity();
    float c = cosf(rad), s = sinf(rad);
    r.m[0] = c;  r.m[8] = s;
    r.m[2] = -s; r.m[10] = c;
    return r;
}

static inline NightMat4 night_mat4_rotate_x(float rad) {
    NightMat4 r = night_mat4_identity();
    float c = cosf(rad), s = sinf(rad);
    r.m[5] = c; r.m[9] = -s;
    r.m[6] = s; r.m[10] = c;
    return r;
}

static inline NightMat4 night_mat4_perspective(float fov_rad, float aspect, float near_z, float far_z) {
    NightMat4 r = {{0}};
    float f = 1.0f / tanf(fov_rad * 0.5f);
    r.m[0] = f / aspect;
    r.m[5] = f;
    r.m[10] = (far_z + near_z) / (near_z - far_z);
    r.m[11] = -1.0f;
    r.m[14] = (2.0f * far_z * near_z) / (near_z - far_z);
    return r;
}

static inline NightMat4 night_mat4_look_at(NightVec3 eye, NightVec3 center, NightVec3 up) {
    NightVec3 f = night_vec3_norm(night_vec3_sub(center, eye));
    NightVec3 s = night_vec3_norm(night_vec3_cross(f, up));
    NightVec3 u = night_vec3_cross(s, f);
    NightMat4 r = night_mat4_identity();
    r.m[0] = s.x;  r.m[4] = s.y;  r.m[8]  = s.z;
    r.m[1] = u.x;  r.m[5] = u.y;  r.m[9]  = u.z;
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
    r.m[12] = -night_vec3_dot(s, eye);
    r.m[13] = -night_vec3_dot(u, eye);
    r.m[14] =  night_vec3_dot(f, eye);
    return r;
}

#ifdef __cplusplus
}
#endif

#endif /* NIGHT_MATH_H */
