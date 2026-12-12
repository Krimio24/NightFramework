#ifndef NIGHT_ANDROID_INTERNAL_H
#define NIGHT_ANDROID_INTERNAL_H

#include <android_native_app_glue.h>

#ifdef __cplusplus
extern "C" {
#endif

void night_android_set_app(struct android_app* app);

#ifdef __cplusplus
}
#endif

#endif
