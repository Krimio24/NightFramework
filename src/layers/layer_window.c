#include "night_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct WindowCanvas {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
    int32_t radius;
} WindowCanvas;

static bool window_style_valid(NightWindowStyle style) {
    return style >= NIGHT_WINDOW_STYLE_NATIVE &&
           style <= NIGHT_WINDOW_STYLE_LIQUID_GLASS;
}

bool night_window_reserve_scratch(int32_t width, int32_t height) {
    if (width <= 0 || height <= 0 ||
        (size_t)width > SIZE_MAX / (size_t)height) {
        return false;
    }
    size_t pixel_count = (size_t)width * (size_t)height;
    if (pixel_count > SIZE_MAX / sizeof(uint32_t)) return false;
    size_t needed = pixel_count * sizeof(uint32_t);
    if (needed <= g_night.window_scratch_capacity) return true;

    uint32_t* scratch = (uint32_t*)realloc(g_night.window_scratch, needed);
    if (!scratch) {
        fprintf(stderr, "[NightFramework] Could not allocate the canvas window buffer.\n");
        return false;
    }
    g_night.window_scratch = scratch;
    g_night.window_scratch_capacity = needed;
    return true;
}

static bool get_canvas(WindowCanvas* canvas) {
    if (!canvas || g_night.fb_width <= 0 || g_night.fb_height <= 0 ||
        g_night.window_style == NIGHT_WINDOW_STYLE_NATIVE) {
        return false;
    }

    int32_t margin = 8;
    int32_t max_margin = (g_night.fb_width - 1) / 2;
    int32_t max_vertical_margin = (g_night.fb_height - 1) / 2;
    if (margin > max_margin) margin = max_margin;
    if (margin > max_vertical_margin) margin = max_vertical_margin;

    canvas->x = margin;
    canvas->y = margin;
    canvas->width = g_night.fb_width - margin * 2;
    canvas->height = g_night.fb_height - margin * 2;
    canvas->radius = g_night.window_style == NIGHT_WINDOW_STYLE_LIQUID_GLASS ? 16 : 12;
    if (canvas->radius > canvas->width / 2) canvas->radius = canvas->width / 2;
    if (canvas->radius > canvas->height / 2) canvas->radius = canvas->height / 2;
    return canvas->width > 0 && canvas->height > 0;
}

void night_window_get_content_rect(int32_t* x, int32_t* y, int32_t* width, int32_t* height) {
    WindowCanvas canvas;
    if (get_canvas(&canvas)) {
        if (x) *x = canvas.x;
        if (y) *y = canvas.y;
        if (width) *width = canvas.width;
        if (height) *height = canvas.height;
        return;
    }
    if (x) *x = 0;
    if (y) *y = 0;
    if (width) *width = g_night.fb_width;
    if (height) *height = g_night.fb_height;
}

NIGHT_API bool night_window_set_style(NightWindowStyle style) {
    if (!window_style_valid(style)) {
        fprintf(stderr, "[NightFramework] Invalid window style: %d\n", (int)style);
        return false;
    }
    if (!g_night.initialized) {
        fprintf(stderr, "[NightFramework] Set the initial window style through NightConfig.\n");
        return false;
    }
    if (style != NIGHT_WINDOW_STYLE_NATIVE &&
        !night_window_reserve_scratch(g_night.fb_width, g_night.fb_height)) {
        return false;
    }
    g_night.window_style = style;
    return true;
}

NIGHT_API NightWindowStyle night_window_get_style(void) {
    return g_night.window_style;
}

static int32_t rounded_row_inset(int32_t row, int32_t width, int32_t height,
                                 int32_t radius) {
    if (radius <= 0) return 0;
    float dy = 0.0f;
    if (row < radius) {
        dy = (float)radius - ((float)row + 0.5f);
    } else if (row >= height - radius) {
        dy = (float)(row - (height - radius)) + 0.5f - (float)radius;
    } else {
        return 0;
    }

    float remaining = (float)(radius * radius) - dy * dy;
    if (remaining <= 0.0f) return radius;
    int32_t inset = (int32_t)ceilf((float)radius - sqrtf(remaining));
    if (inset > width / 2) inset = width / 2;
    return inset;
}

static void copy_content_into_canvas(const WindowCanvas* canvas) {
    for (int32_t row = 0; row < canvas->height; ++row) {
        int32_t inset = rounded_row_inset(row, canvas->width, canvas->height,
                                          canvas->radius);
        int32_t row_end = canvas->width - inset;
        const uint32_t* source_row =
            g_night.window_scratch + (size_t)row * (size_t)g_night.fb_width;
        uint32_t* destination_row =
            g_night.framebuffer +
            (size_t)(canvas->y + row) * (size_t)g_night.fb_width +
            (size_t)canvas->x;
        memcpy(destination_row + inset, source_row + inset,
               (size_t)(row_end - inset) * sizeof(uint32_t));
    }
}

void night_window_update_and_draw(void) {
    WindowCanvas canvas;
    if (!get_canvas(&canvas) || !g_night.framebuffer || !g_night.window_scratch) return;

    size_t pixel_count = (size_t)g_night.fb_width * (size_t)g_night.fb_height;
    memcpy(g_night.window_scratch, g_night.framebuffer,
           pixel_count * sizeof(uint32_t));

    bool liquid_glass = g_night.window_style == NIGHT_WINDOW_STYLE_LIQUID_GLASS;
    NightColor outside = liquid_glass
        ? night_rgba(20, 19, 34, 255)
        : night_rgba(12, 17, 28, 255);
    NightColor border = liquid_glass
        ? night_rgba(106, 126, 166, 255)
        : night_rgba(43, 54, 72, 255);
    NightColor surface = liquid_glass
        ? night_rgba(30, 34, 48, 255)
        : night_rgba(21, 25, 35, 255);

    night_fb_clear(outside);
    night_fb_fill_rounded_rect((float)canvas.x - 1.0f, (float)canvas.y - 1.0f,
                               (float)canvas.width + 2.0f,
                               (float)canvas.height + 2.0f,
                               (float)canvas.radius + 1.0f, border);
    night_fb_fill_rounded_rect((float)canvas.x, (float)canvas.y,
                               (float)canvas.width, (float)canvas.height,
                               (float)canvas.radius, surface);
    copy_content_into_canvas(&canvas);
}
