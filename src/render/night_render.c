#include "night_internal.h"
#include "night_font.h"
#include <float.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

static inline uint32_t pack_rgba(NightColor c) {
    return ((uint32_t)c.a << 24) | ((uint32_t)c.b << 16) | ((uint32_t)c.g << 8) | (uint32_t)c.r;
}

static inline void blend_pixel(int32_t x, int32_t y, NightColor c) {
    if (x < 0 || y < 0 || x >= g_night.fb_width || y >= g_night.fb_height || c.a == 0) return;
    uint32_t* target = g_night.draw_target ? g_night.draw_target : g_night.framebuffer;
    uint32_t* dst = &target[y * g_night.fb_width + x];
    if (c.a == 255) {
        *dst = pack_rgba(c);
        return;
    }
    uint32_t d = *dst;
    uint32_t dr = d & 0xFF;
    uint32_t dg = (d >> 8) & 0xFF;
    uint32_t db = (d >> 16) & 0xFF;
    uint32_t da = (d >> 24) & 0xFF;
    uint32_t a = c.a;
    uint32_t inv = 255 - a;
    uint32_t out_a = a + (da * inv + 127) / 255;
    if (out_a == 0) {
        *dst = 0;
        return;
    }
    uint32_t r = (c.r * a + (dr * da * inv + 127) / 255 + out_a / 2) / out_a;
    uint32_t g = (c.g * a + (dg * da * inv + 127) / 255 + out_a / 2) / out_a;
    uint32_t b = (c.b * a + (db * da * inv + 127) / 255 + out_a / 2) / out_a;
    *dst = (out_a << 24) | (b << 16) | (g << 8) | r;
}

void night_fb_blit_rgba(const uint32_t* pixels, int32_t width, int32_t height,
                        int32_t x, int32_t y) {
    night_fb_blit_rgba_region(pixels, width, height, 0, 0, width, height, x, y);
}

void night_fb_blit_rgba_region(const uint32_t* pixels, int32_t width, int32_t height,
                               int32_t source_x, int32_t source_y,
                               int32_t source_width, int32_t source_height,
                               int32_t x, int32_t y) {
    if (!pixels || width <= 0 || height <= 0 || source_x < 0 || source_y < 0 ||
        source_width <= 0 || source_height <= 0 ||
        (int64_t)source_x + source_width > width ||
        (int64_t)source_y + source_height > height || !g_night.framebuffer) return;
    int64_t start_x = x < 0 ? -(int64_t)x : 0;
    int64_t start_y = y < 0 ? -(int64_t)y : 0;
    int64_t end_x = source_width;
    int64_t end_y = source_height;
    if ((int64_t)x + end_x > g_night.fb_width) end_x = (int64_t)g_night.fb_width - x;
    if ((int64_t)y + end_y > g_night.fb_height) end_y = (int64_t)g_night.fb_height - y;
    if (start_x >= end_x || start_y >= end_y) return;

    for (int64_t sy = start_y; sy < end_y; ++sy) {
        for (int64_t sx = start_x; sx < end_x; ++sx) {
            uint32_t pixel = pixels[(size_t)(source_y + sy) * (size_t)width +
                                    (size_t)(source_x + sx)];
            NightColor color = {
                (uint8_t)(pixel & 0xFFu),
                (uint8_t)((pixel >> 8) & 0xFFu),
                (uint8_t)((pixel >> 16) & 0xFFu),
                (uint8_t)((pixel >> 24) & 0xFFu)
            };
            blend_pixel((int32_t)((int64_t)x + sx), (int32_t)((int64_t)y + sy), color);
        }
    }
}

void night_fb_blit_rgba_region_transform(const uint32_t* pixels, int32_t width,
                                         int32_t height, int32_t source_x,
                                         int32_t source_y, int32_t source_width,
                                         int32_t source_height,
                                         const float transform[6]) {
    if (!pixels || !transform || width <= 0 || height <= 0 ||
        source_x < 0 || source_y < 0 || source_width <= 0 || source_height <= 0 ||
        (int64_t)source_x + source_width > width ||
        (int64_t)source_y + source_height > height || !g_night.framebuffer) return;
    for (size_t i = 0; i < 6; ++i) {
        if (!isfinite(transform[i])) return;
    }

    float a = transform[0], b = transform[1], c = transform[2], d = transform[3];
    float tx = transform[4], ty = transform[5];
    float determinant = a * d - b * c;
    if (!isfinite(determinant) || fabsf(determinant) < 1.0e-8f) return;
    float corner_x[4] = {0.0f, (float)source_width, 0.0f, (float)source_width};
    float corner_y[4] = {0.0f, 0.0f, (float)source_height, (float)source_height};
    float min_x = FLT_MAX, min_y = FLT_MAX, max_x = -FLT_MAX, max_y = -FLT_MAX;
    for (size_t i = 0; i < 4; ++i) {
        float x = a * corner_x[i] + c * corner_y[i] + tx;
        float y = b * corner_x[i] + d * corner_y[i] + ty;
        if (!isfinite(x) || !isfinite(y)) return;
        if (x < min_x) min_x = x;
        if (x > max_x) max_x = x;
        if (y < min_y) min_y = y;
        if (y > max_y) max_y = y;
    }
    if (max_x <= 0.0f || max_y <= 0.0f ||
        min_x >= (float)g_night.fb_width || min_y >= (float)g_night.fb_height) return;
    int32_t x0 = (int32_t)floorf(fmaxf(min_x, 0.0f));
    int32_t y0 = (int32_t)floorf(fmaxf(min_y, 0.0f));
    int32_t x1 = (int32_t)ceilf(fminf(max_x, (float)g_night.fb_width));
    int32_t y1 = (int32_t)ceilf(fminf(max_y, (float)g_night.fb_height));

    for (int32_t y = y0; y < y1; ++y) {
        for (int32_t x = x0; x < x1; ++x) {
            float dx = (float)x + 0.5f - tx;
            float dy = (float)y + 0.5f - ty;
            float source_pixel_x = (d * dx - c * dy) / determinant;
            float source_pixel_y = (-b * dx + a * dy) / determinant;
            if (source_pixel_x < 0.0f || source_pixel_y < 0.0f ||
                source_pixel_x >= (float)source_width ||
                source_pixel_y >= (float)source_height) continue;
            int32_t sx = source_x + (int32_t)source_pixel_x;
            int32_t sy = source_y + (int32_t)source_pixel_y;
            uint32_t pixel = pixels[(size_t)sy * (size_t)width + (size_t)sx];
            NightColor color = {
                (uint8_t)(pixel & 0xFFu),
                (uint8_t)((pixel >> 8) & 0xFFu),
                (uint8_t)((pixel >> 16) & 0xFFu),
                (uint8_t)((pixel >> 24) & 0xFFu)
            };
            blend_pixel(x, y, color);
        }
    }
}

bool night_fb_resize(int32_t w, int32_t h) {
    if (w <= 0 || h <= 0) return false;
    if (w == g_night.fb_width && h == g_night.fb_height &&
        g_night.framebuffer && g_night.depthbuffer) return true;
    if ((size_t)w > SIZE_MAX / (size_t)h) return false;
    size_t count = (size_t)w * (size_t)h;
    if (count > SIZE_MAX / sizeof(uint32_t) || count > SIZE_MAX / sizeof(float)) return false;
    uint32_t* framebuffer = (uint32_t*)calloc(count, sizeof(uint32_t));
    uint32_t* overlay = (uint32_t*)calloc(count, sizeof(uint32_t));
    uint32_t* antialias = g_night.config.antialiasing == NIGHT_ANTIALIASING_FXAA
        ? (uint32_t*)malloc(count * sizeof(uint32_t)) : NULL;
    uint32_t* rain = g_night.config.rain_intensity > 0.0f
        ? (uint32_t*)malloc(count * sizeof(uint32_t)) : NULL;
    float* depthbuffer = (float*)malloc(count * sizeof(float));
    if (!framebuffer || !overlay ||
        (g_night.config.antialiasing == NIGHT_ANTIALIASING_FXAA && !antialias) ||
        (g_night.config.rain_intensity > 0.0f && !rain) ||
        !depthbuffer) {
        free(framebuffer);
        free(overlay);
        free(antialias);
        free(rain);
        free(depthbuffer);
        return false;
    }
    if (g_night.window_style != NIGHT_WINDOW_STYLE_NATIVE &&
        !night_window_reserve_scratch(w, h)) {
        free(framebuffer);
        free(overlay);
        free(antialias);
        free(rain);
        free(depthbuffer);
        return false;
    }
    free(g_night.framebuffer);
    free(g_night.overlay_framebuffer);
    free(g_night.antialias_buffer);
    free(g_night.rain_buffer);
    free(g_night.depthbuffer);
    g_night.framebuffer = framebuffer;
    g_night.overlay_framebuffer = overlay;
    g_night.antialias_buffer = antialias;
    g_night.rain_buffer = rain;
    g_night.draw_target = framebuffer;
    g_night.depthbuffer = depthbuffer;
    g_night.fb_width = w;
    g_night.fb_height = h;
    return true;
}

static float fxaa_luma(uint32_t pixel) {
    float r = (float)(pixel & 0xFFu) / 255.0f;
    float g = (float)((pixel >> 8) & 0xFFu) / 255.0f;
    float b = (float)((pixel >> 16) & 0xFFu) / 255.0f;
    return 0.299f * r + 0.587f * g + 0.114f * b;
}

static uint32_t fxaa_sample(const uint32_t* source, int32_t width, int32_t height,
                            float x, float y) {
    x = fmaxf(0.0f, fminf(x, (float)(width - 1)));
    y = fmaxf(0.0f, fminf(y, (float)(height - 1)));
    int32_t x0 = (int32_t)floorf(x);
    int32_t y0 = (int32_t)floorf(y);
    float tx = x - (float)x0;
    float ty = y - (float)y0;
    int32_t x1 = x0 + 1;
    int32_t y1 = y0 + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= width) x1 = width - 1;
    if (y1 >= height) y1 = height - 1;
    uint32_t p00 = source[(size_t)y0 * (size_t)width + (size_t)x0];
    uint32_t p10 = source[(size_t)y0 * (size_t)width + (size_t)x1];
    uint32_t p01 = source[(size_t)y1 * (size_t)width + (size_t)x0];
    uint32_t p11 = source[(size_t)y1 * (size_t)width + (size_t)x1];
    uint32_t channels[4];
    for (size_t channel = 0; channel < 4; ++channel) {
        unsigned int shift = (unsigned int)(channel * 8);
        float top = (float)((p00 >> shift) & 0xFFu) * (1.0f - tx) +
                    (float)((p10 >> shift) & 0xFFu) * tx;
        float bottom = (float)((p01 >> shift) & 0xFFu) * (1.0f - tx) +
                       (float)((p11 >> shift) & 0xFFu) * tx;
        channels[channel] = (uint32_t)lrintf(top * (1.0f - ty) + bottom * ty);
    }
    return channels[0] | (channels[1] << 8) | (channels[2] << 16) |
           (channels[3] << 24);
}

static float rain_random(float x, float y) {
    x -= floorf(x / 1000.0f) * 1000.0f;
    y -= floorf(y / 1000.0f) * 1000.0f;
    uint32_t hash = (uint32_t)x * 0x9e3779b9u ^
                    (uint32_t)y * 0x85ebca6bu;
    hash ^= hash >> 16;
    hash *= 0x7feb352du;
    hash ^= hash >> 15;
    hash *= 0x846ca68bu;
    hash ^= hash >> 16;
    return (float)(hash >> 8) * (1.0f / 16777216.0f);
}

static float rain_distance(float x, float y, float scale, float time,
                           float intensity) {
    x *= 0.1f;
    y *= 0.1f;
    x += y * 0.1f;
    y -= time * 500.0f / scale;
    y *= 0.03f;

    float ix = floorf(x);
    y += (ix - floorf(ix * 0.5f) * 2.0f) * 0.5f +
         (rain_random(ix, ix) - 0.5f) * 0.3f;
    float iy = floorf(y);
    x -= ix;
    y -= iy;
    x += (rain_random(iy, ix) * 2.0f - 1.0f) * 0.35f;

    float distance_x = fabsf(x - 0.5f) * 0.8f;
    float distance_y = fabsf(y - 0.5f) * 0.5f;
    float distance = fmaxf(distance_x, distance_y) - 0.1f;
    return rain_random(ix, iy) < 1.0f - 0.9f * intensity ? 1.0f : distance;
}

void night_fb_apply_rain(const uint32_t* source, uint32_t* destination,
                         int32_t width, int32_t height, float time,
                         float intensity) {
    if (!source || !destination || width <= 0 || height <= 0 ||
        !isfinite(time) || !isfinite(intensity) || intensity <= 0.0f ||
        intensity > 1.0f) return;
    static const float scales[] = {1.0f, 1.8f, 2.6f, 4.8f};
    for (int32_t y = 0; y < height; ++y) {
        for (int32_t x = 0; x < width; ++x) {
            float warped_x = (float)x;
            float warped_y = (float)y;
            float rain_sum = 0.0f;
            float add = 0.0f;
            for (size_t layer = 0; layer < sizeof(scales) / sizeof(scales[0]); ++layer) {
                float scale = scales[layer];
                float layer_offset = 500.0f * (float)layer;
                float distance = rain_distance(
                    warped_x * scale + layer_offset,
                    warped_y * scale + layer_offset, scale, time, intensity);
                if (distance < 0.0f) {
                    float drop = (1.0f - expf(distance * 5.0f)) / scale * 2.0f;
                    warped_x += drop * 10.0f;
                    warped_y -= drop * 2.0f;
                    add += 0.15f * drop;
                    rain_sum += (1.0f - rain_sum) * 0.75f;
                }
            }

            uint32_t pixel = fxaa_sample(source, width, height, warped_x, warped_y);
            float red = (float)(pixel & 0xFFu) / 255.0f + add * (2.0f / 3.0f);
            float green = (float)((pixel >> 8) & 0xFFu) / 255.0f + add;
            float blue = (float)((pixel >> 16) & 0xFFu) / 255.0f + add * (4.0f / 3.0f);
            float tint = 0.1f * rain_sum;
            red += (0.62f - red) * tint;
            green += (0.72f - green) * tint;
            blue += (0.82f - blue) * tint;
            uint32_t alpha = pixel & 0xFF000000u;
            uint32_t r = (uint32_t)lrintf(fmaxf(0.0f, fminf(red, 1.0f)) * 255.0f);
            uint32_t g = (uint32_t)lrintf(fmaxf(0.0f, fminf(green, 1.0f)) * 255.0f);
            uint32_t b = (uint32_t)lrintf(fmaxf(0.0f, fminf(blue, 1.0f)) * 255.0f);
            destination[(size_t)y * (size_t)width + (size_t)x] =
                alpha | (b << 16) | (g << 8) | r;
        }
    }
}

void night_fb_apply_fxaa(const uint32_t* source, uint32_t* destination,
                         int32_t width, int32_t height) {
    if (!source || !destination || width <= 0 || height <= 0) return;
    const float minimum_contrast = 0.0312f;
    const float relative_contrast = 0.125f;
    for (int32_t y = 0; y < height; ++y) {
        for (int32_t x = 0; x < width; ++x) {
            size_t index = (size_t)y * (size_t)width + (size_t)x;
            uint32_t center = source[index];
            int32_t left_x = x > 0 ? x - 1 : x;
            int32_t right_x = x + 1 < width ? x + 1 : x;
            int32_t top_y = y > 0 ? y - 1 : y;
            int32_t bottom_y = y + 1 < height ? y + 1 : y;
            float north = fxaa_luma(source[(size_t)top_y * (size_t)width + (size_t)x]);
            float south = fxaa_luma(source[(size_t)bottom_y * (size_t)width + (size_t)x]);
            float west = fxaa_luma(source[(size_t)y * (size_t)width + (size_t)left_x]);
            float east = fxaa_luma(source[(size_t)y * (size_t)width + (size_t)right_x]);
            float nw = fxaa_luma(source[(size_t)top_y * (size_t)width + (size_t)left_x]);
            float ne = fxaa_luma(source[(size_t)top_y * (size_t)width + (size_t)right_x]);
            float sw = fxaa_luma(source[(size_t)bottom_y * (size_t)width + (size_t)left_x]);
            float se = fxaa_luma(source[(size_t)bottom_y * (size_t)width + (size_t)right_x]);
            float luma = fxaa_luma(center);
            float minimum = fminf(luma, fminf(fminf(north, south), fminf(west, east)));
            float maximum = fmaxf(luma, fmaxf(fmaxf(north, south), fmaxf(west, east)));
            float contrast = maximum - minimum;
            if (contrast < fmaxf(minimum_contrast, maximum * relative_contrast)) {
                destination[index] = center;
                continue;
            }

            float direction_x = -((nw + ne) - (sw + se));
            float direction_y = (nw + sw) - (ne + se);
            float reduction = fmaxf((nw + ne + sw + se) * 0.03125f, 0.0078125f);
            float divisor = fminf(fabsf(direction_x), fabsf(direction_y)) + reduction;
            if (divisor <= 0.0f) {
                destination[index] = center;
                continue;
            }
            float reciprocal = 1.0f / divisor;
            direction_x = fmaxf(-8.0f, fminf(8.0f, direction_x * reciprocal));
            direction_y = fmaxf(-8.0f, fminf(8.0f, direction_y * reciprocal));
            float sample_a_x = (float)x + direction_x * (1.0f / 3.0f - 0.5f);
            float sample_a_y = (float)y + direction_y * (1.0f / 3.0f - 0.5f);
            float sample_b_x = (float)x + direction_x * (2.0f / 3.0f - 0.5f);
            float sample_b_y = (float)y + direction_y * (2.0f / 3.0f - 0.5f);
            uint32_t color_a = fxaa_sample(source, width, height, sample_a_x, sample_a_y);
            uint32_t color_b = fxaa_sample(source, width, height, sample_b_x, sample_b_y);
            float luma_a = fxaa_luma(color_a);
            float luma_b = fxaa_luma(color_b);
            if (luma_b < minimum || luma_b > maximum) {
                destination[index] = color_a;
            } else {
                uint32_t channels[4];
                for (size_t channel = 0; channel < 4; ++channel) {
                    unsigned int shift = (unsigned int)(channel * 8);
                    float center_value = (float)((center >> shift) & 0xFFu);
                    float a_value = (float)((color_a >> shift) & 0xFFu);
                    float b_value = (float)((color_b >> shift) & 0xFFu);
                    channels[channel] = (uint32_t)lrintf(
                        center_value * 0.5f + a_value * 0.25f + b_value * 0.25f);
                }
                destination[index] = channels[0] | (channels[1] << 8) |
                    (channels[2] << 16) | (channels[3] << 24);
            }
        }
    }
}

uint32_t* night_fb_set_draw_target(uint32_t* target) {
    uint32_t* previous = g_night.draw_target ? g_night.draw_target : g_night.framebuffer;
    g_night.draw_target = target ? target : g_night.framebuffer;
    return previous;
}

void night_fb_composite_overlay(void) {
    if (!g_night.framebuffer || !g_night.overlay_framebuffer) return;
    size_t pixel_count = (size_t)g_night.fb_width * (size_t)g_night.fb_height;
    for (size_t i = 0; i < pixel_count; ++i) {
        uint32_t source = g_night.overlay_framebuffer[i];
        uint32_t alpha = source >> 24;
        if (alpha == 0) continue;
        uint32_t destination = g_night.framebuffer[i];
        uint32_t inverse_alpha = 255 - alpha;
        uint32_t destination_alpha = destination >> 24;
        uint32_t out_alpha = alpha + (destination_alpha * inverse_alpha + 127) / 255;
        uint32_t red = (source & 0xFF) * alpha +
                       ((destination & 0xFF) * destination_alpha * inverse_alpha + 127) / 255;
        uint32_t green = ((source >> 8) & 0xFF) * alpha +
                         (((destination >> 8) & 0xFF) * destination_alpha * inverse_alpha + 127) / 255;
        uint32_t blue = ((source >> 16) & 0xFF) * alpha +
                        (((destination >> 16) & 0xFF) * destination_alpha * inverse_alpha + 127) / 255;
        if (out_alpha) {
            red = (red + out_alpha / 2) / out_alpha;
            green = (green + out_alpha / 2) / out_alpha;
            blue = (blue + out_alpha / 2) / out_alpha;
        }
        g_night.framebuffer[i] = (out_alpha << 24) | (blue << 16) | (green << 8) | red;
        g_night.overlay_framebuffer[i] = 0;
    }
    g_night.draw_target = g_night.framebuffer;
}

void night_fb_clear(NightColor c) {
    uint32_t* target = g_night.draw_target ? g_night.draw_target : g_night.framebuffer;
    if (!target) return;
    uint32_t packed = pack_rgba(c);
    size_t count = (size_t)g_night.fb_width * (size_t)g_night.fb_height;
    for (size_t i = 0; i < count; ++i) {
        target[i] = packed;
        if (target == g_night.framebuffer && g_night.depthbuffer) {
            g_night.depthbuffer[i] = 1.0e9f;
        }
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

static uint8_t gradient_channel(uint8_t top_left, uint8_t top_right,
                                uint8_t bottom_left, uint8_t bottom_right,
                                float horizontal, float vertical) {
    float top = (float)top_left +
        ((float)top_right - (float)top_left) * horizontal;
    float bottom = (float)bottom_left +
        ((float)bottom_right - (float)bottom_left) * horizontal;
    float value = top + (bottom - top) * vertical;
    if (value < 0.0f) value = 0.0f;
    if (value > 255.0f) value = 255.0f;
    return (uint8_t)(value + 0.5f);
}

void night_fb_fill_gradient_rect(float x, float y, float w, float h,
                                 NightColor top_left, NightColor top_right,
                                 NightColor bottom_left, NightColor bottom_right) {
    if ((!g_night.draw_target && !g_night.framebuffer) ||
        !isfinite(x) || !isfinite(y) || !isfinite(w) || !isfinite(h) ||
        w <= 0.0f || h <= 0.0f) {
        return;
    }

    double right = (double)x + (double)w;
    double bottom = (double)y + (double)h;
    if (right < (double)INT32_MIN || right > (double)INT32_MAX ||
        bottom < (double)INT32_MIN || bottom > (double)INT32_MAX ||
        (double)x < (double)INT32_MIN || (double)x > (double)INT32_MAX ||
        (double)y < (double)INT32_MIN || (double)y > (double)INT32_MAX) {
        return;
    }

    int32_t raw_x0 = (int32_t)floor((double)x);
    int32_t raw_y0 = (int32_t)floor((double)y);
    int32_t raw_x1 = (int32_t)ceil(right);
    int32_t raw_y1 = (int32_t)ceil(bottom);
    int32_t x0 = raw_x0;
    int32_t y0 = raw_y0;
    int32_t x1 = raw_x1;
    int32_t y1 = raw_y1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > g_night.fb_width) x1 = g_night.fb_width;
    if (y1 > g_night.fb_height) y1 = g_night.fb_height;
    if (x0 >= x1 || y0 >= y1) return;

    double horizontal_denominator =
        (double)raw_x1 - (double)raw_x0 - 1.0;
    double vertical_denominator =
        (double)raw_y1 - (double)raw_y0 - 1.0;
    for (int32_t py = y0; py < y1; ++py) {
        float vertical = vertical_denominator > 0.0
            ? (float)(((double)py - (double)raw_y0) / vertical_denominator)
            : 0.5f;
        for (int32_t px = x0; px < x1; ++px) {
            float horizontal = horizontal_denominator > 0.0
                ? (float)(((double)px - (double)raw_x0) /
                          horizontal_denominator)
                : 0.5f;
            NightColor color = {
                gradient_channel(top_left.r, top_right.r,
                                 bottom_left.r, bottom_right.r,
                                 horizontal, vertical),
                gradient_channel(top_left.g, top_right.g,
                                 bottom_left.g, bottom_right.g,
                                 horizontal, vertical),
                gradient_channel(top_left.b, top_right.b,
                                 bottom_left.b, bottom_right.b,
                                 horizontal, vertical),
                gradient_channel(top_left.a, top_right.a,
                                 bottom_left.a, bottom_right.a,
                                 horizontal, vertical)
            };
            blend_pixel(px, py, color);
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
    g_night.draw_target = g_night.framebuffer;
    night_fb_clear(night_rgba(14, 16, 26, 255));
    if (g_night.overlay_framebuffer) {
        memset(g_night.overlay_framebuffer, 0,
               (size_t)g_night.fb_width * (size_t)g_night.fb_height * sizeof(uint32_t));
    }
    g_night.pbr_vertex_count = 0;
}

NIGHT_API void night_end_frame(void) {
    night_systemui_update_and_draw(g_night.delta_time);
    if (g_night.active_backend == NIGHT_BACKEND_DX11 &&
        g_night.window_style == NIGHT_WINDOW_STYLE_NATIVE) {
        g_night.draw_target = g_night.framebuffer;
    } else {
        night_fb_composite_overlay();
        night_window_update_and_draw();
    }

    if (g_night.backend_vt && g_night.backend_vt->present) {
        const uint32_t* pixels = g_night.framebuffer;
        if (g_night.config.rain_intensity > 0.0f &&
            g_night.active_backend != NIGHT_BACKEND_DX11 &&
            g_night.rain_buffer) {
            night_fb_apply_rain(g_night.framebuffer, g_night.rain_buffer,
                                g_night.fb_width, g_night.fb_height,
                                g_night.time_sec, g_night.config.rain_intensity);
            pixels = g_night.rain_buffer;
        }
        if (g_night.config.antialiasing == NIGHT_ANTIALIASING_FXAA &&
            g_night.active_backend != NIGHT_BACKEND_DX11 &&
            g_night.antialias_buffer) {
            night_fb_apply_fxaa(pixels, g_night.antialias_buffer,
                                g_night.fb_width, g_night.fb_height);
            pixels = g_night.antialias_buffer;
        }
        g_night.backend_vt->present(pixels, g_night.fb_width, g_night.fb_height);
    }
#if defined(__EMSCRIPTEN__)
    memcpy(g_night.keys_prev, g_night.keys_down, sizeof(g_night.keys_down));
    memcpy(g_night.mouse_prev, g_night.mouse_down, sizeof(g_night.mouse_down));
    for (int32_t i = 0; i < NIGHT_MAX_GAMEPADS; ++i) {
        g_night.gamepads[i].buttons_previous = g_night.gamepads[i].buttons;
    }
    for (size_t i = 0; i < NIGHT_MAX_TOUCHES; ++i) {
        g_night.touches[i].pressed = false;
        g_night.touches[i].released = false;
    }
#endif
}
