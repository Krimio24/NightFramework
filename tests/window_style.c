#include "night_internal.h"
#include <stdlib.h>
#include <string.h>

int main(void) {
    NightConfig config = night_default_config();
    if (config.window_style != NIGHT_WINDOW_STYLE_NATIVE) return 1;

    memset(&g_night, 0, sizeof(g_night));
    g_night.config = config;
    g_night.config.title = "Window style test";
    g_night.initialized = true;
    g_night.fb_width = 160;
    g_night.fb_height = 100;
    size_t pixel_count = (size_t)g_night.fb_width * (size_t)g_night.fb_height;
    g_night.framebuffer = (uint32_t*)malloc(pixel_count * sizeof(uint32_t));
    g_night.depthbuffer = (float*)malloc(pixel_count * sizeof(float));
    if (!g_night.framebuffer || !g_night.depthbuffer) return 2;
    for (size_t i = 0; i < pixel_count; ++i) {
        g_night.framebuffer[i] = 0xFF00FF00u;
        g_night.depthbuffer[i] = 0.0f;
    }
    g_night.framebuffer[20 * g_night.fb_width + 20] = 0xFF112233u;

    if (!night_window_set_style(NIGHT_WINDOW_STYLE_LIQUID_GLASS) ||
        night_window_get_style() != NIGHT_WINDOW_STYLE_LIQUID_GLASS) return 3;
    int32_t content_x;
    int32_t content_y;
    int32_t content_width;
    int32_t content_height;
    night_window_get_content_rect(&content_x, &content_y, &content_width, &content_height);
    if (content_x != 8 || content_y != 8 ||
        content_width != g_night.fb_width - 16 ||
        content_height != g_night.fb_height - 16) return 4;
    night_window_update_and_draw();
    if (g_night.framebuffer[0] == 0xFF00FF00u ||
        g_night.framebuffer[(size_t)content_y * (size_t)g_night.fb_width +
                            (size_t)content_x] == 0xFF00FF00u ||
        g_night.framebuffer[(size_t)(content_y + 20) * (size_t)g_night.fb_width +
                            (size_t)(content_x + 20)] != 0xFF112233u ||
        g_night.framebuffer[(size_t)(content_y + content_height / 2) *
                            (size_t)g_night.fb_width + (size_t)(content_x + content_width / 2)] !=
            0xFF00FF00u) return 4;

    if (!night_window_set_style(NIGHT_WINDOW_STYLE_NATIVE) ||
        night_window_get_style() != NIGHT_WINDOW_STYLE_NATIVE) return 5;
    for (size_t i = 0; i < pixel_count; ++i) g_night.framebuffer[i] = 0xFF00FF00u;
    night_window_update_and_draw();
    if (g_night.framebuffer[0] != 0xFF00FF00u) return 6;

    free(g_night.window_scratch);
    free(g_night.framebuffer);
    free(g_night.depthbuffer);
    memset(&g_night, 0, sizeof(g_night));
    return 0;
}
