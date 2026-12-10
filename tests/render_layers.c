#include "night_internal.h"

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

    NightPBRMaterial material = {night_rgba(255, 255, 255, 255), 0.0f, 0.5f, 1.0f};
    return night_app_draw_cube_pbr(
        night_vec3(0, 0, 0), night_vec3(0, 0, 0), night_vec3(1, 1, 1),
        material) ? 2 : 0;
}
