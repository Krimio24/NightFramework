#ifndef NIGHT_H
#define NIGHT_H

#include "night_types.h"
#include "night_math.h"
#include "night_audio.h"
#include "night_video_sprite.h"
#include "night_rhythm.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Lifecycle & Configuration ---- */
NIGHT_API NightConfig night_default_config(void);
NIGHT_API bool night_init(const NightConfig* config);
NIGHT_API void night_shutdown(void);
NIGHT_API bool night_poll_events(void);
NIGHT_API bool night_should_close(void);
NIGHT_API void night_request_close(void);

/* Run a game loop using callbacks or a dynamically loaded Game.dll */
NIGHT_API int night_run_game(const NightConfig* config, const NightGameCallbacks* callbacks);
NIGHT_API int night_run_game_module(const NightConfig* config, const char* game_dll_path);
NIGHT_API int night_run_lua_game(const NightConfig* config, const char* script_path);

/* ---- Platform & Switchable Render Backend ---- */
NIGHT_API NightPlatform night_get_platform(void);
NIGHT_API const char* night_platform_name(NightPlatform platform);
NIGHT_API NightBackend night_get_backend(void);
NIGHT_API const char* night_backend_name(NightBackend backend);
NIGHT_API bool night_is_backend_supported(NightBackend backend);
NIGHT_API bool night_set_backend(NightBackend backend);
NIGHT_API bool night_set_antialiasing(NightAntialiasing mode);
NIGHT_API NightAntialiasing night_get_antialiasing(void);
NIGHT_API bool night_set_rain_intensity(float intensity);
NIGHT_API float night_get_rain_intensity(void);
NIGHT_API bool night_ray_traced_shadows_supported(void);
NIGHT_API bool night_set_ray_traced_shadows(bool enabled);
/* Set the window host in NightConfig; after initialization, only switch canvas themes. */
NIGHT_API bool night_window_set_style(NightWindowStyle style);
NIGHT_API NightWindowStyle night_window_get_style(void);

/* ---- Frame & Timing ---- */
NIGHT_API void night_begin_frame(void);
NIGHT_API void night_end_frame(void);
NIGHT_API int32_t night_get_width(void);
NIGHT_API int32_t night_get_height(void);
NIGHT_API float night_get_time(void);
NIGHT_API float night_get_delta_time(void);

/* ---- Input ---- */
NIGHT_API bool night_key_down(int32_t key);
NIGHT_API bool night_key_pressed(int32_t key);
NIGHT_API NightVec2 night_mouse_pos(void);
NIGHT_API bool night_mouse_down(int32_t button);
NIGHT_API bool night_mouse_clicked(int32_t button);
NIGHT_API bool night_gamepad_connected(int32_t gamepad);
NIGHT_API bool night_gamepad_button_down(int32_t gamepad, NightGamepadButton button);
NIGHT_API bool night_gamepad_button_pressed(int32_t gamepad, NightGamepadButton button);
NIGHT_API float night_gamepad_axis(int32_t gamepad, NightGamepadAxis axis);
NIGHT_API bool night_vibrate(float duration_sec, float intensity);
NIGHT_API bool night_gamepad_rumble(int32_t gamepad, float low_frequency,
                                    float high_frequency, float duration_sec);
/* Loads version-1 JSON charts from the packed assets (.haptics or .json). */
typedef struct NightHaptics NightHaptics;
NIGHT_API NightHaptics* night_haptics_create(void);
NIGHT_API bool night_haptics_load(NightHaptics* haptics, const char* asset_path);
NIGHT_API void night_haptics_destroy(NightHaptics* haptics);
/* gamepad_index -1 selects device vibration; otherwise selects a connected gamepad. */
NIGHT_API bool night_haptics_play(NightHaptics* haptics, int32_t gamepad_index);
NIGHT_API void night_haptics_stop(NightHaptics* haptics);
/* Call once per frame while playing. Overlapping events mix by strongest motor value. */
/* Returns false on invalid timing or unsupported hardware. */
NIGHT_API bool night_haptics_update(NightHaptics* haptics, float delta_time);
NIGHT_API bool night_haptics_is_playing(const NightHaptics* haptics);
NIGHT_API size_t night_haptics_pulse_count(const NightHaptics* haptics);
/* Reads a zero-based event; output pointers are required. */
NIGHT_API bool night_haptics_get_event(const NightHaptics* haptics, size_t index,
                                       double* start_seconds,
                                       double* duration_seconds,
                                       float* left, float* right);
NIGHT_API double night_haptics_duration(const NightHaptics* haptics);
NIGHT_API const char* night_haptics_error(const NightHaptics* haptics);
NIGHT_API size_t night_touch_count(void);
NIGHT_API bool night_touch_get(size_t index, NightTouchPoint* out_point);
NIGHT_API bool night_touch_down(int32_t id);
NIGHT_API bool night_touch_pressed(int32_t id);
NIGHT_API bool night_touch_released(int32_t id);

typedef struct NightModel NightModel;

/* ---- Layer 1: App (3D Propio / 2D) ---- */
NIGHT_API void night_app_clear(NightColor color);
NIGHT_API void night_app_set_camera(NightVec3 eye, NightVec3 target, float fov_deg);
NIGHT_API void night_app_draw_grid(int32_t half_extent, float step, NightColor color);
NIGHT_API void night_app_draw_line_3d(NightVec3 a, NightVec3 b, NightColor color);
NIGHT_API void night_app_draw_cube(NightVec3 position, NightVec3 rotation_rad, NightVec3 scale, NightColor color);
NIGHT_API void night_app_draw_model(const NightModel* model, NightVec3 position,
                                    NightVec3 rotation_rad, NightVec3 scale,
                                    NightColor color);
NIGHT_API bool night_app_draw_model_pbr(const NightModel* model, NightVec3 position,
                                        NightVec3 rotation_rad, NightVec3 scale,
                                        NightPBRMaterial material);
NIGHT_API bool night_app_draw_cube_pbr(NightVec3 position, NightVec3 rotation_rad,
                                       NightVec3 scale, NightPBRMaterial material);
NIGHT_API void night_app_set_directional_light(NightDirectionalLight light);
/* Fog distances use world units; end_distance must be greater than start_distance. */
NIGHT_API bool night_app_set_fog(NightColor color, float start_distance,
                                 float end_distance);
NIGHT_API void night_app_draw_rect_2d(NightRect rect, NightColor color);
/* Draw a bilinear gradient using colors ordered top-left, top-right,
 * bottom-left, bottom-right. */
NIGHT_API void night_app_draw_gradient_rect_2d(
    NightRect rect, NightColor top_left, NightColor top_right,
    NightColor bottom_left, NightColor bottom_right);
NIGHT_API void night_app_draw_circle_2d(NightVec2 center, float radius, NightColor color);

/* ---- Layer 2: UI (2D) ---- */
NIGHT_API void night_ui_panel(NightRect rect, NightColor bg_color, NightColor border_color);
NIGHT_API void night_ui_label(float x, float y, const char* text, float scale, NightColor color);
typedef struct NightFont NightFont;
/* Loads a TrueType font from assets.pak. Use only trusted font files. */
NIGHT_API NightFont* night_font_load(const char* asset_path, int32_t pixel_height);
NIGHT_API void night_font_destroy(NightFont* font);
NIGHT_API void night_font_draw(const NightFont* font, float x, float y,
                               const char* text, float scale, NightColor color);
NIGHT_API float night_font_measure(const NightFont* font, const char* text, float scale);
NIGHT_API void night_ui_label_font(const NightFont* font, float x, float y,
                                   const char* text, float scale, NightColor color);
NIGHT_API bool night_ui_button(NightRect rect, const char* label, NightColor bg_color, NightColor text_color);
NIGHT_API void night_ui_progress_bar(NightRect rect, float progress_0_to_1, NightColor fill_color, NightColor bg_color);

/* ---- Layer 3: SystemUI (Material You / Expressive, LiquidGlass) ---- */
NIGHT_API void night_systemui_set_theme(NightSystemUITheme theme);
NIGHT_API NightSystemUITheme night_systemui_get_theme(void);
NIGHT_API const char* night_systemui_theme_name(NightSystemUITheme theme);
NIGHT_API void night_systemui_toast(const char* title, const char* message, float duration_sec);
NIGHT_API void night_systemui_snackbar(const char* title, const char* message, float duration_sec);
NIGHT_API void night_systemui_dialog(const char* title, const char* body, const char* confirm_label);
NIGHT_API bool night_systemui_has_active_dialog(void);
NIGHT_API void night_systemui_dismiss_dialog(void);

#if defined(__APPLE__)
NIGHT_API void night_apple_attach_metal_layer(void* layer);
NIGHT_API void night_apple_resize(int32_t width, int32_t height);
NIGHT_API void night_apple_touch(float x, float y, bool down);
NIGHT_API void night_apple_touch_id(int32_t id, float x, float y, bool down);
#endif

typedef struct NightSprite NightSprite;

/* Copies a triangle list; PBR drawing derives a flat normal for each triangle. */
NIGHT_API NightModel* night_model_create(const NightVec3* triangle_vertices,
                                         size_t vertex_count);
NIGHT_API NightModel* night_model_load_obj(const char* asset_path);
NIGHT_API void night_model_destroy(NightModel* model);

typedef enum NightImageFormat {
    NIGHT_IMAGE_PNG = 0
} NightImageFormat;

/* Asset pointers remain valid until night_shutdown. */
NIGHT_API bool night_asset_read(const char* asset_path, const uint8_t** data, size_t* size);
typedef struct NightMemory NightMemory;

#define NIGHT_MEMORY_DEFAULT_LIMIT_BYTES ((size_t)256 * 1024 * 1024)

typedef enum NightMemoryStatus {
    NIGHT_MEMORY_EMPTY = 0,
    NIGHT_MEMORY_LOADING,
    NIGHT_MEMORY_READY,
    NIGHT_MEMORY_FAILED
} NightMemoryStatus;

/* The default aggregate limit is 256 MiB. Active downloads count toward it. */
NIGHT_API NightMemory* night_memory_create(void);
/* Web requests must reach READY or FAILED before the handle can be destroyed. */
NIGHT_API void night_memory_destroy(NightMemory* memory);
NIGHT_API bool night_memory_download(NightMemory* memory, const char* url);
NIGHT_API NightMemoryStatus night_memory_status(const NightMemory* memory);
NIGHT_API const uint8_t* night_memory_data(const NightMemory* memory, size_t* size);
NIGHT_API const char* night_memory_error(const NightMemory* memory);
NIGHT_API bool night_memory_set_limit(size_t limit_bytes);
NIGHT_API size_t night_memory_get_limit(void);
NIGHT_API size_t night_memory_get_usage(void);

NIGHT_API NightSprite* night_sprite_create(void);
NIGHT_API void night_sprite_destroy(NightSprite* sprite);
NIGHT_API bool night_sprite_load(NightSprite* sprite, const char* asset_path, NightImageFormat format);
NIGHT_API bool night_sprite_set_pixels(NightSprite* sprite, const uint8_t* rgba_pixels,
                                       int32_t width, int32_t height);
NIGHT_API bool night_sprite_load_sparrow(NightSprite* sprite, const char* image_asset_path,
                                         const char* atlas_asset_path,
                                         const char* animation_prefix, float frames_per_second,
                                         bool loop);
NIGHT_API bool night_sprite_load_texture_atlas(NightSprite* sprite,
                                               const char* image_asset_path,
                                               const char* atlas_json_path);
NIGHT_API bool night_sprite_load_animate_atlas(NightSprite* sprite,
                                               const char* image_asset_path,
                                               const char* atlas_json_path,
                                               const char* animation_json_path,
                                               const char* initial_animation, bool loop);
NIGHT_API bool night_sprite_add_animation(NightSprite* sprite, const char* name,
                                          const size_t* frame_indices, size_t frame_count,
                                          float frames_per_second, bool loop);
NIGHT_API bool night_sprite_play_animation(NightSprite* sprite, const char* name, bool loop);
NIGHT_API bool night_sprite_play(NightSprite* sprite, const char* animation_prefix,
                                 float frames_per_second, bool loop);
NIGHT_API void night_sprite_update(NightSprite* sprite, float delta_time);
NIGHT_API size_t night_sprite_frame_count(const NightSprite* sprite);
NIGHT_API size_t night_sprite_frame_index(const NightSprite* sprite);
NIGHT_API void night_sprite_set_position(NightSprite* sprite, float x, float y);
NIGHT_API bool night_sprite_set_scale(NightSprite* sprite, float scale_x, float scale_y);
NIGHT_API void night_sprite_draw(const NightSprite* sprite);

/* ---- Helpers ---- */
static inline NightColor night_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    NightColor c = {r, g, b, a};
    return c;
}

#ifdef __cplusplus
}
#endif

#endif /* NIGHT_H */
