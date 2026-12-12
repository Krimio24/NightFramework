#if !defined(_WIN32)

#include "night_internal.h"

bool night_dxr_shadows_initialize(void) { return false; }
void night_dxr_shadows_shutdown(void) {}
bool night_dxr_shadows_supported(void) { return false; }
bool night_dxr_shadows_execute(NightPBRVertex* vertices, size_t vertex_count,
                               NightVec3 light_direction) {
    (void)vertices;
    (void)vertex_count;
    (void)light_direction;
    return false;
}

#endif
