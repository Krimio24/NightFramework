#ifndef NIGHT_HPP
#define NIGHT_HPP

#include "night.h"
#include <string>

namespace night {

enum ImageFormat {
    PNG = NIGHT_IMAGE_PNG
};

class Sprite {
    NightSprite* handle_;

public:
    class Graphics {
        NightSprite** handle_;

    public:
        explicit Graphics(NightSprite** handle) : handle_(handle) {}
        bool load(const char* path, ImageFormat format = PNG) {
            return handle_ && *handle_ &&
                   night_sprite_load(*handle_, path, (NightImageFormat)format);
        }
        bool load(const std::string& path, ImageFormat format = PNG) {
            return load(path.c_str(), format);
        }
    };

    Graphics graphics;

    Sprite() : handle_(night_sprite_create()), graphics(&handle_) {}
    ~Sprite() { night_sprite_destroy(handle_); }
    Sprite(const Sprite&) = delete;
    Sprite& operator=(const Sprite&) = delete;
    Sprite(Sprite&& other) noexcept : handle_(other.handle_), graphics(&handle_) {
        other.handle_ = nullptr;
    }
    Sprite& operator=(Sprite&& other) noexcept {
        if (this != &other) {
            night_sprite_destroy(handle_);
            handle_ = other.handle_;
            other.handle_ = nullptr;
        }
        return *this;
    }

    void setPosition(float x, float y) { night_sprite_set_position(handle_, x, y); }
    bool load(const std::string& path, ImageFormat format = PNG) {
        return graphics.load(path, format);
    }
    void draw() const { night_sprite_draw(handle_); }
};

class Audio {
public:
    static void setListener(NightVec3 pos, NightVec3 forward, NightVec3 up = {0, 1, 0}) {
        night_audio_set_listener(pos, forward, up);
    }
    static void setMasterVolume(float volume) {
        night_audio_set_master_volume(volume);
    }
    static bool playMusic(const char* assetPath, float volume = 1.0f, bool loop = false) {
        return night_audio_music_play(assetPath, volume, loop);
    }
    static bool playMusic(const NightAudioMusicDesc& sound) {
        return night_audio_music_play_desc(&sound);
    }
    static void stopMusic() { night_audio_music_stop(); }
    static void pauseMusic() { night_audio_music_pause(); }
    static void resumeMusic() { night_audio_music_resume(); }
    static bool isMusicPlaying() { return night_audio_music_is_playing(); }
    static void setMusicVolume(float volume) {
        night_audio_music_set_volume(volume);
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
    static bool drawCubePBR(NightVec3 pos, NightVec3 rotRad, NightVec3 scale,
                            NightPBRMaterial material) {
        return night_app_draw_cube_pbr(pos, rotRad, scale, material);
    }
    static void setDirectionalLight(NightDirectionalLight light) {
        night_app_set_directional_light(light);
    }
    static void drawRect2D(NightRect r, NightColor c) { night_app_draw_rect_2d(r, c); }
    static void drawCircle2D(NightVec2 center, float radius, NightColor c) {
        night_app_draw_circle_2d(center, radius, c);
    }
    static void add(const Sprite& sprite) { sprite.draw(); }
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
    static void snackBar(const char* title, const char* msg, float durationSec = 3.0f) {
        night_systemui_snackbar(title, msg, durationSec);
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
    static bool setWindowStyle(NightWindowStyle style) { return night_window_set_style(style); }
    static NightWindowStyle getWindowStyle() { return night_window_get_style(); }
};

class Input {
public:
    static bool gamepadConnected(int32_t index) {
        return night_gamepad_connected(index);
    }
    static bool gamepadButtonDown(int32_t index, NightGamepadButton button) {
        return night_gamepad_button_down(index, button);
    }
    static bool gamepadButtonPressed(int32_t index, NightGamepadButton button) {
        return night_gamepad_button_pressed(index, button);
    }
    static float gamepadAxis(int32_t index, NightGamepadAxis axis) {
        return night_gamepad_axis(index, axis);
    }
    static bool vibrate(float durationSec, float intensity = 1.0f) {
        return night_vibrate(durationSec, intensity);
    }
    static bool gamepadRumble(int32_t index, float lowFrequency,
                              float highFrequency, float durationSec) {
        return night_gamepad_rumble(index, lowFrequency, highFrequency, durationSec);
    }
    static size_t touchCount() { return night_touch_count(); }
    static bool touch(size_t index, NightTouchPoint& point) {
        return night_touch_get(index, &point);
    }
};

} // namespace night

#endif /* NIGHT_HPP */
