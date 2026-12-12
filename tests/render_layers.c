#include "night_internal.h"

#include <stdlib.h>

int main(void) {
    uint32_t framebuffer[1] = {0xff000000u};
    uint32_t overlay[1] = {0x80ffffffu};
    g_night.fb_width = 1;
    g_night.fb_height = 1;
    g_night.framebuffer = framebuffer;
    g_night.overlay_framebuffer = overlay;
    g_night.draw_target = framebuffer;

    night_fb_composite_overlay();
    if (framebuffer[0] != 0xff808080u || overlay[0] != 0) return 1;

    uint32_t jagged[25];
    uint32_t smoothed[25];
    for (int32_t y = 0; y < 5; ++y) {
        for (int32_t x = 0; x < 5; ++x) {
            jagged[y * 5 + x] = x > y ? 0xffffffffu : 0xff000000u;
        }
    }
    night_fb_apply_fxaa(jagged, smoothed, 5, 5);
    bool blended_edge = false;
    for (size_t i = 0; i < 25; ++i) {
        uint32_t red = smoothed[i] & 0xFFu;
        if (red > 0 && red < 255) blended_edge = true;
    }
    if (!blended_edge) return 2;

    uint32_t rain_source[32 * 32];
    uint32_t rain_output[32 * 32];
    for (size_t i = 0; i < 32 * 32; ++i) {
        rain_source[i] = 0xff404040u;
    }
    night_fb_apply_rain(rain_source, rain_output, 32, 32, 0.25f, 1.0f);
    bool rain_changed_pixel = false;
    for (size_t i = 0; i < 32 * 32; ++i) {
        if (rain_output[i] != rain_source[i]) rain_changed_pixel = true;
        if ((rain_output[i] >> 24) != 0xffu) return 3;
    }
    if (!rain_changed_pixel) return 4;

    uint32_t gradient_framebuffer[3] = {0, 0, 0};
    g_night.fb_width = 1;
    g_night.fb_height = 3;
    g_night.framebuffer = gradient_framebuffer;
    g_night.draw_target = gradient_framebuffer;
    NightColor gradient_top = night_rgba(0, 0, 0, 255);
    NightColor gradient_bottom = night_rgba(255, 255, 255, 255);
    night_app_draw_gradient_rect_2d(
        (NightRect){0, 0, 1, 3}, gradient_top, gradient_top,
        gradient_bottom, gradient_bottom);
    if (gradient_framebuffer[0] != 0xff000000u ||
        gradient_framebuffer[1] != 0xff808080u ||
        gradient_framebuffer[2] != 0xffffffffu) return 5;

    uint32_t gradient_corners[4] = {0, 0, 0, 0};
    g_night.fb_width = 2;
    g_night.fb_height = 2;
    g_night.framebuffer = gradient_corners;
    g_night.draw_target = gradient_corners;
    NightColor top_right = night_rgba(0, 255, 0, 255);
    NightColor bottom_left = night_rgba(0, 0, 255, 255);
    NightColor bottom_right = night_rgba(255, 255, 255, 255);
    night_app_draw_gradient_rect_2d(
        (NightRect){0, 0, 2, 2}, gradient_top, top_right,
        bottom_left, bottom_right);
    if (gradient_corners[0] != 0xff000000u ||
        gradient_corners[1] != 0xff00ff00u ||
        gradient_corners[2] != 0xffff0000u ||
        gradient_corners[3] != 0xffffffffu) return 6;

    NightColor fog_color = night_rgba(120, 150, 180, 255);
    if (night_app_set_fog(fog_color, 30.0f, 20.0f) || g_night.fog_enabled) return 7;
    if (!night_app_set_fog(fog_color, 10.0f, 50.0f) ||
        !g_night.fog_enabled || g_night.fog_start != 10.0f ||
        g_night.fog_end != 50.0f || g_night.fog_color.r != fog_color.r) return 8;

    NightVec3 model_vertices[] = {
        {0, 0, 0}, {0, 0, 0}, {0, 0, 0},
        {0, 0, 0}, {1, 0, 0}, {0, 1, 0}
    };
    NightModel* model = night_model_create(model_vertices, 6);
    NightBackend saved_backend = g_night.active_backend;
    NightWindowStyle saved_style = g_night.window_style;
    g_night.active_backend = NIGHT_BACKEND_DX11;
    g_night.window_style = NIGHT_WINDOW_STYLE_NATIVE;
    bool model_drawn = model && night_app_draw_model_pbr(
        model, night_vec3(0, 0, 0), night_vec3(0, 0, 0),
        night_vec3(1, 1, 1),
        (NightPBRMaterial){night_rgba(180, 160, 120, 255), 0.0f, 0.8f, 1.0f});
    bool degenerate_skipped = model_drawn && g_night.pbr_vertex_count == 3;
    night_model_destroy(model);
    free(g_night.pbr_vertices);
    g_night.pbr_vertices = NULL;
    g_night.pbr_vertex_count = 0;
    g_night.pbr_vertex_capacity = 0;
    g_night.active_backend = saved_backend;
    g_night.window_style = saved_style;
    g_night.camera_set = false;
    if (!degenerate_skipped) return 9;

    NightPBRMaterial material = {night_rgba(255, 255, 255, 255), 0.0f, 0.5f, 1.0f};
    return night_app_draw_cube_pbr(
        night_vec3(0, 0, 0), night_vec3(0, 0, 0), night_vec3(1, 1, 1),
        material) ? 10 : 0;
}
