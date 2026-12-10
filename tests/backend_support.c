#include <night.h>

int main(void) {
    if (!night_is_backend_supported(NIGHT_BACKEND_CPU)) return 1;
#if defined(_WIN32)
    if (!night_is_backend_supported(NIGHT_BACKEND_DX11)) return 2;
    if (night_is_backend_supported(NIGHT_BACKEND_VULKAN)) return 3;
#else
    if (night_is_backend_supported(NIGHT_BACKEND_DX11)) return 4;
#endif
    return 0;
}
