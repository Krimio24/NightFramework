#include "night_internal.h"

#if defined(__EMSCRIPTEN__)
extern int night_js_webgl_init(int32_t width, int32_t height);
extern void night_js_webgl_shutdown(void);
extern void night_js_webgl_present(const uint32_t* pixels, int32_t width, int32_t height);

static bool webgl_init(void* native_window, int32_t width, int32_t height, bool vsync) {
    (void)vsync;
    return native_window && night_js_webgl_init(width, height) != 0;
}

static void webgl_shutdown(void) {
    night_js_webgl_shutdown();
}

static void webgl_resize(int32_t width, int32_t height) {
    (void)width;
    (void)height;
}

static void webgl_present(const uint32_t* rgba_pixels, int32_t width, int32_t height) {
    night_js_webgl_present(rgba_pixels, width, height);
}

static const NightBackendVTable g_webgl_backend = {
    NIGHT_BACKEND_WEBGL2,
    "WebGL 2",
    webgl_init,
    webgl_shutdown,
    webgl_resize,
    webgl_present
};

const NightBackendVTable* night_backend_webgl_vt(void) {
    return &g_webgl_backend;
}
#endif
