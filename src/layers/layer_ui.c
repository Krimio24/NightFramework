#include "night_internal.h"

NIGHT_API void night_ui_panel(NightRect rect, NightColor bg_color, NightColor border_color) {
    uint32_t* previous_target = night_fb_set_draw_target(g_night.overlay_framebuffer);
    night_fb_fill_rounded_rect(rect.x, rect.y, rect.w, rect.h, 8.0f, bg_color);
    if (border_color.a > 0) {
        night_fb_stroke_rect(rect.x, rect.y, rect.w, rect.h, 1.5f, border_color);
    }
    night_fb_set_draw_target(previous_target);
}

NIGHT_API void night_ui_label(float x, float y, const char* text, float scale, NightColor color) {
    uint32_t* previous_target = night_fb_set_draw_target(g_night.overlay_framebuffer);
    night_fb_draw_text(x, y, text, scale, color);
    night_fb_set_draw_target(previous_target);
}

NIGHT_API void night_ui_label_font(const NightFont* font, float x, float y,
                                   const char* text, float scale, NightColor color) {
    uint32_t* previous_target = night_fb_set_draw_target(g_night.overlay_framebuffer);
    night_font_draw(font, x, y, text, scale, color);
    night_fb_set_draw_target(previous_target);
}

NIGHT_API bool night_ui_button(NightRect rect, const char* label, NightColor bg_color, NightColor text_color) {
    NightVec2 mp = night_mouse_pos();
    bool hovered = (mp.x >= rect.x && mp.x <= rect.x + rect.w && mp.y >= rect.y && mp.y <= rect.y + rect.h);
    uint32_t* previous_target = night_fb_set_draw_target(g_night.overlay_framebuffer);
    NightColor draw_bg = bg_color;
    if (hovered) {
        draw_bg.r = (uint8_t)(draw_bg.r + 25 > 255 ? 255 : draw_bg.r + 25);
        draw_bg.g = (uint8_t)(draw_bg.g + 25 > 255 ? 255 : draw_bg.g + 25);
        draw_bg.b = (uint8_t)(draw_bg.b + 25 > 255 ? 255 : draw_bg.b + 25);
    }
    night_fb_fill_rounded_rect(rect.x, rect.y, rect.w, rect.h, 6.0f, draw_bg);
    if (label) {
        float tw = night_fb_measure_text(label, 2.0f);
        float tx = rect.x + (rect.w - tw) * 0.5f;
        float ty = rect.y + (rect.h - 14.0f) * 0.5f;
        night_fb_draw_text(tx, ty, label, 2.0f, text_color);
    }
    night_fb_set_draw_target(previous_target);
    return hovered && night_mouse_clicked(0);
}

NIGHT_API void night_ui_progress_bar(NightRect rect, float progress_0_to_1, NightColor fill_color, NightColor bg_color) {
    uint32_t* previous_target = night_fb_set_draw_target(g_night.overlay_framebuffer);
    if (progress_0_to_1 < 0.0f) progress_0_to_1 = 0.0f;
    if (progress_0_to_1 > 1.0f) progress_0_to_1 = 1.0f;
    night_fb_fill_rounded_rect(rect.x, rect.y, rect.w, rect.h, 4.0f, bg_color);
    if (progress_0_to_1 > 0.01f) {
        night_fb_fill_rounded_rect(rect.x + 2.0f, rect.y + 2.0f, (rect.w - 4.0f) * progress_0_to_1, rect.h - 4.0f, 3.0f, fill_color);
    }
    night_fb_set_draw_target(previous_target);
}
