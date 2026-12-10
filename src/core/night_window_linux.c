#if defined(__linux__) && !defined(__ANDROID__)

#define _POSIX_C_SOURCE 200809L
#include "night_internal.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(NIGHT_HAS_X11)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#endif

#if defined(NIGHT_HAS_WAYLAND)
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <linux/input-event-codes.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"
#endif

#include <fcntl.h>
#include <unistd.h>
#include <linux/joystick.h>

typedef enum NightLinuxWindowKind {
    NIGHT_LINUX_WINDOW_NONE,
    NIGHT_LINUX_WINDOW_X11,
    NIGHT_LINUX_WINDOW_WAYLAND
} NightLinuxWindowKind;

typedef struct NightLinuxWindow {
    NightLinuxWindowKind kind;
    int32_t width;
    int32_t height;
    bool close_requested;
#if defined(NIGHT_HAS_X11)
    Display* x_display;
    Window x_window;
    GC x_gc;
    Atom x_delete_message;
    XImage* x_image;
#endif
#if defined(NIGHT_HAS_WAYLAND)
    struct wl_display* wl_display;
    struct wl_registry* wl_registry;
    struct wl_compositor* wl_compositor;
    struct wl_shm* wl_shm;
    struct wl_seat* wl_seat;
    struct wl_pointer* wl_pointer;
    struct wl_keyboard* wl_keyboard;
    struct wl_surface* wl_surface;
    struct xdg_wm_base* xdg_wm_base;
    struct xdg_surface* xdg_surface;
    struct xdg_toplevel* xdg_toplevel;
    struct wl_buffer* wl_buffer;
    void* wl_pixels;
    size_t wl_buffer_size;
    int wl_buffer_fd;
    bool wl_buffer_busy;
#endif
} NightLinuxWindow;

static NightLinuxWindow g_window;
static int g_joystick_fds[NIGHT_MAX_GAMEPADS];
static uint32_t g_joystick_buttons[NIGHT_MAX_GAMEPADS];
static float g_joystick_axes[NIGHT_MAX_GAMEPADS][NIGHT_GAMEPAD_AXIS_COUNT];

static void joystick_initialize(void) {
    for (int32_t i = 0; i < NIGHT_MAX_GAMEPADS; ++i) {
        g_joystick_fds[i] = -1;
        g_joystick_buttons[i] = 0;
        memset(g_joystick_axes[i], 0, sizeof(g_joystick_axes[i]));
    }
}

static uint32_t joystick_button_mask(uint8_t button) {
    static const uint32_t mapping[] = {
        NIGHT_GAMEPAD_BUTTON_A, NIGHT_GAMEPAD_BUTTON_B,
        NIGHT_GAMEPAD_BUTTON_X, NIGHT_GAMEPAD_BUTTON_Y,
        NIGHT_GAMEPAD_BUTTON_LEFT_SHOULDER, NIGHT_GAMEPAD_BUTTON_RIGHT_SHOULDER,
        0, 0, NIGHT_GAMEPAD_BUTTON_BACK, NIGHT_GAMEPAD_BUTTON_START,
        NIGHT_GAMEPAD_BUTTON_LEFT_STICK, NIGHT_GAMEPAD_BUTTON_RIGHT_STICK,
        NIGHT_GAMEPAD_BUTTON_DPAD_UP, NIGHT_GAMEPAD_BUTTON_DPAD_DOWN,
        NIGHT_GAMEPAD_BUTTON_DPAD_LEFT, NIGHT_GAMEPAD_BUTTON_DPAD_RIGHT
    };
    return button < sizeof(mapping) / sizeof(mapping[0]) ? mapping[button] : 0;
}

static void joystick_set_axis(int32_t gamepad, uint8_t axis, int16_t value) {
    float normalized = (float)value / 32767.0f;
    switch (axis) {
        case 0: g_joystick_axes[gamepad][NIGHT_GAMEPAD_AXIS_LEFT_X] = normalized; break;
        case 1: g_joystick_axes[gamepad][NIGHT_GAMEPAD_AXIS_LEFT_Y] = -normalized; break;
        case 2: g_joystick_axes[gamepad][NIGHT_GAMEPAD_AXIS_LEFT_TRIGGER] =
                    normalized * 0.5f + 0.5f; break;
        case 3: g_joystick_axes[gamepad][NIGHT_GAMEPAD_AXIS_RIGHT_X] = normalized; break;
        case 4: g_joystick_axes[gamepad][NIGHT_GAMEPAD_AXIS_RIGHT_Y] = -normalized; break;
        case 5: g_joystick_axes[gamepad][NIGHT_GAMEPAD_AXIS_RIGHT_TRIGGER] =
                    normalized * 0.5f + 0.5f; break;
        default: break;
    }
}

static void joystick_poll(void) {
    for (int32_t i = 0; i < NIGHT_MAX_GAMEPADS; ++i) {
        if (g_joystick_fds[i] < 0) {
            char path[32];
            snprintf(path, sizeof(path), "/dev/input/js%d", i);
            g_joystick_fds[i] = open(path, O_RDONLY | O_NONBLOCK);
            if (g_joystick_fds[i] < 0) {
                night_platform_apply_gamepad(i, false, 0, NULL);
                continue;
            }
        }

        struct js_event event;
        ssize_t bytes_read;
        while ((bytes_read = read(g_joystick_fds[i], &event, sizeof(event))) ==
               (ssize_t)sizeof(event)) {
            uint8_t type = event.type & (uint8_t)~JS_EVENT_INIT;
            if (type == JS_EVENT_BUTTON) {
                uint32_t mask = joystick_button_mask(event.number);
                if (event.value) g_joystick_buttons[i] |= mask;
                else g_joystick_buttons[i] &= ~mask;
            } else if (type == JS_EVENT_AXIS) {
                joystick_set_axis(i, event.number, event.value);
            }
        }
        if (bytes_read < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
            close(g_joystick_fds[i]);
            g_joystick_fds[i] = -1;
            g_joystick_buttons[i] = 0;
            memset(g_joystick_axes[i], 0, sizeof(g_joystick_axes[i]));
            night_platform_apply_gamepad(i, false, 0, NULL);
            continue;
        }
        night_platform_apply_gamepad(
            i, true, g_joystick_buttons[i], g_joystick_axes[i]);
    }
}

static int map_key_code(int code) {
    switch (code) {
        case 1: return NIGHT_KEY_ESCAPE;
        case 2: return NIGHT_KEY_1;
        case 3: return NIGHT_KEY_2;
        case 4: return NIGHT_KEY_3;
        case 5: return NIGHT_KEY_4;
        case 16: return NIGHT_KEY_Q;
        case 17: return NIGHT_KEY_W;
        case 18: return NIGHT_KEY_E;
        case 15: return NIGHT_KEY_TAB;
        case 47: return NIGHT_KEY_V;
        case 50: return NIGHT_KEY_M;
        case 30: return NIGHT_KEY_A;
        case 31: return NIGHT_KEY_S;
        case 32: return NIGHT_KEY_D;
        case 28: return NIGHT_KEY_ENTER;
        case 57: return NIGHT_KEY_SPACE;
        case 103: return NIGHT_KEY_UP;
        case 108: return NIGHT_KEY_DOWN;
        case 105: return NIGHT_KEY_LEFT;
        case 106: return NIGHT_KEY_RIGHT;
        case 59: return NIGHT_KEY_F1;
        case 60: return NIGHT_KEY_F2;
        case 61: return NIGHT_KEY_F3;
        case 62: return NIGHT_KEY_F4;
        default: return 0;
    }
}

void night_platform_apply_resize(int32_t width, int32_t height) {
    if (width <= 0 || height <= 0) return;
    if (night_fb_resize(width, height)) {
        g_night.width = width;
        g_night.height = height;
        g_window.width = width;
        g_window.height = height;
    }
    if (g_night.fb_width == width && g_night.fb_height == height &&
        g_night.backend_vt && g_night.backend_vt->resize) {
        g_night.backend_vt->resize(width, height);
    }
}

void night_platform_apply_key(int32_t key, bool down) {
    if (key > 0 && key < (int32_t)(sizeof(g_night.keys_down) / sizeof(g_night.keys_down[0]))) {
        g_night.keys_down[key] = down;
    }
}

void night_platform_apply_mouse_position(int32_t x, int32_t y) {
    g_night.mouse_pos.x = (float)x;
    g_night.mouse_pos.y = (float)y;
}

void night_platform_apply_mouse_button(int32_t button, bool down) {
    if (button >= 0 && button < (int32_t)(sizeof(g_night.mouse_down) / sizeof(g_night.mouse_down[0]))) {
        g_night.mouse_down[button] = down;
    }
}

#if defined(NIGHT_HAS_X11)
static int map_x11_key(KeySym symbol) {
    if (symbol >= XK_a && symbol <= XK_z) return (int)('A' + symbol - XK_a);
    if (symbol >= XK_A && symbol <= XK_Z) return (int)symbol;
    if (symbol >= XK_0 && symbol <= XK_9) return (int)symbol;
    switch (symbol) {
        case XK_space: return NIGHT_KEY_SPACE;
        case XK_Escape: return NIGHT_KEY_ESCAPE;
        case XK_Return: return NIGHT_KEY_ENTER;
        case XK_Tab: return NIGHT_KEY_TAB;
        case XK_Up: return NIGHT_KEY_UP;
        case XK_Down: return NIGHT_KEY_DOWN;
        case XK_Left: return NIGHT_KEY_LEFT;
        case XK_Right: return NIGHT_KEY_RIGHT;
        case XK_F1: return NIGHT_KEY_F1;
        case XK_F2: return NIGHT_KEY_F2;
        case XK_F3: return NIGHT_KEY_F3;
        case XK_F4: return NIGHT_KEY_F4;
        default: return 0;
    }
}

static bool x11_create(const char* title, int32_t width, int32_t height, bool resizable) {
    (void)resizable;
    g_window.x_display = XOpenDisplay(NULL);
    if (!g_window.x_display) return false;

    int screen = DefaultScreen(g_window.x_display);
    g_window.x_window = XCreateSimpleWindow(
        g_window.x_display, RootWindow(g_window.x_display, screen),
        0, 0, (unsigned int)width, (unsigned int)height, 0,
        BlackPixel(g_window.x_display, screen), BlackPixel(g_window.x_display, screen));
    if (!g_window.x_window) return false;
    XStoreName(g_window.x_display, g_window.x_window, title);
    XSelectInput(g_window.x_display, g_window.x_window,
                 ExposureMask | StructureNotifyMask | KeyPressMask | KeyReleaseMask |
                 PointerMotionMask | ButtonPressMask | ButtonReleaseMask);
    g_window.x_delete_message = XInternAtom(g_window.x_display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(g_window.x_display, g_window.x_window, &g_window.x_delete_message, 1);
    g_window.x_gc = XCreateGC(g_window.x_display, g_window.x_window, 0, NULL);
    if (!g_window.x_gc) return false;
    XMapWindow(g_window.x_display, g_window.x_window);
    XFlush(g_window.x_display);

    g_window.kind = NIGHT_LINUX_WINDOW_X11;
    g_window.width = width;
    g_window.height = height;
    g_night.native_window = &g_window;
    return true;
}

static void x11_destroy(void) {
    if (g_window.x_image) {
        XDestroyImage(g_window.x_image);
        g_window.x_image = NULL;
    }
    if (g_window.x_display) {
        if (g_window.x_gc) XFreeGC(g_window.x_display, g_window.x_gc);
        if (g_window.x_window) XDestroyWindow(g_window.x_display, g_window.x_window);
        XCloseDisplay(g_window.x_display);
    }
    g_window.x_display = NULL;
    g_window.x_window = 0;
    g_window.x_gc = NULL;
}

static bool x11_poll(void) {
    while (XPending(g_window.x_display)) {
        XEvent event;
        XNextEvent(g_window.x_display, &event);
        switch (event.type) {
            case ClientMessage:
                if ((Atom)event.xclient.data.l[0] == g_window.x_delete_message) {
                    g_window.close_requested = true;
                }
                break;
            case ConfigureNotify:
                night_platform_apply_resize(event.xconfigure.width, event.xconfigure.height);
                break;
            case KeyPress:
            case KeyRelease: {
                KeySym symbol = XLookupKeysym(&event.xkey, 0);
                night_platform_apply_key(map_x11_key(symbol), event.type == KeyPress);
                break;
            }
            case MotionNotify:
                night_platform_apply_mouse_position(event.xmotion.x, event.xmotion.y);
                break;
            case ButtonPress:
            case ButtonRelease: {
                int button = event.xbutton.button == Button1 ? 0 :
                             event.xbutton.button == Button3 ? 1 :
                             event.xbutton.button == Button2 ? 2 : -1;
                if (button >= 0) {
                    night_platform_apply_mouse_position(event.xbutton.x, event.xbutton.y);
                    night_platform_apply_mouse_button(button, event.type == ButtonPress);
                }
                break;
            }
            default:
                break;
        }
    }
    return !g_window.close_requested;
}

static unsigned long x11_channel(uint8_t value, unsigned long mask) {
    unsigned int shift = 0;
    unsigned long maximum;
    while (mask && !(mask & 1ul)) {
        mask >>= 1;
        ++shift;
    }
    maximum = mask;
    return ((((unsigned long)value * maximum + 127ul) / 255ul) << shift);
}

static bool x11_ensure_image(int32_t width, int32_t height) {
    if (g_window.x_image && g_window.x_image->width == width &&
        g_window.x_image->height == height) {
        return true;
    }
    if (g_window.x_image) {
        XDestroyImage(g_window.x_image);
        g_window.x_image = NULL;
    }
    Visual* visual = DefaultVisual(g_window.x_display, DefaultScreen(g_window.x_display));
    int depth = DefaultDepth(g_window.x_display, DefaultScreen(g_window.x_display));
    g_window.x_image = XCreateImage(
        g_window.x_display, visual, (unsigned int)depth, ZPixmap,
        0, NULL, (unsigned int)width, (unsigned int)height, 32, 0);
    if (!g_window.x_image) return false;
    size_t bytes = (size_t)g_window.x_image->bytes_per_line * (size_t)height;
    g_window.x_image->data = (char*)calloc(bytes, 1);
    if (!g_window.x_image->data) {
        XDestroyImage(g_window.x_image);
        g_window.x_image = NULL;
        return false;
    }
    return true;
}

static void x11_present(const uint32_t* pixels, int32_t width, int32_t height) {
    if (!pixels || width <= 0 || height <= 0 ||
        !x11_ensure_image(width, height)) return;
    Visual* visual = g_window.x_image->visual;
    for (int32_t y = 0; y < height; ++y) {
        for (int32_t x = 0; x < width; ++x) {
            uint32_t pixel = pixels[(size_t)y * (size_t)width + (size_t)x];
            unsigned long mapped =
                x11_channel((uint8_t)(pixel & 0xFFu), visual->red_mask) |
                x11_channel((uint8_t)((pixel >> 8) & 0xFFu), visual->green_mask) |
                x11_channel((uint8_t)((pixel >> 16) & 0xFFu), visual->blue_mask);
            XPutPixel(g_window.x_image, x, y, mapped);
        }
    }
    XPutImage(g_window.x_display, g_window.x_window, g_window.x_gc,
              g_window.x_image, 0, 0, 0, 0,
              (unsigned int)width, (unsigned int)height);
    XFlush(g_window.x_display);
}
#endif

#if defined(NIGHT_HAS_WAYLAND)
static void wayland_wm_ping(void* data, struct xdg_wm_base* wm_base, uint32_t serial) {
    (void)data;
    xdg_wm_base_pong(wm_base, serial);
}

static const struct xdg_wm_base_listener g_wm_base_listener = {
    .ping = wayland_wm_ping
};

static void wayland_toplevel_configure(void* data, struct xdg_toplevel* toplevel,
                                       int32_t width, int32_t height,
                                       struct wl_array* states) {
    (void)data;
    (void)toplevel;
    (void)states;
    if (width > 0 && height > 0 &&
        (width != g_window.width || height != g_window.height)) {
        night_platform_apply_resize(width, height);
    }
}

static void wayland_toplevel_close(void* data, struct xdg_toplevel* toplevel) {
    (void)data;
    (void)toplevel;
    g_window.close_requested = true;
}

static const struct xdg_toplevel_listener g_toplevel_listener = {
    .configure = wayland_toplevel_configure,
    .close = wayland_toplevel_close
};

static void wayland_surface_configure(void* data, struct xdg_surface* surface,
                                      uint32_t serial) {
    (void)data;
    xdg_surface_ack_configure(surface, serial);
}

static const struct xdg_surface_listener g_surface_listener = {
    .configure = wayland_surface_configure
};

static void wayland_buffer_release(void* data, struct wl_buffer* buffer) {
    (void)data;
    (void)buffer;
    g_window.wl_buffer_busy = false;
}

static const struct wl_buffer_listener g_buffer_listener = {
    .release = wayland_buffer_release
};

static void wayland_pointer_enter(void* data, struct wl_pointer* pointer,
                                  uint32_t serial, struct wl_surface* surface,
                                  wl_fixed_t x, wl_fixed_t y) {
    (void)data;
    (void)pointer;
    (void)serial;
    (void)surface;
    night_platform_apply_mouse_position(wl_fixed_to_int(x), wl_fixed_to_int(y));
}

static void wayland_pointer_leave(void* data, struct wl_pointer* pointer,
                                  uint32_t serial, struct wl_surface* surface) {
    (void)data;
    (void)pointer;
    (void)serial;
    (void)surface;
}

static void wayland_pointer_motion(void* data, struct wl_pointer* pointer,
                                   uint32_t time, wl_fixed_t x, wl_fixed_t y) {
    (void)data;
    (void)pointer;
    (void)time;
    night_platform_apply_mouse_position(wl_fixed_to_int(x), wl_fixed_to_int(y));
}

static void wayland_pointer_button(void* data, struct wl_pointer* pointer,
                                   uint32_t serial, uint32_t time,
                                   uint32_t button, uint32_t state) {
    (void)data;
    (void)pointer;
    (void)serial;
    (void)time;
    int index = button == BTN_LEFT ? 0 : button == BTN_RIGHT ? 1 :
                button == BTN_MIDDLE ? 2 : -1;
    if (index >= 0) {
        night_platform_apply_mouse_button(
            index, state == WL_POINTER_BUTTON_STATE_PRESSED);
    }
}

static const struct wl_pointer_listener g_pointer_listener = {
    .enter = wayland_pointer_enter,
    .leave = wayland_pointer_leave,
    .motion = wayland_pointer_motion,
    .button = wayland_pointer_button
};

static void wayland_keyboard_keymap(void* data, struct wl_keyboard* keyboard,
                                    uint32_t format, int32_t fd, uint32_t size) {
    (void)data;
    (void)keyboard;
    (void)format;
    (void)size;
    close(fd);
}

static void wayland_keyboard_enter(void* data, struct wl_keyboard* keyboard,
                                   uint32_t serial, struct wl_surface* surface,
                                   struct wl_array* keys) {
    (void)data;
    (void)keyboard;
    (void)serial;
    (void)surface;
    (void)keys;
}

static void wayland_keyboard_leave(void* data, struct wl_keyboard* keyboard,
                                   uint32_t serial, struct wl_surface* surface) {
    (void)data;
    (void)keyboard;
    (void)serial;
    (void)surface;
}

static void wayland_keyboard_key(void* data, struct wl_keyboard* keyboard,
                                 uint32_t serial, uint32_t time,
                                 uint32_t key, uint32_t state) {
    (void)data;
    (void)keyboard;
    (void)serial;
    (void)time;
    night_platform_apply_key(map_key_code((int)key),
                             state == WL_KEYBOARD_KEY_STATE_PRESSED);
}

static void wayland_keyboard_modifiers(void* data, struct wl_keyboard* keyboard,
                                       uint32_t serial, uint32_t depressed,
                                       uint32_t latched, uint32_t locked,
                                       uint32_t group) {
    (void)data;
    (void)keyboard;
    (void)serial;
    (void)depressed;
    (void)latched;
    (void)locked;
    (void)group;
}

static const struct wl_keyboard_listener g_keyboard_listener = {
    .keymap = wayland_keyboard_keymap,
    .enter = wayland_keyboard_enter,
    .leave = wayland_keyboard_leave,
    .key = wayland_keyboard_key,
    .modifiers = wayland_keyboard_modifiers
};

static void wayland_seat_capabilities(void* data, struct wl_seat* seat,
                                      uint32_t capabilities) {
    (void)data;
    if ((capabilities & WL_SEAT_CAPABILITY_POINTER) && !g_window.wl_pointer) {
        g_window.wl_pointer = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(g_window.wl_pointer, &g_pointer_listener, NULL);
    } else if (!(capabilities & WL_SEAT_CAPABILITY_POINTER) && g_window.wl_pointer) {
        wl_pointer_destroy(g_window.wl_pointer);
        g_window.wl_pointer = NULL;
    }
    if ((capabilities & WL_SEAT_CAPABILITY_KEYBOARD) && !g_window.wl_keyboard) {
        g_window.wl_keyboard = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(g_window.wl_keyboard, &g_keyboard_listener, NULL);
    } else if (!(capabilities & WL_SEAT_CAPABILITY_KEYBOARD) && g_window.wl_keyboard) {
        wl_keyboard_destroy(g_window.wl_keyboard);
        g_window.wl_keyboard = NULL;
    }
}

static const struct wl_seat_listener g_seat_listener = {
    .capabilities = wayland_seat_capabilities
};

static void wayland_registry_global(void* data, struct wl_registry* registry,
                                   uint32_t name, const char* interface,
                                   uint32_t version) {
    (void)data;
    if (strcmp(interface, wl_compositor_interface.name) == 0) {
        uint32_t bind_version = version < 4 ? version : 4;
        g_window.wl_compositor = wl_registry_bind(
            registry, name, &wl_compositor_interface, bind_version);
    } else if (strcmp(interface, wl_shm_interface.name) == 0) {
        g_window.wl_shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
    } else if (strcmp(interface, wl_seat_interface.name) == 0) {
        uint32_t bind_version = version < 5 ? version : 5;
        g_window.wl_seat = wl_registry_bind(
            registry, name, &wl_seat_interface, bind_version);
        wl_seat_add_listener(g_window.wl_seat, &g_seat_listener, NULL);
    } else if (strcmp(interface, xdg_wm_base_interface.name) == 0) {
        g_window.xdg_wm_base = wl_registry_bind(
            registry, name, &xdg_wm_base_interface, 1);
        xdg_wm_base_add_listener(g_window.xdg_wm_base, &g_wm_base_listener, NULL);
    }
}

static void wayland_registry_remove(void* data, struct wl_registry* registry,
                                   uint32_t name) {
    (void)data;
    (void)registry;
    (void)name;
}

static const struct wl_registry_listener g_registry_listener = {
    .global = wayland_registry_global,
    .global_remove = wayland_registry_remove
};

static bool wayland_create(const char* title, int32_t width, int32_t height) {
    g_window.wl_display = wl_display_connect(NULL);
    if (!g_window.wl_display) return false;
    g_window.wl_registry = wl_display_get_registry(g_window.wl_display);
    if (!g_window.wl_registry) return false;
    wl_registry_add_listener(g_window.wl_registry, &g_registry_listener, NULL);
    if (wl_display_roundtrip(g_window.wl_display) < 0 ||
        !g_window.wl_compositor || !g_window.wl_shm ||
        !g_window.xdg_wm_base) {
        return false;
    }

    g_window.wl_surface = wl_compositor_create_surface(g_window.wl_compositor);
    if (!g_window.wl_surface) return false;
    g_window.xdg_surface = xdg_wm_base_get_xdg_surface(
        g_window.xdg_wm_base, g_window.wl_surface);
    if (!g_window.xdg_surface) return false;
    xdg_surface_add_listener(g_window.xdg_surface, &g_surface_listener, NULL);
    g_window.xdg_toplevel = xdg_surface_get_toplevel(g_window.xdg_surface);
    if (!g_window.xdg_toplevel) return false;
    xdg_toplevel_add_listener(g_window.xdg_toplevel, &g_toplevel_listener, NULL);
    xdg_toplevel_set_title(g_window.xdg_toplevel, title);
    xdg_toplevel_set_app_id(g_window.xdg_toplevel, "nightframework.app");
    wl_surface_commit(g_window.wl_surface);
    if (wl_display_roundtrip(g_window.wl_display) < 0) return false;

    if (g_window.width <= 0) g_window.width = width;
    if (g_window.height <= 0) g_window.height = height;
    night_platform_apply_resize(g_window.width, g_window.height);
    g_window.kind = NIGHT_LINUX_WINDOW_WAYLAND;
    g_night.native_window = &g_window;
    return true;
}

static void wayland_destroy_buffer(void) {
    if (g_window.wl_buffer) {
        wl_buffer_destroy(g_window.wl_buffer);
        g_window.wl_buffer = NULL;
    }
    if (g_window.wl_pixels && g_window.wl_buffer_size) {
        munmap(g_window.wl_pixels, g_window.wl_buffer_size);
        g_window.wl_pixels = NULL;
        g_window.wl_buffer_size = 0;
    }
    if (g_window.wl_buffer_fd >= 0) {
        close(g_window.wl_buffer_fd);
        g_window.wl_buffer_fd = -1;
    }
    g_window.wl_buffer_busy = false;
}

static void wayland_destroy(void) {
    if (g_window.wl_surface && g_window.wl_buffer) {
        wl_surface_attach(g_window.wl_surface, NULL, 0, 0);
        wl_surface_commit(g_window.wl_surface);
    }
    if (g_window.wl_buffer_busy && g_window.wl_display) {
        wl_display_roundtrip(g_window.wl_display);
    }
    wayland_destroy_buffer();
    if (g_window.wl_keyboard) wl_keyboard_destroy(g_window.wl_keyboard);
    if (g_window.wl_pointer) wl_pointer_destroy(g_window.wl_pointer);
    if (g_window.wl_seat) wl_seat_destroy(g_window.wl_seat);
    if (g_window.xdg_toplevel) xdg_toplevel_destroy(g_window.xdg_toplevel);
    if (g_window.xdg_surface) xdg_surface_destroy(g_window.xdg_surface);
    if (g_window.wl_surface) wl_surface_destroy(g_window.wl_surface);
    if (g_window.xdg_wm_base) xdg_wm_base_destroy(g_window.xdg_wm_base);
    if (g_window.wl_shm) wl_shm_destroy(g_window.wl_shm);
    if (g_window.wl_compositor) wl_compositor_destroy(g_window.wl_compositor);
    if (g_window.wl_registry) wl_registry_destroy(g_window.wl_registry);
    if (g_window.wl_display) wl_display_disconnect(g_window.wl_display);
    g_window.wl_display = NULL;
}

static bool wayland_poll(void) {
    if (wl_display_dispatch_pending(g_window.wl_display) < 0) return false;
    wl_display_flush(g_window.wl_display);
    struct pollfd descriptor = {wl_display_get_fd(g_window.wl_display), POLLIN, 0};
    int result = poll(&descriptor, 1, 0);
    if (result > 0 && (descriptor.revents & POLLIN)) {
        if (wl_display_dispatch(g_window.wl_display) < 0) return false;
    } else if ((result < 0 && errno != EINTR) ||
               (result > 0 && (descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)))) {
        return false;
    }
    return !g_window.close_requested;
}

static bool wayland_ensure_buffer(int32_t width, int32_t height) {
    if (g_window.wl_buffer && g_window.wl_buffer_size ==
        (size_t)width * (size_t)height * sizeof(uint32_t)) {
        return true;
    }
    if (g_window.wl_buffer_busy) return false;
    wayland_destroy_buffer();

    if (width > INT32_MAX / (int32_t)sizeof(uint32_t) ||
        (size_t)width > SIZE_MAX / (size_t)height / sizeof(uint32_t)) return false;
    size_t bytes = (size_t)width * (size_t)height * sizeof(uint32_t);
    int stride = width * (int)sizeof(uint32_t);
    char path[] = "/tmp/nightframework-shm-XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) return false;
    unlink(path);
    if (ftruncate(fd, (off_t)bytes) != 0) {
        close(fd);
        return false;
    }
    void* pixels = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (pixels == MAP_FAILED) {
        close(fd);
        return false;
    }
    if (bytes > INT32_MAX) {
        munmap(pixels, bytes);
        close(fd);
        return false;
    }
    struct wl_shm_pool* pool = wl_shm_create_pool(g_window.wl_shm, fd, (int)bytes);
    if (!pool) {
        munmap(pixels, bytes);
        close(fd);
        return false;
    }
    struct wl_buffer* buffer = wl_shm_pool_create_buffer(
        pool, 0, width, height, stride, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);
    close(fd);
    if (!buffer) {
        munmap(pixels, bytes);
        return false;
    }
    wl_buffer_add_listener(buffer, &g_buffer_listener, NULL);
    g_window.wl_buffer = buffer;
    g_window.wl_pixels = pixels;
    g_window.wl_buffer_size = bytes;
    return true;
}

static void wayland_present(const uint32_t* pixels, int32_t width, int32_t height) {
    if (!pixels || width <= 0 || height <= 0 ||
        !wayland_ensure_buffer(width, height)) return;
    uint32_t* output = (uint32_t*)g_window.wl_pixels;
    size_t count = (size_t)width * (size_t)height;
    for (size_t i = 0; i < count; ++i) {
        uint32_t pixel = pixels[i];
        output[i] = (pixel & 0xFF00FF00u) |
                    ((pixel & 0x000000FFu) << 16) |
                    ((pixel & 0x00FF0000u) >> 16);
    }
    wl_surface_attach(g_window.wl_surface, g_window.wl_buffer, 0, 0);
    wl_surface_damage(g_window.wl_surface, 0, 0, width, height);
    wl_surface_commit(g_window.wl_surface);
    g_window.wl_buffer_busy = true;
    wl_display_flush(g_window.wl_display);
}
#endif

bool night_platform_window_create(const char* title, int32_t width,
                                  int32_t height, bool resizable) {
    memset(&g_window, 0, sizeof(g_window));
    joystick_initialize();
#if defined(NIGHT_HAS_WAYLAND)
    g_window.wl_buffer_fd = -1;
    if ((getenv("WAYLAND_DISPLAY") || getenv("WAYLAND_SOCKET")) &&
        wayland_create(title, width, height)) {
        return true;
    }
    if (g_window.wl_display) wayland_destroy();
    memset(&g_window, 0, sizeof(g_window));
    g_window.wl_buffer_fd = -1;
#endif
#if defined(NIGHT_HAS_X11)
    if (x11_create(title, width, height, resizable)) return true;
    x11_destroy();
#else
    (void)title;
    (void)width;
    (void)height;
    (void)resizable;
#endif
    fprintf(stderr,
            "[NightFramework] Could not create a Linux window. Install X11 or Wayland development/runtime support.\n");
    return false;
}

void night_platform_window_destroy(void) {
    for (int32_t i = 0; i < NIGHT_MAX_GAMEPADS; ++i) {
        if (g_joystick_fds[i] >= 0) close(g_joystick_fds[i]);
        g_joystick_fds[i] = -1;
        night_platform_apply_gamepad(i, false, 0, NULL);
    }
    if (g_window.kind == NIGHT_LINUX_WINDOW_X11) {
#if defined(NIGHT_HAS_X11)
        x11_destroy();
#endif
    } else if (g_window.kind == NIGHT_LINUX_WINDOW_WAYLAND) {
#if defined(NIGHT_HAS_WAYLAND)
        wayland_destroy();
#endif
    }
    memset(&g_window, 0, sizeof(g_window));
    g_night.native_window = NULL;
}

bool night_platform_window_poll(void) {
    bool keep_running;
    if (g_window.kind == NIGHT_LINUX_WINDOW_X11) {
#if defined(NIGHT_HAS_X11)
        keep_running = x11_poll();
#else
        return false;
#endif
    } else if (g_window.kind == NIGHT_LINUX_WINDOW_WAYLAND) {
#if defined(NIGHT_HAS_WAYLAND)
        keep_running = wayland_poll();
#else
        return false;
#endif
    } else {
        return false;
    }
    joystick_poll();
    return keep_running;
}

double night_platform_get_time_sec(void) {
    struct timespec time_value;
    if (clock_gettime(CLOCK_MONOTONIC, &time_value) != 0) return 0.0;
    return (double)time_value.tv_sec + (double)time_value.tv_nsec * 1.0e-9;
}

void night_platform_present_pixels(const uint32_t* pixels, int32_t width, int32_t height) {
    if (g_window.kind == NIGHT_LINUX_WINDOW_X11) {
#if defined(NIGHT_HAS_X11)
        x11_present(pixels, width, height);
#endif
    } else if (g_window.kind == NIGHT_LINUX_WINDOW_WAYLAND) {
#if defined(NIGHT_HAS_WAYLAND)
        wayland_present(pixels, width, height);
#endif
    }
}

bool night_platform_vibrate(float duration_sec, float intensity) {
    (void)duration_sec;
    (void)intensity;
    return false;
}

bool night_platform_gamepad_rumble(int32_t gamepad, float low_frequency,
                                   float high_frequency, float duration_sec) {
    (void)gamepad;
    (void)low_frequency;
    (void)high_frequency;
    (void)duration_sec;
    return false;
}

#endif
