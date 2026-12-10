#include "night_internal.h"
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#if defined(__EMSCRIPTEN__)
extern void night_js_canvas_present(const uint32_t* pixels, int32_t width, int32_t height);
#endif

static bool cpu_init(void* native_window, int32_t width, int32_t height, bool vsync) {
    (void)width;
    (void)height;
    (void)vsync;
    return native_window != NULL;
}

static void cpu_shutdown(void) {
}

static void cpu_resize(int32_t width, int32_t height) {
    (void)width;
    (void)height;
}

static void cpu_present(const uint32_t* rgba_pixels, int32_t width, int32_t height) {
#if defined(_WIN32)
    if (!g_night.native_window || !rgba_pixels || width <= 0 || height <= 0) return;

    BITMAPV4HEADER bitmap;
    memset(&bitmap, 0, sizeof(bitmap));
    bitmap.bV4Size = sizeof(bitmap);
    bitmap.bV4Width = width;
    bitmap.bV4Height = -height;
    bitmap.bV4Planes = 1;
    bitmap.bV4BitCount = 32;
    bitmap.bV4V4Compression = BI_BITFIELDS;
    bitmap.bV4RedMask = 0x000000ff;
    bitmap.bV4GreenMask = 0x0000ff00;
    bitmap.bV4BlueMask = 0x00ff0000;
    bitmap.bV4AlphaMask = 0xff000000;

    HWND hwnd = (HWND)g_night.native_window;
    HDC dc = GetDC(hwnd);
    if (!dc) return;

    RECT client;
    if (GetClientRect(hwnd, &client)) {
        StretchDIBits(dc, 0, 0, client.right, client.bottom, 0, 0, width, height,
                      rgba_pixels, (const BITMAPINFO*)&bitmap, DIB_RGB_COLORS, SRCCOPY);
    }
    ReleaseDC(hwnd, dc);
#elif defined(__EMSCRIPTEN__)
    night_js_canvas_present(rgba_pixels, width, height);
#else
    night_platform_present_pixels(rgba_pixels, width, height);
#endif
}

static const NightBackendVTable g_cpu_backend = {
    NIGHT_BACKEND_CPU,
    "CPU Software",
    cpu_init,
    cpu_shutdown,
    cpu_resize,
    cpu_present
};

const NightBackendVTable* night_backend_cpu_vt(void) {
    return &g_cpu_backend;
}
