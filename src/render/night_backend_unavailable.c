#include "night_internal.h"

#if !defined(_WIN32)
const NightBackendVTable* night_backend_dx11_vt(void) { return NULL; }
#endif

const NightBackendVTable* night_backend_dx12_vt(void) { return NULL; }
const NightBackendVTable* night_backend_gl_vt(void) { return NULL; }
const NightBackendVTable* night_backend_vulkan_vt(void) { return NULL; }
#if !defined(__APPLE__)
const NightBackendVTable* night_backend_metal_vt(void) { return NULL; }
#endif
#if !defined(__EMSCRIPTEN__)
const NightBackendVTable* night_backend_webgl_vt(void) { return NULL; }
#endif
