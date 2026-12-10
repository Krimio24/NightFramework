#ifndef NIGHT_TYPES_H
#define NIGHT_TYPES_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* DLL export/import macro */
#if defined(_WIN32) && !defined(NIGHT_STATIC)
  #ifdef NIGHT_EXPORTS
    #define NIGHT_API __declspec(dllexport)
  #else
    #define NIGHT_API __declspec(dllimport)
  #endif
#elif defined(__EMSCRIPTEN__) || defined(__wasm__)
  #define NIGHT_API __attribute__((visibility("default")))
#else
  #define NIGHT_API __attribute__((visibility("default")))
#endif

/* Target Platform */
typedef enum NightPlatform {
    NIGHT_PLATFORM_UNKNOWN = 0,
    NIGHT_PLATFORM_WINDOWS,
    NIGHT_PLATFORM_XBOX,
    NIGHT_PLATFORM_ANDROID,
    NIGHT_PLATFORM_IOS,
    NIGHT_PLATFORM_MACOS,
    NIGHT_PLATFORM_WEB,
    NIGHT_PLATFORM_SWITCH
} NightPlatform;

/* Render Backend (switchable per platform) */
typedef enum NightBackend {
    NIGHT_BACKEND_AUTO = 0,
    NIGHT_BACKEND_DX11,        /* Windows / Xbox */
    NIGHT_BACKEND_DX12,        /* Windows / Xbox */
    NIGHT_BACKEND_VULKAN,      /* Windows / Android / Switch */
    NIGHT_BACKEND_OPENGL,      /* Windows / Switch */
    NIGHT_BACKEND_OPENGLES,    /* Android / Windows (ANGLE) */
    NIGHT_BACKEND_METAL,       /* iOS / macOS */
    NIGHT_BACKEND_WEBGL2,      /* Web */
    NIGHT_BACKEND_WEBGL1,      /* Web */
    NIGHT_BACKEND_CPU          /* Software fallback (all platforms + Web CPU) */
} NightBackend;

/* 3 Rendering Layers */
typedef enum NightLayer {
    NIGHT_LAYER_APP = 0,       /* Layer 1: 3D/2D Game World */
    NIGHT_LAYER_UI = 1,        /* Layer 2: 2D HUD & Game UI */
    NIGHT_LAYER_SYSTEM_UI = 2  /* Layer 3: SystemUI (Toasts, Dialogs, Overlays) */
} NightLayer;

/* SystemUI Visual Style */
typedef enum NightSystemUITheme {
    NIGHT_THEME_MATERIAL_YOU = 0,       /* Material You / Material Expressive */
    NIGHT_THEME_MATERIAL_EXPRESSIVE = 1,
    NIGHT_THEME_WINUI3 = 2,             /* Windows 11 WinUI 3 Fluent */
    NIGHT_THEME_LIQUID_GLASS = 3,       /* Apple LiquidGlass translucent */
    NIGHT_THEME_CUSTOM = 4
} NightSystemUITheme;

/* Input Keys (subset for cross-platform games) */
typedef enum NightKey {
    NIGHT_KEY_NONE = 0,
    NIGHT_KEY_W = 'W',
    NIGHT_KEY_A = 'A',
    NIGHT_KEY_S = 'S',
    NIGHT_KEY_D = 'D',
    NIGHT_KEY_Q = 'Q',
    NIGHT_KEY_E = 'E',
    NIGHT_KEY_SPACE = 32,
    NIGHT_KEY_ESCAPE = 27,
    NIGHT_KEY_ENTER = 13,
    NIGHT_KEY_TAB = 9,
    NIGHT_KEY_UP = 256,
    NIGHT_KEY_DOWN,
    NIGHT_KEY_LEFT,
    NIGHT_KEY_RIGHT,
    NIGHT_KEY_F1,
    NIGHT_KEY_F2,
    NIGHT_KEY_F3,
    NIGHT_KEY_F4,
    NIGHT_KEY_1 = '1',
    NIGHT_KEY_2 = '2',
    NIGHT_KEY_3 = '3',
    NIGHT_KEY_4 = '4',
    NIGHT_KEY_5 = '5'
} NightKey;

typedef struct NightConfig {
    const char* title;
    int32_t width;
    int32_t height;
    NightBackend preferred_backend;
    NightSystemUITheme system_ui_theme;
    bool enable_audio;
    bool vsync;
    bool resizable;
} NightConfig;

typedef struct NightColor {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} NightColor;

typedef struct NightRect {
    float x;
    float y;
    float w;
    float h;
} NightRect;

/* Game plugin ABI for App.exe + NightFramework.dll + Game.dll */
typedef struct NightGameCallbacks {
    void (*on_init)(void* user_data);
    void (*on_update)(float dt, void* user_data);
    void (*on_render)(void* user_data);
    void (*on_shutdown)(void* user_data);
    void* user_data;
} NightGameCallbacks;

#ifdef __cplusplus
}
#endif

#endif /* NIGHT_TYPES_H */
