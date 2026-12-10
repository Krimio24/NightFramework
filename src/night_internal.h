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

typedef struct NightState {
    bool initialized;
    bool should_close;
    NightConfig config;
    NightPlatform platform;
    NightBackend active_backend;
    const NightBackendVTable* backend_vt;

    void* native_window;
    int32_t width;
    int32_t height;
    float time_sec;
    float delta_time;

    /* Software framebuffer (RGBA8) used by CPU rasterizer & uploaded by DX11/DX12/GL/Vulkan/Metal/WebGL2/WebGL1 */
    uint32_t* framebuffer;
    float* depthbuffer;
    int32_t fb_width;
    int32_t fb_height;

    /* Camera for Layer 1 (App 3D) */
    NightMat4 view_proj;
    NightVec3 cam_eye;
    bool camera_set;

    /* Input state */
    bool keys_down[512];
    bool keys_prev[512];
    NightVec2 mouse_pos;
    bool mouse_down[4];
    bool mouse_prev[4];

    /* SystemUI state */
    NightSystemUITheme systemui_theme;
    char toast_title[128];
    char toast_msg[256];
    float toast_timer;
    float toast_duration;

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

/* Framebuffer / 2D primitive helpers (used by App, UI, and SystemUI layers) */
void night_fb_resize(int32_t w, int32_t h);
void night_fb_clear(NightColor c);
void night_fb_fill_rect(float x, float y, float w, float h, NightColor c);
void night_fb_fill_rounded_rect(float x, float y, float w, float h, float radius, NightColor c);
void night_fb_stroke_rect(float x, float y, float w, float h, float thickness, NightColor c);
void night_fb_draw_line(float x0, float y0, float x1, float y1, NightColor c);
void night_fb_fill_circle(float cx, float cy, float r, NightColor c);
void night_fb_draw_triangle_3d(NightVec3 v0, NightVec3 v1, NightVec3 v2, NightColor c);
void night_fb_draw_text(float x, float y, const char* text, float scale, NightColor c);
float night_fb_measure_text(const char* text, float scale);

/* Layer tick & render */
void night_systemui_update_and_draw(float dt);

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
