#if !defined(_WIN32) && (!defined(__linux__) || defined(__ANDROID__)) && !defined(__APPLE__)

#include "night_internal.h"
#include <time.h>

#if defined(__EMSCRIPTEN__) || defined(__wasm__)
extern double night_js_get_time_ms(void);
extern int night_js_canvas_init(int32_t width, int32_t height);
extern void night_js_gamepad_poll(void);
extern int night_web_vibrate(float duration_sec, float intensity);
extern int night_web_gamepad_rumble(int32_t gamepad, float low_frequency,
                                    float high_frequency, float duration_sec);
#endif

bool night_platform_window_create(const char* title, int32_t width, int32_t height, bool resizable) {
    (void)title;
    (void)resizable;
#if defined(__EMSCRIPTEN__)
    if (!night_js_canvas_init(width, height)) return false;
    g_night.native_window = &g_night;
    return true;
#else
    (void)width;
    (void)height;
    g_night.native_window = NULL;
    return false;
#endif
}

void night_platform_window_destroy(void) {
    g_night.native_window = NULL;
}

bool night_platform_window_poll(void) {
#if defined(__EMSCRIPTEN__)
    night_js_gamepad_poll();
#endif
    return !g_night.should_close;
}

void night_platform_apply_resize(int32_t width, int32_t height) {
#if defined(__EMSCRIPTEN__)
    if (width <= 0 || height <= 0 || !night_fb_resize(width, height)) return;
    g_night.width = width;
    g_night.height = height;
    if (g_night.backend_vt && g_night.backend_vt->resize) {
        g_night.backend_vt->resize(width, height);
    }
#else
    (void)width;
    (void)height;
#endif
}

void night_platform_apply_key(int32_t virtual_key, bool down) {
#if defined(__EMSCRIPTEN__)
    int32_t key = virtual_key;
    switch (virtual_key) {
        case 37: key = NIGHT_KEY_LEFT; break;
        case 38: key = NIGHT_KEY_UP; break;
        case 39: key = NIGHT_KEY_RIGHT; break;
        case 40: key = NIGHT_KEY_DOWN; break;
        case 112: key = NIGHT_KEY_F1; break;
        case 113: key = NIGHT_KEY_F2; break;
        case 114: key = NIGHT_KEY_F3; break;
        case 115: key = NIGHT_KEY_F4; break;
        default:
            if (virtual_key >= 'a' && virtual_key <= 'z') key = virtual_key - 'a' + 'A';
            break;
    }
    if (key >= 0 && key < (int32_t)(sizeof(g_night.keys_down) / sizeof(g_night.keys_down[0]))) {
        g_night.keys_down[key] = down;
    }
#else
    (void)virtual_key;
    (void)down;
#endif
}

void night_platform_apply_mouse_position(int32_t x, int32_t y) {
#if defined(__EMSCRIPTEN__)
    g_night.mouse_pos.x = (float)x;
    g_night.mouse_pos.y = (float)y;
#else
    (void)x;
    (void)y;
#endif
}

void night_platform_apply_mouse_button(int32_t button, bool down) {
    if (button >= 0 && button < (int32_t)(sizeof(g_night.mouse_down) / sizeof(g_night.mouse_down[0]))) {
        g_night.mouse_down[button] = down;
    }
}

bool night_platform_vibrate(float duration_sec, float intensity) {
#if defined(__EMSCRIPTEN__)
    return night_web_vibrate(duration_sec, intensity) != 0;
#else
    (void)duration_sec;
    (void)intensity;
    return false;
#endif
}

bool night_platform_gamepad_rumble(int32_t gamepad, float low_frequency,
                                   float high_frequency, float duration_sec) {
#if defined(__EMSCRIPTEN__)
    return night_web_gamepad_rumble(
        gamepad, low_frequency, high_frequency, duration_sec) != 0;
#else
    (void)gamepad;
    (void)low_frequency;
    (void)high_frequency;
    (void)duration_sec;
    return false;
#endif
}

void night_platform_present_pixels(const uint32_t* pixels, int32_t width, int32_t height) {
    (void)pixels;
    (void)width;
    (void)height;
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
