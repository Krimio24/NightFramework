#ifndef NIGHT_INTERNAL_H
#define NIGHT_INTERNAL_H

#include "night/night.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NightBackendVTable {
    NightBackend id;
    const char* name;
    bool (*init)(void* native_window, int32_t width, int32_t height, bool vsync);
    void (*shutdown)(void);
    void (*resize)(int32_t width, int32_t height);
    void (*present)(const uint32_t* rgba_pixels, int32_t width, int32_t height);
} NightBackendVTable;

typedef struct NightPBRVertex {
    float position[3];
    float normal[3];
    float base_color[4];
    float metallic;
    float roughness;
    float ambient_occlusion;
    float ray_visibility;
} NightPBRVertex;

typedef struct NightSpriteFrame {
    char name[128];
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
    int32_t frame_x;
    int32_t frame_y;
} NightSpriteFrame;

typedef struct NightSpritePart {
    size_t frame_index;
    float transform[6];
} NightSpritePart;

typedef struct NightSpritePose {
    NightSpritePart* parts;
    size_t part_count;
    size_t part_capacity;
} NightSpritePose;

typedef struct NightSpriteAnimation {
    char name[128];
    NightSpritePose* poses;
    size_t pose_count;
    float frames_per_second;
    bool loop;
} NightSpriteAnimation;

struct NightSprite {
    uint32_t* pixels;
    int32_t width;
    int32_t height;
    float x;
    float y;
    float scale_x;
    float scale_y;
    NightSpriteFrame* atlas_frames;
    size_t atlas_frame_count;
    size_t* animation_frames;
    size_t animation_frame_count;
    size_t current_animation_frame;
    float animation_frames_per_second;
    float animation_time;
    bool animation_loop;
    NightSpriteAnimation* animations;
    size_t animation_count;
    size_t active_animation_index;
    bool named_animation_active;
};

struct NightModel {
    NightVec3* triangle_vertices;
    size_t vertex_count;
};

typedef struct NightGamepadState {
    bool connected;
    uint32_t buttons;
    uint32_t buttons_previous;
    float axes[NIGHT_GAMEPAD_AXIS_COUNT];
} NightGamepadState;

typedef struct NightState {
    bool initialized;
    bool should_close;
    NightConfig config;
    uint8_t* asset_archive;
    size_t asset_archive_size;
    NightPlatform platform;
    NightBackend active_backend;
    const NightBackendVTable* backend_vt;
    NightWindowStyle window_style;

    void* native_window;
    int32_t width;
    int32_t height;
    float time_sec;
    float delta_time;

    /* Software framebuffer (RGBA8) used by CPU rasterizer & uploaded by DX11/DX12/GL/Vulkan/Metal/WebGL2/WebGL1 */
    uint32_t* framebuffer;
    uint32_t* overlay_framebuffer;
    uint32_t* antialias_buffer;
    uint32_t* rain_buffer;
    uint32_t* draw_target;
    uint32_t* window_scratch;
    size_t window_scratch_capacity;
    float* depthbuffer;
    int32_t fb_width;
    int32_t fb_height;

    /* Camera for Layer 1 (App 3D) */
    NightMat4 view_proj;
    NightVec3 cam_eye;
    bool camera_set;
    NightDirectionalLight directional_light;
    bool fog_enabled;
    NightColor fog_color;
    float fog_start;
    float fog_end;
    NightPBRVertex* pbr_vertices;
    size_t pbr_vertex_count;
    size_t pbr_vertex_capacity;

    /* Input state */
    bool keys_down[512];
    bool keys_prev[512];
    NightVec2 mouse_pos;
    bool mouse_down[4];
    bool mouse_prev[4];
    NightGamepadState gamepads[NIGHT_MAX_GAMEPADS];
    NightTouchPoint touches[NIGHT_MAX_TOUCHES];

    /* SystemUI state */
    NightSystemUITheme systemui_theme;
    char toast_title[128];
    char toast_msg[256];
    float toast_timer;
    float toast_duration;
    bool snackbar_active;

    bool dialog_active;
    char dialog_title[128];
    char dialog_body[256];
    char dialog_confirm[64];
} NightState;

extern NightState g_night;

/* Platform window hooks */
bool night_platform_window_create(const char* title, int32_t width, int32_t height, bool resizable);
void night_platform_window_destroy(void);
bool night_platform_window_poll(void);
double night_platform_get_time_sec(void);
void night_platform_apply_resize(int32_t width, int32_t height);
void night_platform_apply_key(int32_t virtual_key, bool down);
void night_platform_apply_mouse_position(int32_t x, int32_t y);
void night_platform_apply_mouse_button(int32_t button, bool down);
void night_platform_apply_gamepad(int32_t gamepad, bool connected,
                                  uint32_t buttons, const float* axes);
void night_platform_apply_touch(int32_t id, float x, float y, bool down);
bool night_platform_vibrate(float duration_sec, float intensity);
bool night_platform_gamepad_rumble(int32_t gamepad, float low_frequency,
                                   float high_frequency, float duration_sec);
void night_platform_present_pixels(const uint32_t* rgba_pixels,
                                   int32_t width, int32_t height);

/* Framebuffer / 2D primitive helpers (used by App, UI, and SystemUI layers) */
bool night_fb_resize(int32_t w, int32_t h);
uint32_t* night_fb_set_draw_target(uint32_t* target);
void night_fb_composite_overlay(void);
void night_fb_apply_fxaa(const uint32_t* source, uint32_t* destination,
                         int32_t width, int32_t height);
void night_fb_apply_rain(const uint32_t* source, uint32_t* destination,
                         int32_t width, int32_t height, float time,
                         float intensity);
bool night_assets_open(const char* path);
void night_assets_close(void);
bool night_audio_platform_play_ogg(const uint8_t* data, size_t size,
                                   float volume, bool loop, bool music_haptics);
void night_audio_platform_stop(void);
void night_audio_platform_pause(void);
void night_audio_platform_resume(void);
bool night_audio_platform_is_playing(void);
void night_audio_platform_set_volume(float volume);
void night_audio_platform_shutdown(void);
void night_fb_blit_rgba(const uint32_t* pixels, int32_t width, int32_t height,
                        int32_t x, int32_t y);
void night_fb_blit_rgba_region(const uint32_t* pixels, int32_t width, int32_t height,
                               int32_t source_x, int32_t source_y,
                               int32_t source_width, int32_t source_height,
                               int32_t x, int32_t y);
void night_fb_blit_rgba_region_transform(const uint32_t* pixels, int32_t width,
                                         int32_t height, int32_t source_x,
                                         int32_t source_y, int32_t source_width,
                                         int32_t source_height,
                                         const float transform[6]);
void night_sprite_clear_animations(NightSprite* sprite);
bool night_dxr_shadows_initialize(void);
void night_dxr_shadows_shutdown(void);
bool night_dxr_shadows_supported(void);
bool night_dxr_shadows_execute(NightPBRVertex* vertices, size_t vertex_count,
                               NightVec3 light_direction);
void night_fb_clear(NightColor c);
void night_fb_fill_rect(float x, float y, float w, float h, NightColor c);
void night_fb_fill_gradient_rect(float x, float y, float w, float h,
                                 NightColor top_left, NightColor top_right,
                                 NightColor bottom_left, NightColor bottom_right);
void night_fb_fill_rounded_rect(float x, float y, float w, float h, float radius, NightColor c);
void night_fb_stroke_rect(float x, float y, float w, float h, float thickness, NightColor c);
void night_fb_draw_line(float x0, float y0, float x1, float y1, NightColor c);
void night_fb_fill_circle(float cx, float cy, float r, NightColor c);
void night_fb_draw_triangle_3d(NightVec3 v0, NightVec3 v1, NightVec3 v2, NightColor c);
void night_fb_draw_text(float x, float y, const char* text, float scale, NightColor c);
float night_fb_measure_text(const char* text, float scale);

/* Layer tick & render */
void night_systemui_update_and_draw(float dt);
bool night_window_reserve_scratch(int32_t width, int32_t height);
void night_window_update_and_draw(void);
void night_window_get_content_rect(int32_t* x, int32_t* y, int32_t* width, int32_t* height);

/* Available Backend VTables */
const NightBackendVTable* night_backend_cpu_vt(void);
const NightBackendVTable* night_backend_dx11_vt(void);
const NightBackendVTable* night_backend_dx12_vt(void);
const NightBackendVTable* night_backend_gl_vt(void);
const NightBackendVTable* night_backend_vulkan_vt(void);
const NightBackendVTable* night_backend_metal_vt(void);
const NightBackendVTable* night_backend_webgl_vt(void);

#ifdef __cplusplus
}
#endif

#endif /* NIGHT_INTERNAL_H */
