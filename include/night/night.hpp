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
    bool setScale(float x, float y) { return night_sprite_set_scale(handle_, x, y); }
    bool load(const std::string& path, ImageFormat format = PNG) {
        return graphics.load(path, format);
    }
    bool loadSparrow(const std::string& imagePath, const std::string& atlasPath,
                     const std::string& animationPrefix, float framesPerSecond = 24.0f,
                     bool loop = true) {
        return night_sprite_load_sparrow(handle_, imagePath.c_str(), atlasPath.c_str(),
                                         animationPrefix.c_str(), framesPerSecond, loop);
    }
    bool loadTextureAtlas(const std::string& imagePath, const std::string& atlasPath) {
        return night_sprite_load_texture_atlas(handle_, imagePath.c_str(), atlasPath.c_str());
    }
    bool loadAnimateAtlas(const std::string& imagePath, const std::string& atlasPath,
                          const std::string& animationPath,
                          const std::string& initialAnimation, bool loop = true) {
        return night_sprite_load_animate_atlas(handle_, imagePath.c_str(), atlasPath.c_str(),
            animationPath.c_str(), initialAnimation.c_str(), loop);
    }
    bool addAnimation(const std::string& name, const size_t* frameIndices,
                      size_t frameCount, float framesPerSecond, bool loop = true) {
        return night_sprite_add_animation(handle_, name.c_str(), frameIndices, frameCount,
                                          framesPerSecond, loop);
    }
    bool playAnimation(const std::string& name, bool loop = true) {
        return night_sprite_play_animation(handle_, name.c_str(), loop);
    }
    bool play(const std::string& animationPrefix, float framesPerSecond = 24.0f,
              bool loop = true) {
        return night_sprite_play(handle_, animationPrefix.c_str(), framesPerSecond, loop);
    }
    void update(float deltaTime) { night_sprite_update(handle_, deltaTime); }
    size_t frameCount() const { return night_sprite_frame_count(handle_); }
    size_t frameIndex() const { return night_sprite_frame_index(handle_); }
    void draw() const { night_sprite_draw(handle_); }
};

class Font {
    NightFont* handle_;

public:
    Font() : handle_(nullptr) {}
    ~Font() { night_font_destroy(handle_); }
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;
    Font(Font&& other) noexcept : handle_(other.handle_) {
        other.handle_ = nullptr;
    }
    Font& operator=(Font&& other) noexcept {
        if (this != &other) {
            night_font_destroy(handle_);
            handle_ = other.handle_;
            other.handle_ = nullptr;
        }
        return *this;
    }

    bool load(const char* assetPath, int pixelHeight) {
        NightFont* loaded = night_font_load(assetPath, pixelHeight);
        if (!loaded) return false;
        night_font_destroy(handle_);
        handle_ = loaded;
        return true;
    }
    bool load(const std::string& assetPath, int pixelHeight) {
        return load(assetPath.c_str(), pixelHeight);
    }
    void draw(float x, float y, const char* text, float scale, NightColor color) const {
        night_font_draw(handle_, x, y, text, scale, color);
    }
    void draw(float x, float y, const std::string& text, float scale,
              NightColor color) const {
        draw(x, y, text.c_str(), scale, color);
    }
    float measure(const char* text, float scale = 1.0f) const {
        return night_font_measure(handle_, text, scale);
    }
    float measure(const std::string& text, float scale = 1.0f) const {
        return measure(text.c_str(), scale);
    }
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
    static void drawGradientRect2D(NightRect r, NightColor topLeft,
                                   NightColor topRight, NightColor bottomLeft,
                                   NightColor bottomRight) {
        night_app_draw_gradient_rect_2d(
            r, topLeft, topRight, bottomLeft, bottomRight);
    }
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
    static bool setAntialiasing(NightAntialiasing mode) {
        return night_set_antialiasing(mode);
    }
    static NightAntialiasing getAntialiasing() { return night_get_antialiasing(); }
    static bool setRainIntensity(float intensity) {
        return night_set_rain_intensity(intensity);
    }
    static float getRainIntensity() { return night_get_rain_intensity(); }
    static bool rayTracedShadowsSupported() {
        return night_ray_traced_shadows_supported();
    }
    static bool setRayTracedShadows(bool enabled) {
        return night_set_ray_traced_shadows(enabled);
    }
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
    static NightHaptics* createHaptics() {
        return night_haptics_create();
    }
    static bool loadHaptics(NightHaptics* haptics, const char* assetPath) {
        return night_haptics_load(haptics, assetPath);
    }
    static bool loadHaptics(NightHaptics* haptics, const std::string& assetPath) {
        return loadHaptics(haptics, assetPath.c_str());
    }
    static bool playHaptics(NightHaptics* haptics, int32_t gamepadIndex = -1) {
        return night_haptics_play(haptics, gamepadIndex);
    }
    static bool updateHaptics(NightHaptics* haptics, float deltaTime) {
        return night_haptics_update(haptics, deltaTime);
    }
    static void stopHaptics(NightHaptics* haptics) {
        night_haptics_stop(haptics);
    }
    static void destroyHaptics(NightHaptics* haptics) {
        night_haptics_destroy(haptics);
    }
    static size_t touchCount() { return night_touch_count(); }
    static bool touch(size_t index, NightTouchPoint& point) {
        return night_touch_get(index, &point);
    }
};

} // namespace night

#endif /* NIGHT_HPP */
