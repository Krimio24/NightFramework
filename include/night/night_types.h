#ifndef NIGHT_TYPES_H
#define NIGHT_TYPES_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "night_math.h"

#ifdef __cplusplus
extern "C" {
#endif

/* DLL export/import macro */
#if defined(_WIN32)
  #if defined(NIGHT_STATIC)
    #define NIGHT_API
  #elif defined(NIGHT_EXPORTS)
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
    NIGHT_PLATFORM_SWITCH,
    NIGHT_PLATFORM_LINUX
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
    NIGHT_THEME_LIQUID_GLASS = 2,       /* Apple LiquidGlass translucent */
    NIGHT_THEME_CUSTOM = 3
} NightSystemUITheme;

typedef enum NightWindowStyle {
    NIGHT_WINDOW_STYLE_NATIVE = 0,
    NIGHT_WINDOW_STYLE_LIQUID_GLASS = 1
} NightWindowStyle;

typedef enum NightAntialiasing {
    NIGHT_ANTIALIASING_NONE = 0,
    NIGHT_ANTIALIASING_FXAA = 1
} NightAntialiasing;

/* Input Keys (subset for cross-platform games) */
typedef enum NightKey {
    NIGHT_KEY_NONE = 0,
    NIGHT_KEY_W = 'W',
    NIGHT_KEY_A = 'A',
    NIGHT_KEY_S = 'S',
    NIGHT_KEY_D = 'D',
    NIGHT_KEY_Q = 'Q',
    NIGHT_KEY_E = 'E',
    NIGHT_KEY_M = 'M',
    NIGHT_KEY_V = 'V',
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
    const char* assetsPak;
    const char* startupMusic;
    float startupMusicVolume;
    bool startupMusicLoop;
    bool startupMusicHaptics;
    int32_t width;
    int32_t height;
    NightBackend preferred_backend;
    NightSystemUITheme system_ui_theme;
    NightWindowStyle window_style;
    bool enable_audio;
    bool vsync;
    bool resizable;
    NightAntialiasing antialiasing;
    bool enable_ray_traced_shadows;
    float rain_intensity; /* Full-screen rain effect intensity in [0, 1]; 0 disables it. */
} NightConfig;

typedef struct NightColor {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} NightColor;

typedef struct NightPBRMaterial {
    NightColor base_color;
    float metallic;
    float roughness;
    float ambient_occlusion;
} NightPBRMaterial;

typedef struct NightDirectionalLight {
    NightVec3 direction;
    NightColor color;
    float intensity;
} NightDirectionalLight;

typedef enum NightGamepadButton {
    NIGHT_GAMEPAD_BUTTON_A = 1u << 0,
    NIGHT_GAMEPAD_BUTTON_B = 1u << 1,
    NIGHT_GAMEPAD_BUTTON_X = 1u << 2,
    NIGHT_GAMEPAD_BUTTON_Y = 1u << 3,
    NIGHT_GAMEPAD_BUTTON_LEFT_SHOULDER = 1u << 4,
    NIGHT_GAMEPAD_BUTTON_RIGHT_SHOULDER = 1u << 5,
    NIGHT_GAMEPAD_BUTTON_BACK = 1u << 6,
    NIGHT_GAMEPAD_BUTTON_START = 1u << 7,
    NIGHT_GAMEPAD_BUTTON_LEFT_STICK = 1u << 8,
    NIGHT_GAMEPAD_BUTTON_RIGHT_STICK = 1u << 9,
    NIGHT_GAMEPAD_BUTTON_DPAD_UP = 1u << 10,
    NIGHT_GAMEPAD_BUTTON_DPAD_DOWN = 1u << 11,
    NIGHT_GAMEPAD_BUTTON_DPAD_LEFT = 1u << 12,
    NIGHT_GAMEPAD_BUTTON_DPAD_RIGHT = 1u << 13
} NightGamepadButton;

typedef enum NightGamepadAxis {
    NIGHT_GAMEPAD_AXIS_LEFT_X = 0,
    NIGHT_GAMEPAD_AXIS_LEFT_Y,
    NIGHT_GAMEPAD_AXIS_RIGHT_X,
    NIGHT_GAMEPAD_AXIS_RIGHT_Y,
    NIGHT_GAMEPAD_AXIS_LEFT_TRIGGER,
    NIGHT_GAMEPAD_AXIS_RIGHT_TRIGGER,
    NIGHT_GAMEPAD_AXIS_COUNT
} NightGamepadAxis;

enum {
    NIGHT_MAX_GAMEPADS = 4,
    NIGHT_MAX_TOUCHES = 10
};

typedef struct NightTouchPoint {
    int32_t id;
    NightVec2 position;
    bool active;
    bool pressed;
    bool released;
} NightTouchPoint;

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
