#include "night_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
#endif

#if defined(__EMSCRIPTEN__)
  #include <emscripten.h>
#endif

NightState g_night = {0};

static NightPlatform detect_platform(void) {
#if defined(_GAMING_XBOX) || defined(_XBOX_ONE)
    return NIGHT_PLATFORM_XBOX;
#elif defined(_WIN32)
    return NIGHT_PLATFORM_WINDOWS;
#elif defined(__ANDROID__)
    return NIGHT_PLATFORM_ANDROID;
#elif defined(__APPLE__)
  #include <TargetConditionals.h>
  #if TARGET_OS_IPHONE
    return NIGHT_PLATFORM_IOS;
  #else
    return NIGHT_PLATFORM_MACOS;
  #endif
#elif defined(__EMSCRIPTEN__) || defined(__wasm__)
    return NIGHT_PLATFORM_WEB;
#elif defined(__SWITCH__) || defined(__NX__)
    return NIGHT_PLATFORM_SWITCH;
#elif defined(__linux__)
    return NIGHT_PLATFORM_LINUX;
#else
    return NIGHT_PLATFORM_UNKNOWN;
#endif
}

static NightBackend default_backend_for_platform(NightPlatform p) {
    switch (p) {
        case NIGHT_PLATFORM_WINDOWS: return NIGHT_BACKEND_DX11;
        case NIGHT_PLATFORM_XBOX:    return NIGHT_BACKEND_DX12;
        case NIGHT_PLATFORM_ANDROID:
            return NIGHT_BACKEND_CPU;
        case NIGHT_PLATFORM_IOS:
        case NIGHT_PLATFORM_MACOS:   return NIGHT_BACKEND_METAL;
        case NIGHT_PLATFORM_WEB:     return NIGHT_BACKEND_WEBGL2;
        case NIGHT_PLATFORM_SWITCH:  return NIGHT_BACKEND_VULKAN;
        default:                     return NIGHT_BACKEND_CPU;
    }
}

static const NightBackendVTable* get_vt_for_backend(NightBackend b) {
    switch (b) {
        case NIGHT_BACKEND_DX11:     return night_backend_dx11_vt();
        case NIGHT_BACKEND_DX12:
        case NIGHT_BACKEND_VULKAN:
        case NIGHT_BACKEND_OPENGL:
        case NIGHT_BACKEND_OPENGLES:
        case NIGHT_BACKEND_WEBGL2:
        case NIGHT_BACKEND_WEBGL1:   return night_backend_webgl_vt();
        case NIGHT_BACKEND_METAL:    return night_backend_metal_vt();
        case NIGHT_BACKEND_CPU:
        default:                     return night_backend_cpu_vt();
    }
}

NIGHT_API NightConfig night_default_config(void) {
    NightConfig cfg;
    cfg.title = "NightFramework App";
    cfg.assetsPak = NULL;
    cfg.startupMusic = NULL;
    cfg.startupMusicVolume = 1.0f;
    cfg.startupMusicLoop = false;
    cfg.startupMusicHaptics = false;
    cfg.width = 1280;
    cfg.height = 720;
    cfg.preferred_backend = NIGHT_BACKEND_AUTO;
    cfg.system_ui_theme = NIGHT_THEME_MATERIAL_EXPRESSIVE;
    cfg.window_style = NIGHT_WINDOW_STYLE_NATIVE;
    cfg.enable_audio = true;
    cfg.vsync = true;
    cfg.resizable = true;
    cfg.antialiasing = NIGHT_ANTIALIASING_FXAA;
    cfg.enable_ray_traced_shadows = true;
    cfg.rain_intensity = 0.0f;
    return cfg;
}

NIGHT_API NightPlatform night_get_platform(void) {
    return g_night.platform != NIGHT_PLATFORM_UNKNOWN ? g_night.platform : detect_platform();
}

NIGHT_API const char* night_platform_name(NightPlatform platform) {
    switch (platform) {
        case NIGHT_PLATFORM_WINDOWS: return "Windows";
        case NIGHT_PLATFORM_XBOX:    return "Xbox";
        case NIGHT_PLATFORM_ANDROID: return "Android";
        case NIGHT_PLATFORM_IOS:     return "iOS";
        case NIGHT_PLATFORM_MACOS:   return "macOS";
        case NIGHT_PLATFORM_WEB:     return "WebAssembly";
        case NIGHT_PLATFORM_SWITCH:  return "Nintendo Switch";
        case NIGHT_PLATFORM_LINUX:   return "Linux";
        default:                     return "Unknown";
    }
}

NIGHT_API NightBackend night_get_backend(void) {
    return g_night.active_backend;
}

NIGHT_API const char* night_backend_name(NightBackend backend) {
    switch (backend) {
        case NIGHT_BACKEND_AUTO:     return "Auto";
        case NIGHT_BACKEND_DX11:     return "DirectX 11";
        case NIGHT_BACKEND_DX12:     return "DirectX 12";
        case NIGHT_BACKEND_VULKAN:   return "Vulkan";
        case NIGHT_BACKEND_OPENGL:   return "OpenGL";
        case NIGHT_BACKEND_OPENGLES: return "OpenGL ES";
        case NIGHT_BACKEND_METAL:    return "Metal";
        case NIGHT_BACKEND_WEBGL2:   return "WebGL 2";
        case NIGHT_BACKEND_WEBGL1:   return "WebGL 1";
        case NIGHT_BACKEND_CPU:      return "CPU Software";
        default:                     return "Unknown";
    }
}

NIGHT_API bool night_is_backend_supported(NightBackend backend) {
    NightPlatform p = night_get_platform();
    if (backend == NIGHT_BACKEND_CPU) return true;
    switch (p) {
        case NIGHT_PLATFORM_WINDOWS:
            return backend == NIGHT_BACKEND_DX11;
        case NIGHT_PLATFORM_ANDROID:
            return backend == NIGHT_BACKEND_CPU;
        case NIGHT_PLATFORM_LINUX:
            return backend == NIGHT_BACKEND_CPU;
        case NIGHT_PLATFORM_IOS:
        case NIGHT_PLATFORM_MACOS:
            return backend == NIGHT_BACKEND_METAL && night_backend_metal_vt() != NULL;
        case NIGHT_PLATFORM_WEB:
#if defined(__EMSCRIPTEN__)
            return backend == NIGHT_BACKEND_WEBGL2 && night_backend_webgl_vt() != NULL;
#else
            return false;
#endif
        default:
            return false;
    }
}

NIGHT_API bool night_set_backend(NightBackend backend) {
    if (backend == NIGHT_BACKEND_AUTO) {
        backend = default_backend_for_platform(g_night.platform);
    }
    if (!g_night.native_window || !night_is_backend_supported(backend)) {
        return false;
    }
    const NightBackendVTable* next_vt = get_vt_for_backend(backend);
    if (!next_vt) return false;

    if (g_night.backend_vt && g_night.backend_vt->shutdown) {
        g_night.backend_vt->shutdown();
    }
    if (next_vt->init && next_vt->init(g_night.native_window, g_night.width, g_night.height, g_night.config.vsync)) {
        g_night.backend_vt = next_vt;
        g_night.active_backend = backend;
        return true;
    }
    if (next_vt->shutdown) {
        next_vt->shutdown();
    }

    fprintf(stderr, "[NightFramework] %s initialization failed; falling back to CPU rendering.\n",
            night_backend_name(backend));
    const NightBackendVTable* cpu_vt = night_backend_cpu_vt();
    if (cpu_vt && cpu_vt->init(g_night.native_window, g_night.width, g_night.height, g_night.config.vsync)) {
        g_night.backend_vt = cpu_vt;
        g_night.active_backend = NIGHT_BACKEND_CPU;
        return false;
    }
    return false;
}

NIGHT_API bool night_set_antialiasing(NightAntialiasing mode) {
    if (mode != NIGHT_ANTIALIASING_NONE && mode != NIGHT_ANTIALIASING_FXAA) {
        return false;
    }
    if (!g_night.initialized) return false;
    if (mode == NIGHT_ANTIALIASING_FXAA && !g_night.antialias_buffer) {
        size_t count = (size_t)g_night.fb_width * (size_t)g_night.fb_height;
        if (!count || count > SIZE_MAX / sizeof(uint32_t)) return false;
        g_night.antialias_buffer = (uint32_t*)malloc(count * sizeof(uint32_t));
        if (!g_night.antialias_buffer) return false;
    } else if (mode == NIGHT_ANTIALIASING_NONE) {
        free(g_night.antialias_buffer);
        g_night.antialias_buffer = NULL;
    }
    g_night.config.antialiasing = mode;
    return true;
}

NIGHT_API NightAntialiasing night_get_antialiasing(void) {
    return g_night.config.antialiasing;
}

NIGHT_API bool night_set_rain_intensity(float intensity) {
    if (!isfinite(intensity) || intensity < 0.0f || intensity > 1.0f ||
        !g_night.initialized) {
        return false;
    }
    if (intensity > 0.0f && !g_night.rain_buffer) {
        size_t count = (size_t)g_night.fb_width * (size_t)g_night.fb_height;
        if (!count || count > SIZE_MAX / sizeof(uint32_t)) return false;
        g_night.rain_buffer = (uint32_t*)malloc(count * sizeof(uint32_t));
        if (!g_night.rain_buffer) return false;
    } else if (intensity == 0.0f) {
        free(g_night.rain_buffer);
        g_night.rain_buffer = NULL;
    }
    g_night.config.rain_intensity = intensity;
    return true;
}

NIGHT_API float night_get_rain_intensity(void) {
    return g_night.config.rain_intensity;
}

NIGHT_API bool night_ray_traced_shadows_supported(void) {
    return night_dxr_shadows_supported();
}

NIGHT_API bool night_set_ray_traced_shadows(bool enabled) {
    if (!g_night.initialized) return false;
    if (enabled && (g_night.active_backend != NIGHT_BACKEND_DX11 ||
                    !night_dxr_shadows_supported())) {
        fprintf(stderr, "[NightFramework] Ray-traced shadows require DXR-capable hardware and the DirectX backend.\n");
        return false;
    }
    g_night.config.enable_ray_traced_shadows = enabled;
    return true;
}

static double g_last_time = 0.0;

#if defined(__EMSCRIPTEN__)
static NightGameCallbacks g_web_callbacks;

static void night_web_frame(void* user_data) {
    NightGameCallbacks* callbacks = (NightGameCallbacks*)user_data;
    if (!night_poll_events()) {
        if (callbacks->on_shutdown) {
            callbacks->on_shutdown(callbacks->user_data);
        }
        night_shutdown();
        emscripten_cancel_main_loop();
        return;
    }
    if (callbacks->on_update) {
        callbacks->on_update(night_get_delta_time(), callbacks->user_data);
    }
    night_begin_frame();
    if (callbacks->on_render) {
        callbacks->on_render(callbacks->user_data);
    }
    night_end_frame();
}
#endif

NIGHT_API bool night_init(const NightConfig* config) {
    if (g_night.initialized) return true;
    memset(&g_night, 0, sizeof(g_night));

    g_night.config = config ? *config : night_default_config();
    if (g_night.config.antialiasing != NIGHT_ANTIALIASING_NONE &&
        g_night.config.antialiasing != NIGHT_ANTIALIASING_FXAA) {
        fprintf(stderr, "[NightFramework] Invalid antialiasing mode: %d\n",
                (int)g_night.config.antialiasing);
        memset(&g_night, 0, sizeof(g_night));
        return false;
    }
    if (!isfinite(g_night.config.rain_intensity) ||
        g_night.config.rain_intensity < 0.0f ||
        g_night.config.rain_intensity > 1.0f) {
        fprintf(stderr, "[NightFramework] Rain intensity must be between 0.0 and 1.0.\n");
        memset(&g_night, 0, sizeof(g_night));
        return false;
    }
    if (g_night.config.window_style < NIGHT_WINDOW_STYLE_NATIVE ||
        g_night.config.window_style > NIGHT_WINDOW_STYLE_LIQUID_GLASS) {
        fprintf(stderr, "[NightFramework] Invalid window style: %d\n",
                (int)g_night.config.window_style);
        memset(&g_night, 0, sizeof(g_night));
        return false;
    }
    g_night.platform = detect_platform();
    g_night.width = g_night.config.width > 0 ? g_night.config.width : 1280;
    g_night.height = g_night.config.height > 0 ? g_night.config.height : 720;
    g_night.systemui_theme = g_night.config.system_ui_theme;
    g_night.window_style = g_night.config.window_style;
    g_night.directional_light.direction = night_vec3(-0.45f, -1.0f, -0.3f);
    g_night.directional_light.color = night_rgba(255, 244, 224, 255);
    g_night.directional_light.intensity = 4.0f;

    if (!night_platform_window_create(g_night.config.title ? g_night.config.title : "NightFramework",
                                      g_night.width, g_night.height, g_night.config.resizable)) {
        return false;
    }

    if (g_night.config.assetsPak && g_night.config.assetsPak[0] &&
        !night_assets_open(g_night.config.assetsPak)) {
        fprintf(stderr, "[NightFramework] Could not open asset pack: %s\n", g_night.config.assetsPak);
        night_platform_window_destroy();
        return false;
    }

    if (!night_fb_resize(g_night.width, g_night.height)) {
        night_assets_close();
        night_platform_window_destroy();
        return false;
    }

    NightBackend desired = g_night.config.preferred_backend;
    if (desired == NIGHT_BACKEND_AUTO) {
        desired = default_backend_for_platform(g_night.platform);
    }
    if (!night_is_backend_supported(desired)) {
        fprintf(stderr, "[NightFramework] %s is not available on this build; using CPU rendering.\n",
                night_backend_name(desired));
        desired = NIGHT_BACKEND_CPU;
    }
    night_set_backend(desired);
    if (!g_night.backend_vt) {
        if (g_night.backend_vt && g_night.backend_vt->shutdown) {
            g_night.backend_vt->shutdown();
        }
        night_assets_close();
        night_platform_window_destroy();
        free(g_night.framebuffer);
        free(g_night.overlay_framebuffer);
        free(g_night.antialias_buffer);
        free(g_night.rain_buffer);
        free(g_night.depthbuffer);
        free(g_night.window_scratch);
        free(g_night.pbr_vertices);
        memset(&g_night, 0, sizeof(g_night));
        return false;
    }

    if (g_night.config.enable_audio) {
        night_audio_init(44100);
        if (g_night.config.startupMusic && g_night.config.startupMusic[0]) {
            NightAudioMusicDesc music = {0};
            music.assetPath = g_night.config.startupMusic;
            music.volume = g_night.config.startupMusicVolume;
            music.loop = g_night.config.startupMusicLoop;
            music.musicHaptics = g_night.config.startupMusicHaptics;
            night_audio_music_play_desc(&music);
        }
    }

    g_last_time = night_platform_get_time_sec();
    g_night.delta_time = 0.016f;
    g_night.initialized = true;
    return true;
}

NIGHT_API void night_shutdown(void) {
    if (!g_night.initialized) return;
    if (g_night.config.enable_audio) {
        night_audio_shutdown();
    }
    night_assets_close();
    if (g_night.backend_vt && g_night.backend_vt->shutdown) {
        g_night.backend_vt->shutdown();
    }
    night_platform_window_destroy();
    free(g_night.framebuffer);
    free(g_night.overlay_framebuffer);
    free(g_night.antialias_buffer);
    free(g_night.rain_buffer);
    free(g_night.depthbuffer);
    free(g_night.window_scratch);
    free(g_night.pbr_vertices);
    memset(&g_night, 0, sizeof(g_night));
}

NIGHT_API bool night_poll_events(void) {
#if !defined(__EMSCRIPTEN__)
    memcpy(g_night.keys_prev, g_night.keys_down, sizeof(g_night.keys_down));
    memcpy(g_night.mouse_prev, g_night.mouse_down, sizeof(g_night.mouse_down));
    for (int32_t i = 0; i < NIGHT_MAX_GAMEPADS; ++i) {
        g_night.gamepads[i].buttons_previous = g_night.gamepads[i].buttons;
    }
#endif
    for (size_t i = 0; i < NIGHT_MAX_TOUCHES; ++i) {
#if !defined(__EMSCRIPTEN__)
        g_night.touches[i].pressed = false;
        g_night.touches[i].released = false;
#endif
    }

    if (!night_platform_window_poll()) {
        g_night.should_close = true;
    }

    double now = night_platform_get_time_sec();
    float dt = (float)(now - g_last_time);
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;
    g_last_time = now;
    g_night.delta_time = dt;
    g_night.time_sec += dt;

    if (g_night.config.enable_audio) {
        night_audio_update(dt);
    }
    return !g_night.should_close;
}

NIGHT_API bool night_should_close(void) { return g_night.should_close; }
NIGHT_API void night_request_close(void) { g_night.should_close = true; }
NIGHT_API int32_t night_get_width(void) { return g_night.width; }
NIGHT_API int32_t night_get_height(void) { return g_night.height; }
NIGHT_API float night_get_time(void) { return g_night.time_sec; }
NIGHT_API float night_get_delta_time(void) { return g_night.delta_time; }

NIGHT_API bool night_key_down(int32_t key) {
    if (key < 0 || key >= 512) return false;
    return g_night.keys_down[key];
}

NIGHT_API bool night_key_pressed(int32_t key) {
    if (key < 0 || key >= 512) return false;
    return g_night.keys_down[key] && !g_night.keys_prev[key];
}

NIGHT_API NightVec2 night_mouse_pos(void) { return g_night.mouse_pos; }

NIGHT_API bool night_mouse_down(int32_t button) {
    if (button < 0 || button >= 4) return false;
    return g_night.mouse_down[button];
}

NIGHT_API bool night_mouse_clicked(int32_t button) {
    if (button < 0 || button >= 4) return false;
    return g_night.mouse_down[button] && !g_night.mouse_prev[button];
}

NIGHT_API bool night_gamepad_connected(int32_t gamepad) {
    return gamepad >= 0 && gamepad < NIGHT_MAX_GAMEPADS &&
           g_night.gamepads[gamepad].connected;
}

NIGHT_API bool night_gamepad_button_down(int32_t gamepad, NightGamepadButton button) {
    uint32_t mask = (uint32_t)button;
    if (!night_gamepad_connected(gamepad) || mask == 0 ||
        (mask & (mask - 1)) != 0 || mask >= (1u << 14)) {
        return false;
    }
    return (g_night.gamepads[gamepad].buttons & mask) != 0;
}

NIGHT_API bool night_gamepad_button_pressed(int32_t gamepad, NightGamepadButton button) {
    uint32_t mask = (uint32_t)button;
    if (!night_gamepad_connected(gamepad) || mask == 0 ||
        (mask & (mask - 1)) != 0 || mask >= (1u << 14)) {
        return false;
    }
    const NightGamepadState* state = &g_night.gamepads[gamepad];
    return (state->buttons & mask) != 0 &&
           (state->buttons_previous & mask) == 0;
}

NIGHT_API float night_gamepad_axis(int32_t gamepad, NightGamepadAxis axis) {
    if (!night_gamepad_connected(gamepad) || axis < 0 ||
        axis >= NIGHT_GAMEPAD_AXIS_COUNT) {
        return 0.0f;
    }
    return g_night.gamepads[gamepad].axes[axis];
}

NIGHT_API bool night_vibrate(float duration_sec, float intensity) {
    if (!g_night.initialized || !isfinite(duration_sec) || !isfinite(intensity) ||
        duration_sec <= 0.0f || duration_sec > 10.0f ||
        intensity <= 0.0f || intensity > 1.0f) {
        return false;
    }
    return night_platform_vibrate(duration_sec, intensity);
}

NIGHT_API bool night_gamepad_rumble(int32_t gamepad, float low_frequency,
                                    float high_frequency, float duration_sec) {
    if (!night_gamepad_connected(gamepad) ||
        !isfinite(low_frequency) || !isfinite(high_frequency) ||
        !isfinite(duration_sec) ||
        low_frequency < 0.0f || low_frequency > 1.0f ||
        high_frequency < 0.0f || high_frequency > 1.0f ||
        duration_sec < 0.0f || duration_sec > 10.0f ||
        (duration_sec == 0.0f &&
         (low_frequency != 0.0f || high_frequency != 0.0f))) {
        return false;
    }
    return night_platform_gamepad_rumble(
        gamepad, low_frequency, high_frequency, duration_sec);
}

NIGHT_API size_t night_touch_count(void) {
    size_t count = 0;
    for (size_t i = 0; i < NIGHT_MAX_TOUCHES; ++i) {
        if (g_night.touches[i].active) ++count;
    }
    return count;
}

NIGHT_API bool night_touch_get(size_t index, NightTouchPoint* out_point) {
    if (!out_point) return false;
    for (size_t i = 0; i < NIGHT_MAX_TOUCHES; ++i) {
        if (!g_night.touches[i].active) continue;
        if (index-- == 0) {
            *out_point = g_night.touches[i];
            return true;
        }
    }
    return false;
}

static NightTouchPoint* find_touch(int32_t id) {
    for (size_t i = 0; i < NIGHT_MAX_TOUCHES; ++i) {
        if (g_night.touches[i].active && g_night.touches[i].id == id) {
            return &g_night.touches[i];
        }
    }
    return NULL;
}

NIGHT_API bool night_touch_down(int32_t id) {
    NightTouchPoint* touch = find_touch(id);
    return touch && touch->active;
}

NIGHT_API bool night_touch_pressed(int32_t id) {
    for (size_t i = 0; i < NIGHT_MAX_TOUCHES; ++i) {
        if (g_night.touches[i].id == id && g_night.touches[i].pressed) return true;
    }
    return false;
}

NIGHT_API bool night_touch_released(int32_t id) {
    for (size_t i = 0; i < NIGHT_MAX_TOUCHES; ++i) {
        if (g_night.touches[i].id == id && g_night.touches[i].released) return true;
    }
    return false;
}

void night_platform_apply_gamepad(int32_t gamepad, bool connected,
                                  uint32_t buttons, const float* axes) {
    if (gamepad < 0 || gamepad >= NIGHT_MAX_GAMEPADS) return;
    NightGamepadState* state = &g_night.gamepads[gamepad];
    state->connected = connected;
    state->buttons = connected ? buttons & ((1u << 14) - 1u) : 0;
    for (int32_t axis = 0; axis < NIGHT_GAMEPAD_AXIS_COUNT; ++axis) {
        float value = connected && axes ? axes[axis] : 0.0f;
        if (!isfinite(value)) value = 0.0f;
        float minimum = axis >= NIGHT_GAMEPAD_AXIS_LEFT_TRIGGER ? 0.0f : -1.0f;
        if (value < minimum) value = minimum;
        if (value > 1.0f) value = 1.0f;
        state->axes[axis] = value;
    }
}

void night_platform_apply_touch(int32_t id, float x, float y, bool down) {
    if (!isfinite(x) || !isfinite(y)) return;
    NightTouchPoint* touch = find_touch(id);
    if (down) {
        if (!touch) {
            for (size_t i = 0; i < NIGHT_MAX_TOUCHES; ++i) {
                if (!g_night.touches[i].active) {
                    touch = &g_night.touches[i];
                    memset(touch, 0, sizeof(*touch));
                    touch->id = id;
                    break;
                }
            }
        }
        if (!touch) return;
        if (!touch->active) touch->pressed = true;
        touch->active = true;
        touch->position.x = x;
        touch->position.y = y;
        return;
    }
    if (touch) {
        touch->active = false;
        touch->released = true;
        touch->position.x = x;
        touch->position.y = y;
    }
}

NIGHT_API int night_run_game(const NightConfig* config, const NightGameCallbacks* callbacks) {
    if (!night_init(config)) return -1;
#if defined(__EMSCRIPTEN__)
    g_web_callbacks = callbacks ? *callbacks : (NightGameCallbacks){0};
    if (g_web_callbacks.on_init) {
        g_web_callbacks.on_init(g_web_callbacks.user_data);
    }
    emscripten_set_main_loop_arg(night_web_frame, &g_web_callbacks, 0, 1);
    return 0;
#else
    if (callbacks && callbacks->on_init) {
        callbacks->on_init(callbacks->user_data);
    }
    while (night_poll_events()) {
        if (callbacks && callbacks->on_update) {
            callbacks->on_update(night_get_delta_time(), callbacks->user_data);
        }
        night_begin_frame();
        if (callbacks && callbacks->on_render) {
            callbacks->on_render(callbacks->user_data);
        }
        night_end_frame();
    }
    if (callbacks && callbacks->on_shutdown) {
        callbacks->on_shutdown(callbacks->user_data);
    }
    night_shutdown();
    return 0;
#endif
}

typedef bool (*NightGameEntryFn)(NightGameCallbacks* out_callbacks);

NIGHT_API int night_run_game_module(const NightConfig* config, const char* game_dll_path) {
#if defined(_WIN32)
    HMODULE mod = LoadLibraryA(game_dll_path);
    if (!mod) {
        fprintf(stderr, "[NightFramework] Failed to load game module: %s\n", game_dll_path);
        return -1;
    }
    NightGameEntryFn entry = (NightGameEntryFn)GetProcAddress(mod, "night_game_entry");
    if (!entry) {
        fprintf(stderr, "[NightFramework] Missing 'night_game_entry' in %s\n", game_dll_path);
        FreeLibrary(mod);
        return -2;
    }
    NightGameCallbacks cb = {0};
    if (!entry(&cb)) {
        FreeLibrary(mod);
        return -3;
    }
    int rc = night_run_game(config, &cb);
    FreeLibrary(mod);
    return rc;
#else
    (void)config;
    (void)game_dll_path;
    return -1;
#endif
}
