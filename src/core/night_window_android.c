#if defined(__ANDROID__)

#include "night_internal.h"
#include "../../platforms/android/night_android_internal.h"
#include <android/input.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <math.h>
#include <string.h>
#include <time.h>

static struct android_app* g_android_app;
static ANativeWindow* g_android_window;

static int32_t android_process_input(struct android_app* app, AInputEvent* event);
static void android_process_command(struct android_app* app, int32_t command);

void night_android_set_app(struct android_app* app) {
    g_android_app = app;
    if (app) {
        app->onInputEvent = android_process_input;
        app->onAppCmd = android_process_command;
    }
}

static void android_set_window(ANativeWindow* window) {
    if (window == g_android_window) return;
    if (g_android_window) ANativeWindow_release(g_android_window);
    g_android_window = window;
    if (g_android_window) {
        ANativeWindow_acquire(g_android_window);
        ANativeWindow_setBuffersGeometry(
            g_android_window, g_night.width, g_night.height, WINDOW_FORMAT_RGBA_8888);
    }
    g_night.native_window = g_android_window;
}

static int android_key_to_night(int key_code) {
    switch (key_code) {
        case AKEYCODE_W: return NIGHT_KEY_W;
        case AKEYCODE_A: return NIGHT_KEY_A;
        case AKEYCODE_S: return NIGHT_KEY_S;
        case AKEYCODE_D: return NIGHT_KEY_D;
        case AKEYCODE_Q: return NIGHT_KEY_Q;
        case AKEYCODE_E: return NIGHT_KEY_E;
        case AKEYCODE_M: return NIGHT_KEY_M;
        case AKEYCODE_V: return NIGHT_KEY_V;
        case AKEYCODE_SPACE: return NIGHT_KEY_SPACE;
        case AKEYCODE_ESCAPE: return NIGHT_KEY_ESCAPE;
        case AKEYCODE_ENTER: return NIGHT_KEY_ENTER;
        case AKEYCODE_TAB: return NIGHT_KEY_TAB;
        case AKEYCODE_DPAD_UP: return NIGHT_KEY_UP;
        case AKEYCODE_DPAD_DOWN: return NIGHT_KEY_DOWN;
        case AKEYCODE_DPAD_LEFT: return NIGHT_KEY_LEFT;
        case AKEYCODE_DPAD_RIGHT: return NIGHT_KEY_RIGHT;
        default: return 0;
    }
}

static int32_t android_process_input(struct android_app* app, AInputEvent* event) {
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
        int key = android_key_to_night(AKeyEvent_getKeyCode(event));
        if (key) {
            night_platform_apply_key(key, AKeyEvent_getAction(event) == AKEY_EVENT_ACTION_DOWN);
            return 1;
        }
        return 0;
    }
    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) return 0;

    int32_t action = AMotionEvent_getAction(event);
    int32_t action_index = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                           AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
    int32_t action_type = action & AMOTION_EVENT_ACTION_MASK;
    size_t count = (size_t)AMotionEvent_getPointerCount(event);
    bool down = action_type == AMOTION_EVENT_ACTION_DOWN ||
                action_type == AMOTION_EVENT_ACTION_POINTER_DOWN ||
                action_type == AMOTION_EVENT_ACTION_MOVE;
    for (size_t i = 0; i < count; ++i) {
        if ((action_type == AMOTION_EVENT_ACTION_POINTER_UP ||
             action_type == AMOTION_EVENT_ACTION_UP) && (int32_t)i == action_index) {
            down = false;
        } else if (action_type == AMOTION_EVENT_ACTION_POINTER_UP ||
                   action_type == AMOTION_EVENT_ACTION_UP) {
            down = true;
        }
        int32_t id = AMotionEvent_getPointerId(event, (size_t)i);
        float x = AMotionEvent_getX(event, (size_t)i);
        float y = AMotionEvent_getY(event, (size_t)i);
        night_platform_apply_touch(id, x, y, down);
        if ((int32_t)i == action_index) {
            night_platform_apply_mouse_position((int32_t)x, (int32_t)y);
            night_platform_apply_mouse_button(0, down);
        }
    }

    if (action_type == AMOTION_EVENT_ACTION_CANCEL) {
        for (size_t i = 0; i < count; ++i) {
            night_platform_apply_touch(AMotionEvent_getPointerId(event, i),
                                       AMotionEvent_getX(event, i),
                                       AMotionEvent_getY(event, i), false);
        }
        night_platform_apply_mouse_button(0, false);
    }
    (void)app;
    return 1;
}

static void android_process_command(struct android_app* app, int32_t command) {
    switch (command) {
        case APP_CMD_INIT_WINDOW:
            android_set_window(app->window);
            break;
        case APP_CMD_TERM_WINDOW:
            android_set_window(NULL);
            break;
        case APP_CMD_WINDOW_RESIZED:
            if (app->window) {
                night_platform_apply_resize(
                    ANativeWindow_getWidth(app->window), ANativeWindow_getHeight(app->window));
            }
            break;
        case APP_CMD_DESTROY:
            g_night.should_close = true;
            break;
        default:
            break;
    }
}

bool night_platform_window_create(const char* title, int32_t width, int32_t height,
                                  bool resizable) {
    (void)title;
    (void)resizable;
    if (!g_android_app || !g_android_app->window) return false;
    android_set_window(g_android_app->window);
    if (g_android_window) {
        ANativeWindow_setBuffersGeometry(
            g_android_window, width, height, WINDOW_FORMAT_RGBA_8888);
    }
    return g_android_window != NULL;
}

void night_platform_window_destroy(void) {
    android_set_window(NULL);
}

bool night_platform_window_poll(void) {
    if (!g_android_app) return false;
    int events = 0;
    struct android_poll_source* source = NULL;
    int timeout = g_android_app->window ? 0 : -1;
    int ident;
    while ((ident = ALooper_pollOnce(timeout, NULL, &events, (void**)&source)) >= 0) {
        if (source) source->process(g_android_app, source);
        if (g_android_app->destroyRequested) return false;
        timeout = 0;
    }
    return !g_android_app->destroyRequested;
}

void night_platform_apply_resize(int32_t width, int32_t height) {
    if (width <= 0 || height <= 0) return;
    if (night_fb_resize(width, height)) {
        g_night.width = width;
        g_night.height = height;
    }
    if (g_night.backend_vt && g_night.backend_vt->resize) {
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

double night_platform_get_time_sec(void) {
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (double)time.tv_sec + (double)time.tv_nsec * 1e-9;
}

bool night_platform_vibrate(float duration_sec, float intensity) {
    if (!g_android_app || !isfinite(duration_sec) || !isfinite(intensity) ||
        duration_sec <= 0.0f || duration_sec > 10.0f ||
        intensity < 0.0f || intensity > 1.0f) {
        return false;
    }
    if (intensity == 0.0f) return true;
    JavaVM* vm = g_android_app->activity->vm;
    JNIEnv* env = NULL;
    bool attached = false;
    if ((*vm)->GetEnv(vm, (void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        if ((*vm)->AttachCurrentThread(vm, &env, NULL) != JNI_OK) return false;
        attached = true;
    }
    jclass context_class = (*env)->FindClass(env, "android/content/Context");
    jfieldID vibrator_service = context_class
        ? (*env)->GetStaticFieldID(env, context_class, "VIBRATOR_SERVICE", "Ljava/lang/String;")
        : NULL;
    jobject service_name = vibrator_service
        ? (*env)->GetStaticObjectField(env, context_class, vibrator_service)
        : NULL;
    jclass activity_class = (*env)->GetObjectClass(env, g_android_app->activity->clazz);
    jmethodID get_service = activity_class
        ? (*env)->GetMethodID(env, activity_class, "getSystemService",
                              "(Ljava/lang/String;)Ljava/lang/Object;")
        : NULL;
    jobject vibrator = get_service && service_name
        ? (*env)->CallObjectMethod(env, g_android_app->activity->clazz,
                                   get_service, service_name)
        : NULL;
    jclass vibrator_class = vibrator ? (*env)->GetObjectClass(env, vibrator) : NULL;
    jlong duration_ms = (jlong)(duration_sec * 1000.0f);
    jclass version_class = (*env)->FindClass(env, "android/os/Build$VERSION");
    jfieldID sdk_version_field = version_class
        ? (*env)->GetStaticFieldID(env, version_class, "SDK_INT", "I")
        : NULL;
    jint sdk_version = sdk_version_field
        ? (*env)->GetStaticIntField(env, version_class, sdk_version_field)
        : 0;
    jobject effect = NULL;
    jclass effect_class = NULL;
    jmethodID vibrate = NULL;
    if (sdk_version >= 26) {
        effect_class = (*env)->FindClass(env, "android/os/VibrationEffect");
        jmethodID create_one_shot = effect_class
            ? (*env)->GetStaticMethodID(env, effect_class, "createOneShot",
                                        "(JI)Landroid/os/VibrationEffect;")
            : NULL;
        if (create_one_shot) {
            jint amplitude = (jint)(intensity * 255.0f);
            if (amplitude < 1) amplitude = 1;
            effect = (*env)->CallStaticObjectMethod(
                env, effect_class, create_one_shot, duration_ms, amplitude);
            vibrate = vibrator_class
                ? (*env)->GetMethodID(env, vibrator_class, "vibrate",
                                      "(Landroid/os/VibrationEffect;)V")
                : NULL;
            if (effect && vibrate) {
                (*env)->CallVoidMethod(env, vibrator, vibrate, effect);
            }
        }
    } else if (vibrator_class) {
        vibrate = (*env)->GetMethodID(env, vibrator_class, "vibrate", "(J)V");
        if (vibrate) (*env)->CallVoidMethod(env, vibrator, vibrate, duration_ms);
    }
    bool success = vibrate && !(*env)->ExceptionCheck(env);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    if (effect) (*env)->DeleteLocalRef(env, effect);
    if (effect_class) (*env)->DeleteLocalRef(env, effect_class);
    if (version_class) (*env)->DeleteLocalRef(env, version_class);
    if (vibrator_class) (*env)->DeleteLocalRef(env, vibrator_class);
    if (vibrator) (*env)->DeleteLocalRef(env, vibrator);
    if (activity_class) (*env)->DeleteLocalRef(env, activity_class);
    if (service_name) (*env)->DeleteLocalRef(env, service_name);
    if (context_class) (*env)->DeleteLocalRef(env, context_class);
    if (attached) (*vm)->DetachCurrentThread(vm);
    return success;
}

bool night_platform_gamepad_rumble(int32_t gamepad, float low_frequency,
                                   float high_frequency, float duration_sec) {
    (void)gamepad;
    (void)low_frequency;
    (void)high_frequency;
    (void)duration_sec;
    return false;
}

void night_platform_present_pixels(const uint32_t* pixels, int32_t width, int32_t height) {
    if (!g_android_window || !pixels || width <= 0 || height <= 0) return;
    ANativeWindow_Buffer buffer;
    if (ANativeWindow_lock(g_android_window, &buffer, NULL) != 0) return;
    uint32_t copy_width = (uint32_t)(width < buffer.width ? width : buffer.width);
    uint32_t copy_height = (uint32_t)(height < buffer.height ? height : buffer.height);
    for (uint32_t y = 0; y < copy_height; ++y) {
        memcpy((uint8_t*)buffer.bits + (size_t)y * (size_t)buffer.stride * 4,
               pixels + (size_t)y * (size_t)width, (size_t)copy_width * 4);
    }
    ANativeWindow_unlockAndPost(g_android_window);
}

#endif
