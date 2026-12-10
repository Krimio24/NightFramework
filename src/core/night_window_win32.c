#if defined(_WIN32)

#include "night_internal.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>

static HWND g_hwnd = NULL;
static LARGE_INTEGER g_qpc_freq;
static LARGE_INTEGER g_qpc_start;

static int map_vk_to_night(WPARAM vk) {
    if (vk >= 'A' && vk <= 'Z') return (int)vk;
    if (vk >= '0' && vk <= '9') return (int)vk;
    switch (vk) {
        case VK_SPACE:  return NIGHT_KEY_SPACE;
        case VK_ESCAPE: return NIGHT_KEY_ESCAPE;
        case VK_RETURN: return NIGHT_KEY_ENTER;
        case VK_TAB:    return NIGHT_KEY_TAB;
        case VK_UP:     return NIGHT_KEY_UP;
        case VK_DOWN:   return NIGHT_KEY_DOWN;
        case VK_LEFT:   return NIGHT_KEY_LEFT;
        case VK_RIGHT:  return NIGHT_KEY_RIGHT;
        case VK_F1:     return NIGHT_KEY_F1;
        case VK_F2:     return NIGHT_KEY_F2;
        case VK_F3:     return NIGHT_KEY_F3;
        case VK_F4:     return NIGHT_KEY_F4;
        default:        return 0;
    }
}

static LRESULT CALLBACK night_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE:
            g_night.should_close = true;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_SIZE: {
            int w = LOWORD(lp);
            int h = HIWORD(lp);
            if (w > 0 && h > 0) {
                g_night.width = w;
                g_night.height = h;
                night_fb_resize(w, h);
                if (g_night.backend_vt && g_night.backend_vt->resize) {
                    g_night.backend_vt->resize(w, h);
                }
            }
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            int k = map_vk_to_night(wp);
            if (k > 0 && k < 512) g_night.keys_down[k] = true;
            return 0;
        }
        case WM_KEYUP:
        case WM_SYSKEYUP: {
            int k = map_vk_to_night(wp);
            if (k > 0 && k < 512) g_night.keys_down[k] = false;
            return 0;
        }
        case WM_MOUSEMOVE:
            g_night.mouse_pos.x = (float)GET_X_LPARAM(lp);
            g_night.mouse_pos.y = (float)GET_Y_LPARAM(lp);
            return 0;
        case WM_LBUTTONDOWN:
            g_night.mouse_down[0] = true;
            return 0;
        case WM_LBUTTONUP:
            g_night.mouse_down[0] = false;
            return 0;
        case WM_RBUTTONDOWN:
            g_night.mouse_down[1] = true;
            return 0;
        case WM_RBUTTONUP:
            g_night.mouse_down[1] = false;
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

bool night_platform_window_create(const char* title, int32_t width, int32_t height, bool resizable) {
    QueryPerformanceFrequency(&g_qpc_freq);
    QueryPerformanceCounter(&g_qpc_start);

    HINSTANCE hinst = GetModuleHandleA(NULL);
    WNDCLASSEXA wc = {0};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    wc.lpfnWndProc = night_wnd_proc;
    wc.hInstance = hinst;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "NightFrameworkWindowClass";
    RegisterClassExA(&wc);

    DWORD style = WS_OVERLAPPEDWINDOW;
    if (!resizable) {
        style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
    }

    RECT rc = {0, 0, width, height};
    AdjustWindowRect(&rc, style, FALSE);

    g_hwnd = CreateWindowExA(
        0,
        wc.lpszClassName,
        title,
        style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left,
        rc.bottom - rc.top,
        NULL, NULL, hinst, NULL
    );
    if (!g_hwnd) return false;

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
    g_night.native_window = (void*)g_hwnd;
    return true;
}

void night_platform_window_destroy(void) {
    if (g_hwnd) {
        DestroyWindow(g_hwnd);
        g_hwnd = NULL;
        g_night.native_window = NULL;
    }
}

bool night_platform_window_poll(void) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            return false;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return !g_night.should_close;
}

double night_platform_get_time_sec(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (double)(now.QuadPart - g_qpc_start.QuadPart) / (double)g_qpc_freq.QuadPart;
}

#endif /* _WIN32 */
