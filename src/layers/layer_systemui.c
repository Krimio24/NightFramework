#include "night_internal.h"
#include <stdio.h>
#include <string.h>

typedef struct ThemePalette {
    NightColor surface;
    NightColor border;
    NightColor accent;
    NightColor text;
    NightColor subtext;
    float radius;
} ThemePalette;

static ThemePalette get_palette(NightSystemUITheme theme) {
    ThemePalette p;
    switch (theme) {
        case NIGHT_THEME_MATERIAL_YOU:
        case NIGHT_THEME_MATERIAL_EXPRESSIVE:
            p.surface = night_rgba(40, 34, 58, 238);
            p.border  = night_rgba(180, 150, 255, 210);
            p.accent  = night_rgba(208, 188, 255, 255);
            p.text    = night_rgba(245, 240, 255, 255);
            p.subtext = night_rgba(200, 190, 225, 255);
            p.radius  = 18.0f;
            break;
        case NIGHT_THEME_LIQUID_GLASS:
            p.surface = night_rgba(235, 244, 255, 165);
            p.border  = night_rgba(255, 255, 255, 235);
            p.accent  = night_rgba(10, 132, 255, 255);
            p.text    = night_rgba(18, 22, 32, 255);
            p.subtext = night_rgba(45, 55, 72, 255);
            p.radius  = 22.0f;
            break;
        default:
            p.surface = night_rgba(28, 30, 36, 235);
            p.border  = night_rgba(130, 140, 160, 200);
            p.accent  = night_rgba(120, 220, 160, 255);
            p.text    = night_rgba(255, 255, 255, 255);
            p.subtext = night_rgba(190, 195, 205, 255);
            p.radius  = 10.0f;
            break;
    }
    return p;
}

NIGHT_API void night_systemui_set_theme(NightSystemUITheme theme) {
    g_night.systemui_theme = theme;
}

NIGHT_API NightSystemUITheme night_systemui_get_theme(void) {
    return g_night.systemui_theme;
}

NIGHT_API const char* night_systemui_theme_name(NightSystemUITheme theme) {
    switch (theme) {
        case NIGHT_THEME_MATERIAL_YOU:        return "Material You";
        case NIGHT_THEME_MATERIAL_EXPRESSIVE: return "Material Expressive";
        case NIGHT_THEME_LIQUID_GLASS:        return "LiquidGlass";
        default:                              return "Custom";
    }
}

NIGHT_API void night_systemui_toast(const char* title, const char* message, float duration_sec) {
    snprintf(g_night.toast_title, sizeof(g_night.toast_title), "%s", title ? title : "Notification");
    snprintf(g_night.toast_msg, sizeof(g_night.toast_msg), "%s", message ? message : "");
    g_night.toast_duration = duration_sec > 0.2f ? duration_sec : 3.0f;
    g_night.toast_timer = g_night.toast_duration;
    g_night.snackbar_active = false;
}

NIGHT_API void night_systemui_snackbar(const char* title, const char* message, float duration_sec) {
    night_systemui_toast(title, message, duration_sec);
    g_night.snackbar_active = true;
}

NIGHT_API void night_systemui_dialog(const char* title, const char* body, const char* confirm_label) {
    g_night.dialog_active = true;
    snprintf(g_night.dialog_title, sizeof(g_night.dialog_title), "%s", title ? title : "System");
    snprintf(g_night.dialog_body, sizeof(g_night.dialog_body), "%s", body ? body : "");
    snprintf(g_night.dialog_confirm, sizeof(g_night.dialog_confirm), "%s", confirm_label ? confirm_label : "OK");
}

NIGHT_API bool night_systemui_has_active_dialog(void) {
    return g_night.dialog_active;
}

NIGHT_API void night_systemui_dismiss_dialog(void) {
    g_night.dialog_active = false;
}

void night_systemui_update_and_draw(float dt) {
    uint32_t* previous_target = night_fb_set_draw_target(g_night.overlay_framebuffer);
    ThemePalette pal = get_palette(g_night.systemui_theme);

    if (g_night.toast_timer > 0.0f) {
        g_night.toast_timer -= dt;
        float tw = g_night.snackbar_active ? 500.0f : 380.0f;
        float th = 68.0f;
        if (tw > (float)g_night.fb_width - 24.0f) tw = (float)g_night.fb_width - 24.0f;
        float tx = g_night.snackbar_active
            ? ((float)g_night.fb_width - tw) * 0.5f
            : (float)g_night.fb_width - tw - 20.0f;
        float ty = g_night.snackbar_active
            ? (float)g_night.fb_height - th - 20.0f
            : 20.0f;
        night_fb_fill_rounded_rect(tx, ty, tw, th, pal.radius, pal.border);
        night_fb_fill_rounded_rect(tx + 1.0f, ty + 1.0f, tw - 2.0f, th - 2.0f,
                                   pal.radius - 1.0f, pal.surface);
        night_fb_fill_rect(tx + 12.0f, ty + 14.0f, 4.0f, th - 28.0f, pal.accent);
        night_fb_draw_text(tx + 24.0f, ty + 14.0f, g_night.toast_title, 2.0f, pal.text);
        night_fb_draw_text(tx + 24.0f, ty + 38.0f, g_night.toast_msg, 1.0f, pal.subtext);
    }

    if (g_night.dialog_active) {
        night_fb_fill_rect(0, 0, (float)g_night.fb_width, (float)g_night.fb_height, night_rgba(0, 0, 0, 120));
        float dw = 420.0f;
        float dh = 180.0f;
        float dx = ((float)g_night.fb_width - dw) * 0.5f;
        float dy = ((float)g_night.fb_height - dh) * 0.5f;
        night_fb_fill_rounded_rect(dx, dy, dw, dh, pal.radius, pal.surface);
        night_fb_stroke_rect(dx, dy, dw, dh, 1.5f, pal.border);
        night_fb_draw_text(dx + 22.0f, dy + 22.0f, g_night.dialog_title, 2.0f, pal.text);
        night_fb_draw_text(dx + 22.0f, dy + 58.0f, g_night.dialog_body, 1.0f, pal.subtext);
        NightRect btn = {dx + dw - 120.0f, dy + dh - 52.0f, 96.0f, 34.0f};
        if (night_ui_button(btn, g_night.dialog_confirm, pal.accent, night_rgba(15, 18, 25, 255))) {
            g_night.dialog_active = false;
        }
    }
    night_fb_set_draw_target(previous_target);
}
