#include "night_internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincodec.h>
#include <objbase.h>
#endif

struct NightSprite {
    uint32_t* pixels;
    int32_t width;
    int32_t height;
    float x;
    float y;
};

NIGHT_API NightSprite* night_sprite_create(void) {
    return (NightSprite*)calloc(1, sizeof(NightSprite));
}

NIGHT_API void night_sprite_destroy(NightSprite* sprite) {
    if (!sprite) return;
    free(sprite->pixels);
    free(sprite);
}

NIGHT_API bool night_sprite_load(NightSprite* sprite, const char* asset_path,
                                 NightImageFormat format) {
    if (!sprite || !asset_path || format != NIGHT_IMAGE_PNG) return false;
#if defined(_WIN32)
    const uint8_t* asset_data = NULL;
    size_t asset_size = 0;
    if (!night_asset_read(asset_path, &asset_data, &asset_size) ||
        asset_size == 0 || asset_size > UINT_MAX) {
        return false;
    }

    HRESULT com_hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    bool uninitialize_com = SUCCEEDED(com_hr);
    if (FAILED(com_hr) && com_hr != RPC_E_CHANGED_MODE) return false;

    IWICImagingFactory* factory = NULL;
    IWICStream* stream = NULL;
    IWICBitmapDecoder* decoder = NULL;
    IWICBitmapFrameDecode* frame = NULL;
    IWICFormatConverter* converter = NULL;
    uint32_t* pixels = NULL;
    UINT width = 0;
    UINT height = 0;
    bool success = false;

    HRESULT hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                                  &IID_IWICImagingFactory, (void**)&factory);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateStream(factory, &stream);
    if (SUCCEEDED(hr)) {
        hr = IWICStream_InitializeFromMemory(stream, (BYTE*)asset_data, (DWORD)asset_size);
    }
    if (SUCCEEDED(hr)) {
        hr = IWICImagingFactory_CreateDecoderFromStream(
            factory, (IStream*)stream, NULL, WICDecodeMetadataCacheOnLoad, &decoder);
    }
    if (SUCCEEDED(hr)) hr = IWICBitmapDecoder_GetFrame(decoder, 0, &frame);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateFormatConverter(factory, &converter);
    if (SUCCEEDED(hr)) {
        hr = IWICFormatConverter_Initialize(
            converter, (IWICBitmapSource*)frame, &GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom);
    }
    if (SUCCEEDED(hr)) hr = IWICFormatConverter_GetSize(converter, &width, &height);

    if (SUCCEEDED(hr) && width > 0 && height > 0 &&
        width <= INT32_MAX && height <= INT32_MAX &&
        (size_t)width <= SIZE_MAX / (size_t)height &&
        (size_t)width * (size_t)height <= SIZE_MAX / sizeof(uint32_t) &&
        (size_t)width * sizeof(uint32_t) <= UINT_MAX &&
        (size_t)width * (size_t)height * sizeof(uint32_t) <= UINT_MAX) {
        pixels = (uint32_t*)malloc((size_t)width * (size_t)height * sizeof(uint32_t));
        if (pixels) {
            hr = IWICFormatConverter_CopyPixels(
                converter, NULL, width * (UINT)sizeof(uint32_t),
                width * height * (UINT)sizeof(uint32_t), (BYTE*)pixels);
            success = SUCCEEDED(hr);
        }
    }

    if (converter) IWICFormatConverter_Release(converter);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (decoder) IWICBitmapDecoder_Release(decoder);
    if (stream) IWICStream_Release(stream);
    if (factory) IWICImagingFactory_Release(factory);
    if (uninitialize_com) CoUninitialize();

    if (!success) {
        free(pixels);
        return false;
    }
    free(sprite->pixels);
    sprite->pixels = pixels;
    sprite->width = (int32_t)width;
    sprite->height = (int32_t)height;
    return true;
#else
    (void)asset_path;
    return false;
#endif
}

NIGHT_API void night_sprite_set_position(NightSprite* sprite, float x, float y) {
    if (!sprite || !isfinite(x) || !isfinite(y) ||
        (double)x < (double)INT32_MIN || (double)x > (double)INT32_MAX ||
        (double)y < (double)INT32_MIN || (double)y > (double)INT32_MAX) return;
    sprite->x = x;
    sprite->y = y;
}

NIGHT_API void night_sprite_draw(const NightSprite* sprite) {
    if (!sprite || !sprite->pixels || !isfinite(sprite->x) || !isfinite(sprite->y) ||
        (double)sprite->x < (double)INT32_MIN || (double)sprite->x > (double)INT32_MAX ||
        (double)sprite->y < (double)INT32_MIN || (double)sprite->y > (double)INT32_MAX) return;
    night_fb_blit_rgba(sprite->pixels, sprite->width, sprite->height,
                       (int32_t)sprite->x, (int32_t)sprite->y);
}
