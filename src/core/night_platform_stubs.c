#if !defined(_WIN32)

#include "night_internal.h"
#include <time.h>

#if defined(__EMSCRIPTEN__) || defined(__wasm__)
extern double night_js_get_time_ms(void);
#endif

bool night_platform_window_create(const char* title, int32_t width, int32_t height, bool resizable) {
    (void)title;
    (void)width;
    (void)height;
    (void)resizable;
    /* Android ANativeWindow / iOS UIWindow / macOS NSWindow / Switch nn::vi / Web Canvas */
    g_night.native_window = (void*)1;
    return true;
}

void night_platform_window_destroy(void) {
    g_night.native_window = NULL;
}

bool night_platform_window_poll(void) {
    return !g_night.should_close;
}

double night_platform_get_time_sec(void) {
#if defined(__EMSCRIPTEN__) || defined(__wasm__)
    return night_js_get_time_ms() * 0.001;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
#endif
}

#endif /* !_WIN32 */
