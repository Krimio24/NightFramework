#ifndef NIGHT_HPP
#define NIGHT_HPP

#include "night.h"
#include <string>

namespace night {

class Audio {
public:
    static void setListener(NightVec3 pos, NightVec3 forward, NightVec3 up = {0, 1, 0}) {
        night_audio_set_listener(pos, forward, up);
    }
    static void setMasterVolume(float volume) {
        night_audio_set_master_volume(volume);
    }
    static NightAudioEventId registerEvent(const NightAudioEventDesc& desc) {
        return night_audio_register_event(&desc);
    }
    static NightAudioVoiceId trigger(const char* name) {
        return night_audio_trigger(name);
    }
    static NightAudioVoiceId triggerAt(const char* name, NightVec3 pos) {
        return night_audio_trigger_at(name, pos);
    }
    static void stopAll() {
        night_audio_stop_all();
    }
};

class AppLayer {
public:
    static void clear(NightColor c) { night_app_clear(c); }
    static void setCamera(NightVec3 eye, NightVec3 target, float fovDeg = 60.0f) {
        night_app_set_camera(eye, target, fovDeg);
    }
    static void drawGrid(int halfExtent, float step, NightColor c) {
        night_app_draw_grid(halfExtent, step, c);
    }
    static void drawLine3D(NightVec3 a, NightVec3 b, NightColor c) {
        night_app_draw_line_3d(a, b, c);
    }
    static void drawCube(NightVec3 pos, NightVec3 rotRad, NightVec3 scale, NightColor c) {
        night_app_draw_cube(pos, rotRad, scale, c);
    }
    static void drawRect2D(NightRect r, NightColor c) { night_app_draw_rect_2d(r, c); }
    static void drawCircle2D(NightVec2 center, float radius, NightColor c) {
        night_app_draw_circle_2d(center, radius, c);
    }
};

class UILayer {
public:
    static void panel(NightRect r, NightColor bg, NightColor border) {
        night_ui_panel(r, bg, border);
    }
    static void label(float x, float y, const char* text, float scale, NightColor c) {
        night_ui_label(x, y, text, scale, c);
    }
    static bool button(NightRect r, const char* labelText, NightColor bg, NightColor fg) {
        return night_ui_button(r, labelText, bg, fg);
    }
    static void progressBar(NightRect r, float progress, NightColor fill, NightColor bg) {
        night_ui_progress_bar(r, progress, fill, bg);
    }
};

class SystemUI {
public:
    static void setTheme(NightSystemUITheme theme) { night_systemui_set_theme(theme); }
    static NightSystemUITheme getTheme() { return night_systemui_get_theme(); }
    static const char* themeName(NightSystemUITheme theme) { return night_systemui_theme_name(theme); }
    static void toast(const char* title, const char* msg, float durationSec = 3.0f) {
        night_systemui_toast(title, msg, durationSec);
    }
    static void dialog(const char* title, const char* body, const char* confirmLabel = "OK") {
        night_systemui_dialog(title, body, confirmLabel);
    }
};

class Framework {
public:
    static bool init(const NightConfig& cfg) { return night_init(&cfg); }
    static void shutdown() { night_shutdown(); }
    static bool pollEvents() { return night_poll_events(); }
    static void beginFrame() { night_begin_frame(); }
    static void endFrame() { night_end_frame(); }
    static bool setBackend(NightBackend backend) { return night_set_backend(backend); }
    static NightBackend getBackend() { return night_get_backend(); }
    static NightPlatform getPlatform() { return night_get_platform(); }
};

} // namespace night

#endif /* NIGHT_HPP */
