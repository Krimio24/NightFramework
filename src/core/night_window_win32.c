#if defined(_WIN32)

#include "night_internal.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <Xinput.h>

static HWND g_hwnd = NULL;
static LARGE_INTEGER g_qpc_freq;
static LARGE_INTEGER g_qpc_start;
static ULONGLONG g_rumble_end_tick[NIGHT_MAX_GAMEPADS];
static XINPUT_VIBRATION g_rumble_state[NIGHT_MAX_GAMEPADS];

static void stop_gamepad_rumble(DWORD index) {
    ZeroMemory(&g_rumble_state[index], sizeof(g_rumble_state[index]));
    XInputSetState(index, &g_rumble_state[index]);
    g_rumble_end_tick[index] = 0;
}

bool night_platform_gamepad_rumble(int32_t gamepad, float low_frequency,
                                   float high_frequency, float duration_sec) {
    if (gamepad < 0 || gamepad >= NIGHT_MAX_GAMEPADS) return false;
    DWORD index = (DWORD)gamepad;
    g_rumble_state[index].wLeftMotorSpeed =
        (WORD)(low_frequency * 65535.0f + 0.5f);
    g_rumble_state[index].wRightMotorSpeed =
        (WORD)(high_frequency * 65535.0f + 0.5f);
    if (XInputSetState(index, &g_rumble_state[index]) != ERROR_SUCCESS) {
        g_rumble_end_tick[index] = 0;
        return false;
    }
    g_rumble_end_tick[index] = duration_sec > 0.0f
        ? GetTickCount64() + (ULONGLONG)(duration_sec * 1000.0f)
        : 0;
    return true;
}

bool night_platform_vibrate(float duration_sec, float intensity) {
    (void)duration_sec;
    (void)intensity;
    return false;
}

static void update_mouse_position(int32_t x, int32_t y) {
    if (g_night.window_style != NIGHT_WINDOW_STYLE_NATIVE) {
        int32_t content_x;
        int32_t content_y;
        int32_t content_width;
        int32_t content_height;
        night_window_get_content_rect(&content_x, &content_y, &content_width, &content_height);
        if (content_width > 0 && content_height > 0 &&
            g_night.fb_width > 0 && g_night.fb_height > 0) {
            g_night.mouse_pos.x = (float)(x - content_x);
            g_night.mouse_pos.y = (float)(y - content_y);
        } else {
            g_night.mouse_pos.x = (float)x;
            g_night.mouse_pos.y = (float)y;
        }
    } else {
        g_night.mouse_pos.x = (float)x;
        g_night.mouse_pos.y = (float)y;
    }
}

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

void night_platform_apply_resize(int32_t width, int32_t height) {
    if (width <= 0 || height <= 0) return;
    if (night_fb_resize(width, height)) {
        g_night.width = width;
        g_night.height = height;
    }
    if (g_night.fb_width == width && g_night.fb_height == height &&
        g_night.backend_vt && g_night.backend_vt->resize) {
        g_night.backend_vt->resize(width, height);
    }
}

void night_platform_apply_key(int32_t virtual_key, bool down) {
    int key = map_vk_to_night((WPARAM)virtual_key);
    if (key > 0 && key < 512) g_night.keys_down[key] = down;
}

void night_platform_apply_mouse_position(int32_t x, int32_t y) {
    update_mouse_position(x, y);
}

void night_platform_apply_mouse_button(int32_t button, bool down) {
    if (button >= 0 && button < 4) g_night.mouse_down[button] = down;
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
            night_platform_apply_resize(w, h);
            return 0;
        }
        case WM_KEYDOWN:
            night_platform_apply_key((int32_t)wp, true);
            return 0;
        case WM_SYSKEYDOWN:
            return DefWindowProcA(hwnd, msg, wp, lp);
        case WM_KEYUP: {
            night_platform_apply_key((int32_t)wp, false);
            return 0;
        }
        case WM_SYSKEYUP:
            return DefWindowProcA(hwnd, msg, wp, lp);
        case WM_MOUSEMOVE:
            night_platform_apply_mouse_position(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            return 0;
        case WM_LBUTTONDOWN:
            night_platform_apply_mouse_position(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            night_platform_apply_mouse_button(0, true);
            return 0;
        case WM_LBUTTONUP:
            night_platform_apply_mouse_button(0, false);
            return 0;
        case WM_RBUTTONDOWN:
            night_platform_apply_mouse_position(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            night_platform_apply_mouse_button(1, true);
            return 0;
        case WM_RBUTTONUP:
            night_platform_apply_mouse_button(1, false);
            return 0;
        default:
            return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

static void poll_gamepads(void) {
    for (DWORD index = 0; index < NIGHT_MAX_GAMEPADS; ++index) {
        if (g_rumble_end_tick[index] &&
            GetTickCount64() >= g_rumble_end_tick[index]) {
            stop_gamepad_rumble(index);
        }
        XINPUT_STATE state;
        ZeroMemory(&state, sizeof(state));
        if (XInputGetState(index, &state) != ERROR_SUCCESS) {
            g_rumble_end_tick[index] = 0;
            night_platform_apply_gamepad((int32_t)index, false, 0, NULL);
            continue;
        }

        WORD source = state.Gamepad.wButtons;
        uint32_t buttons = 0;
        if (source & XINPUT_GAMEPAD_A) buttons |= NIGHT_GAMEPAD_BUTTON_A;
        if (source & XINPUT_GAMEPAD_B) buttons |= NIGHT_GAMEPAD_BUTTON_B;
        if (source & XINPUT_GAMEPAD_X) buttons |= NIGHT_GAMEPAD_BUTTON_X;
        if (source & XINPUT_GAMEPAD_Y) buttons |= NIGHT_GAMEPAD_BUTTON_Y;
        if (source & XINPUT_GAMEPAD_LEFT_SHOULDER) buttons |= NIGHT_GAMEPAD_BUTTON_LEFT_SHOULDER;
        if (source & XINPUT_GAMEPAD_RIGHT_SHOULDER) buttons |= NIGHT_GAMEPAD_BUTTON_RIGHT_SHOULDER;
        if (source & XINPUT_GAMEPAD_BACK) buttons |= NIGHT_GAMEPAD_BUTTON_BACK;
        if (source & XINPUT_GAMEPAD_START) buttons |= NIGHT_GAMEPAD_BUTTON_START;
        if (source & XINPUT_GAMEPAD_LEFT_THUMB) buttons |= NIGHT_GAMEPAD_BUTTON_LEFT_STICK;
        if (source & XINPUT_GAMEPAD_RIGHT_THUMB) buttons |= NIGHT_GAMEPAD_BUTTON_RIGHT_STICK;
        if (source & XINPUT_GAMEPAD_DPAD_UP) buttons |= NIGHT_GAMEPAD_BUTTON_DPAD_UP;
        if (source & XINPUT_GAMEPAD_DPAD_DOWN) buttons |= NIGHT_GAMEPAD_BUTTON_DPAD_DOWN;
        if (source & XINPUT_GAMEPAD_DPAD_LEFT) buttons |= NIGHT_GAMEPAD_BUTTON_DPAD_LEFT;
        if (source & XINPUT_GAMEPAD_DPAD_RIGHT) buttons |= NIGHT_GAMEPAD_BUTTON_DPAD_RIGHT;

        float axes[NIGHT_GAMEPAD_AXIS_COUNT] = {
            (float)state.Gamepad.sThumbLX / 32767.0f,
            -(float)state.Gamepad.sThumbLY / 32767.0f,
            (float)state.Gamepad.sThumbRX / 32767.0f,
            -(float)state.Gamepad.sThumbRY / 32767.0f,
            (float)state.Gamepad.bLeftTrigger / 255.0f,
            (float)state.Gamepad.bRightTrigger / 255.0f
        };
        night_platform_apply_gamepad((int32_t)index, true, buttons, axes);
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
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = "NightFrameworkWindowClass";
    if (!RegisterClassExA(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    DWORD window_style = WS_OVERLAPPEDWINDOW;
    if (!resizable) {
        window_style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
    }

    RECT rc = {0, 0, width, height};
    if (!AdjustWindowRect(&rc, window_style, FALSE)) return false;
    int32_t native_width = rc.right - rc.left;
    int32_t native_height = rc.bottom - rc.top;

    g_hwnd = CreateWindowExA(
        0,
        wc.lpszClassName,
        title,
        window_style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        native_width, native_height,
        NULL, NULL, hinst, NULL
    );
    if (!g_hwnd) return false;

    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
    g_night.native_window = (void*)g_hwnd;
    return true;
}

void night_platform_window_destroy(void) {
    for (DWORD index = 0; index < NIGHT_MAX_GAMEPADS; ++index) {
        stop_gamepad_rumble(index);
    }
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
    poll_gamepads();
    return !g_night.should_close;
}

double night_platform_get_time_sec(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (double)(now.QuadPart - g_qpc_start.QuadPart) / (double)g_qpc_freq.QuadPart;
}

#endif /* _WIN32 */
