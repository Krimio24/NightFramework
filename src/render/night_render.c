#include "night_internal.h"
#include "night_font.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

static inline uint32_t pack_rgba(NightColor c) {
    return ((uint32_t)c.a << 24) | ((uint32_t)c.b << 16) | ((uint32_t)c.g << 8) | (uint32_t)c.r;
}

static inline void blend_pixel(int32_t x, int32_t y, NightColor c) {
    if (x < 0 || y < 0 || x >= g_night.fb_width || y >= g_night.fb_height || c.a == 0) return;
    uint32_t* dst = &g_night.framebuffer[y * g_night.fb_width + x];
    if (c.a == 255) {
        *dst = pack_rgba(c);
        return;
    }
    uint32_t d = *dst;
    uint32_t dr = d & 0xFF;
    uint32_t dg = (d >> 8) & 0xFF;
    uint32_t db = (d >> 16) & 0xFF;
    uint32_t a = c.a;
    uint32_t inv = 255 - a;
    uint32_t r = (c.r * a + dr * inv) / 255;
    uint32_t g = (c.g * a + dg * inv) / 255;
    uint32_t b = (c.b * a + db * inv) / 255;
    *dst = (0xFFu << 24) | (b << 16) | (g << 8) | r;
}

void night_fb_resize(int32_t w, int32_t h) {
    if (w <= 0 || h <= 0) return;
    if (w == g_night.fb_width && h == g_night.fb_height && g_night.framebuffer) return;
    free(g_night.framebuffer);
    free(g_night.depthbuffer);
    size_t count = (size_t)w * (size_t)h;
    g_night.framebuffer = (uint32_t*)calloc(count, sizeof(uint32_t));
    g_night.depthbuffer = (float*)malloc(count * sizeof(float));
    g_night.fb_width = w;
    g_night.fb_height = h;
}

void night_fb_clear(NightColor c) {
    if (!g_night.framebuffer) return;
    uint32_t packed = pack_rgba(c);
    size_t count = (size_t)g_night.fb_width * (size_t)g_night.fb_height;
    for (size_t i = 0; i < count; ++i) {
        g_night.framebuffer[i] = packed;
        g_night.depthbuffer[i] = 1.0e9f;
    }
}

void night_fb_fill_rect(float x, float y, float w, float h, NightColor c) {
    int32_t x0 = (int32_t)floorf(x);
    int32_t y0 = (int32_t)floorf(y);
    int32_t x1 = (int32_t)ceilf(x + w);
    int32_t y1 = (int32_t)ceilf(y + h);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > g_night.fb_width) x1 = g_night.fb_width;
    if (y1 > g_night.fb_height) y1 = g_night.fb_height;
    for (int32_t py = y0; py < y1; ++py) {
        for (int32_t px = x0; px < x1; ++px) {
            blend_pixel(px, py, c);
        }
    }
}

void night_fb_fill_rounded_rect(float x, float y, float w, float h, float radius, NightColor c) {
    if (radius <= 0.5f) {
        night_fb_fill_rect(x, y, w, h, c);
        return;
    }
    if (radius > w * 0.5f) radius = w * 0.5f;
    if (radius > h * 0.5f) radius = h * 0.5f;
    int32_t x0 = (int32_t)floorf(x);
    int32_t y0 = (int32_t)floorf(y);
    int32_t x1 = (int32_t)ceilf(x + w);
    int32_t y1 = (int32_t)ceilf(y + h);
    float r2 = radius * radius;
    for (int32_t py = y0; py < y1; ++py) {
        for (int32_t px = x0; px < x1; ++px) {
            float fx = (float)px + 0.5f;
            float fy = (float)py + 0.5f;
            float cx = fx < x + radius ? (x + radius) : (fx > x + w - radius ? (x + w - radius) : fx);
            float cy = fy < y + radius ? (y + radius) : (fy > y + h - radius ? (y + h - radius) : fy);
            float dx = fx - cx;
            float dy = fy - cy;
            if (dx * dx + dy * dy <= r2) {
                blend_pixel(px, py, c);
            }
        }
    }
}

void night_fb_stroke_rect(float x, float y, float w, float h, float thickness, NightColor c) {
    night_fb_fill_rect(x, y, w, thickness, c);
    night_fb_fill_rect(x, y + h - thickness, w, thickness, c);
    night_fb_fill_rect(x, y, thickness, h, c);
    night_fb_fill_rect(x + w - thickness, y, thickness, h, c);
}

void night_fb_draw_line(float x0, float y0, float x1, float y1, NightColor c) {
    float dx = x1 - x0;
    float dy = y1 - y0;
    float steps = fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy);
    if (steps < 1.0f) {
        blend_pixel((int32_t)x0, (int32_t)y0, c);
        return;
    }
    float x_inc = dx / steps;
    float y_inc = dy / steps;
    float x = x0, y = y0;
    int count = (int)steps;
    for (int i = 0; i <= count; ++i) {
        blend_pixel((int32_t)x, (int32_t)y, c);
        x += x_inc;
        y += y_inc;
    }
}

void night_fb_fill_circle(float cx, float cy, float r, NightColor c) {
    int32_t x0 = (int32_t)floorf(cx - r);
    int32_t y0 = (int32_t)floorf(cy - r);
    int32_t x1 = (int32_t)ceilf(cx + r);
    int32_t y1 = (int32_t)ceilf(cy + r);
    float r2 = r * r;
    for (int32_t py = y0; py <= y1; ++py) {
        for (int32_t px = x0; px <= x1; ++px) {
            float dx = (float)px + 0.5f - cx;
            float dy = (float)py + 0.5f - cy;
            if (dx * dx + dy * dy <= r2) {
                blend_pixel(px, py, c);
            }
        }
    }
}

static NightVec4 transform_point(NightMat4 m, NightVec3 p) {
    NightVec4 out;
    out.x = m.m[0]*p.x + m.m[4]*p.y + m.m[8]*p.z  + m.m[12];
    out.y = m.m[1]*p.x + m.m[5]*p.y + m.m[9]*p.z  + m.m[13];
    out.z = m.m[2]*p.x + m.m[6]*p.y + m.m[10]*p.z + m.m[14];
    out.w = m.m[3]*p.x + m.m[7]*p.y + m.m[11]*p.z + m.m[15];
    return out;
}

static float edge_fn(float ax, float ay, float bx, float by, float cx, float cy) {
    return (cx - ax) * (by - ay) - (cy - ay) * (bx - ax);
}

void night_fb_draw_triangle_3d(NightVec3 v0, NightVec3 v1, NightVec3 v2, NightColor c) {
    if (!g_night.camera_set) {
        night_app_set_camera(night_vec3(0, 2, 5), night_vec3(0, 0, 0), 60.0f);
    }
    NightVec4 c0 = transform_point(g_night.view_proj, v0);
    NightVec4 c1 = transform_point(g_night.view_proj, v1);
    NightVec4 c2 = transform_point(g_night.view_proj, v2);
    if (c0.w <= 0.1f || c1.w <= 0.1f || c2.w <= 0.1f) return;

    float sx0 = (c0.x / c0.w * 0.5f + 0.5f) * g_night.fb_width;
    float sy0 = (1.0f - (c0.y / c0.w * 0.5f + 0.5f)) * g_night.fb_height;
    float sz0 = c0.z / c0.w;

    float sx1 = (c1.x / c1.w * 0.5f + 0.5f) * g_night.fb_width;
    float sy1 = (1.0f - (c1.y / c1.w * 0.5f + 0.5f)) * g_night.fb_height;
    float sz1 = c1.z / c1.w;

    float sx2 = (c2.x / c2.w * 0.5f + 0.5f) * g_night.fb_width;
    float sy2 = (1.0f - (c2.y / c2.w * 0.5f + 0.5f)) * g_night.fb_height;
    float sz2 = c2.z / c2.w;

    float area = edge_fn(sx0, sy0, sx1, sy1, sx2, sy2);
    if (fabsf(area) < 0.01f) return;

    int32_t minx = (int32_t)floorf(fminf(sx0, fminf(sx1, sx2)));
    int32_t miny = (int32_t)floorf(fminf(sy0, fminf(sy1, sy2)));
    int32_t maxx = (int32_t)ceilf(fmaxf(sx0, fmaxf(sx1, sx2)));
    int32_t maxy = (int32_t)ceilf(fmaxf(sy0, fmaxf(sy1, sy2)));
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx >= g_night.fb_width) maxx = g_night.fb_width - 1;
    if (maxy >= g_night.fb_height) maxy = g_night.fb_height - 1;

    float inv_area = 1.0f / area;
    for (int32_t py = miny; py <= maxy; ++py) {
        for (int32_t px = minx; px <= maxx; ++px) {
            float fx = (float)px + 0.5f;
            float fy = (float)py + 0.5f;
            float w0 = edge_fn(sx1, sy1, sx2, sy2, fx, fy) * inv_area;
            float w1 = edge_fn(sx2, sy2, sx0, sy0, fx, fy) * inv_area;
            float w2 = edge_fn(sx0, sy0, sx1, sy1, fx, fy) * inv_area;
            if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                float z = w0 * sz0 + w1 * sz1 + w2 * sz2;
                int idx = py * g_night.fb_width + px;
                if (z < g_night.depthbuffer[idx]) {
                    g_night.depthbuffer[idx] = z;
                    blend_pixel(px, py, c);
                }
            }
        }
    }
}

void night_fb_draw_text(float x, float y, const char* text, float scale, NightColor c) {
    if (!text) return;
    int32_t s = (int32_t)(scale < 1.0f ? 1.0f : scale);
    float cursor_x = x;
    for (const char* p = text; *p; ++p) {
        unsigned char ch = (unsigned char)*p;
        if (ch == '\n') {
            cursor_x = x;
            y += (float)(8 * s);
            continue;
        }
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t* glyph = NIGHT_FONT_5X7[ch - 32];
        for (int col = 0; col < 5; ++col) {
            uint8_t bits = glyph[col];
            for (int row = 0; row < 7; ++row) {
                if (bits & (1 << row)) {
                    night_fb_fill_rect(cursor_x + (float)(col * s), y + (float)(row * s), (float)s, (float)s, c);
                }
            }
        }
        cursor_x += (float)(6 * s);
    }
}

float night_fb_measure_text(const char* text, float scale) {
    if (!text) return 0.0f;
    int32_t s = (int32_t)(scale < 1.0f ? 1.0f : scale);
    int len = 0;
    while (text[len] && text[len] != '\n') len++;
    return (float)(len * 6 * s);
}

NIGHT_API void night_begin_frame(void) {
    night_fb_clear(night_rgba(14, 16, 26, 255));
}

NIGHT_API void night_end_frame(void) {
    /* Layer 3: SystemUI always renders on top of App (Layer 1) and UI (Layer 2) */
    night_systemui_update_and_draw(g_night.delta_time);

    if (g_night.backend_vt && g_night.backend_vt->present) {
        g_night.backend_vt->present(g_night.framebuffer, g_night.fb_width, g_night.fb_height);
    }
}
