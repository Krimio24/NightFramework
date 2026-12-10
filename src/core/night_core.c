#include "night_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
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
#else
    return NIGHT_PLATFORM_UNKNOWN;
#endif
}

static NightBackend default_backend_for_platform(NightPlatform p) {
    switch (p) {
        case NIGHT_PLATFORM_WINDOWS: return NIGHT_BACKEND_DX11;
        case NIGHT_PLATFORM_XBOX:    return NIGHT_BACKEND_DX12;
        case NIGHT_PLATFORM_ANDROID: return NIGHT_BACKEND_VULKAN;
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
        case NIGHT_BACKEND_DX12:     return night_backend_dx12_vt();
        case NIGHT_BACKEND_VULKAN:   return night_backend_vulkan_vt();
        case NIGHT_BACKEND_OPENGL:
        case NIGHT_BACKEND_OPENGLES: return night_backend_gl_vt();
        case NIGHT_BACKEND_METAL:    return night_backend_metal_vt();
        case NIGHT_BACKEND_WEBGL2:
        case NIGHT_BACKEND_WEBGL1:   return night_backend_webgl_vt();
        case NIGHT_BACKEND_CPU:
        default:                     return night_backend_cpu_vt();
    }
}

NIGHT_API NightConfig night_default_config(void) {
    NightConfig cfg;
    cfg.title = "NightFramework App";
    cfg.width = 1280;
    cfg.height = 720;
    cfg.preferred_backend = NIGHT_BACKEND_AUTO;
    cfg.system_ui_theme = NIGHT_THEME_MATERIAL_EXPRESSIVE;
    cfg.enable_audio = true;
    cfg.vsync = true;
    cfg.resizable = true;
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
            return backend == NIGHT_BACKEND_DX11 || backend == NIGHT_BACKEND_DX12 ||
                   backend == NIGHT_BACKEND_VULKAN || backend == NIGHT_BACKEND_OPENGL ||
                   backend == NIGHT_BACKEND_OPENGLES;
        case NIGHT_PLATFORM_XBOX:
            return backend == NIGHT_BACKEND_DX11 || backend == NIGHT_BACKEND_DX12;
        case NIGHT_PLATFORM_ANDROID:
            return backend == NIGHT_BACKEND_VULKAN || backend == NIGHT_BACKEND_OPENGLES;
        case NIGHT_PLATFORM_IOS:
        case NIGHT_PLATFORM_MACOS:
            return backend == NIGHT_BACKEND_METAL;
        case NIGHT_PLATFORM_WEB:
            return backend == NIGHT_BACKEND_WEBGL2 || backend == NIGHT_BACKEND_WEBGL1;
        case NIGHT_PLATFORM_SWITCH:
            return backend == NIGHT_BACKEND_VULKAN || backend == NIGHT_BACKEND_OPENGL;
        default:
            return false;
    }
}

NIGHT_API bool night_set_backend(NightBackend backend) {
    if (backend == NIGHT_BACKEND_AUTO) {
        backend = default_backend_for_platform(g_night.platform);
    }
    if (!night_is_backend_supported(backend)) {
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

    /* Fallback to CPU if hardware backend fails to initialize */
    const NightBackendVTable* cpu_vt = night_backend_cpu_vt();
    if (cpu_vt && cpu_vt->init(g_night.native_window, g_night.width, g_night.height, g_night.config.vsync)) {
        g_night.backend_vt = cpu_vt;
        g_night.active_backend = NIGHT_BACKEND_CPU;
        return false;
    }
    return false;
}

static double g_last_time = 0.0;

NIGHT_API bool night_init(const NightConfig* config) {
    if (g_night.initialized) return true;
    memset(&g_night, 0, sizeof(g_night));

    g_night.config = config ? *config : night_default_config();
    g_night.platform = detect_platform();
    g_night.width = g_night.config.width > 0 ? g_night.config.width : 1280;
    g_night.height = g_night.config.height > 0 ? g_night.config.height : 720;
    g_night.systemui_theme = g_night.config.system_ui_theme;

    if (!night_platform_window_create(g_night.config.title ? g_night.config.title : "NightFramework",
                                      g_night.width, g_night.height, g_night.config.resizable)) {
        return false;
    }

    night_fb_resize(g_night.width, g_night.height);

    NightBackend desired = g_night.config.preferred_backend;
    if (desired == NIGHT_BACKEND_AUTO) {
        desired = default_backend_for_platform(g_night.platform);
    }
    night_set_backend(desired);

    if (g_night.config.enable_audio) {
        night_audio_init(44100);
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
    if (g_night.backend_vt && g_night.backend_vt->shutdown) {
        g_night.backend_vt->shutdown();
    }
    night_platform_window_destroy();
    free(g_night.framebuffer);
    free(g_night.depthbuffer);
    memset(&g_night, 0, sizeof(g_night));
}

NIGHT_API bool night_poll_events(void) {
    memcpy(g_night.keys_prev, g_night.keys_down, sizeof(g_night.keys_down));
    memcpy(g_night.mouse_prev, g_night.mouse_down, sizeof(g_night.mouse_down));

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

NIGHT_API int night_run_game(const NightConfig* config, const NightGameCallbacks* callbacks) {
    if (!night_init(config)) return -1;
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
