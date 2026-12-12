#include "night_internal.h"
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define NIGHT_SPRITE_MAX_ATLAS_BYTES (4u * 1024u * 1024u)

#if defined(_WIN32)
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincodec.h>
#include <objbase.h>
#endif

NIGHT_API NightSprite* night_sprite_create(void) {
    NightSprite* sprite = (NightSprite*)calloc(1, sizeof(NightSprite));
    if (sprite) {
        sprite->scale_x = 1.0f;
        sprite->scale_y = 1.0f;
    }
    return sprite;
}

NIGHT_API void night_sprite_destroy(NightSprite* sprite) {
    if (!sprite) return;
    free(sprite->pixels);
    free(sprite->atlas_frames);
    free(sprite->animation_frames);
    night_sprite_clear_animations(sprite);
    free(sprite);
}

NIGHT_API bool night_sprite_set_pixels(NightSprite* sprite, const uint8_t* rgba_pixels,
                                       int32_t width, int32_t height) {
    if (!sprite || !rgba_pixels || width <= 0 || height <= 0 ||
        (size_t)width > SIZE_MAX / (size_t)height / sizeof(uint32_t)) {
        return false;
    }
    size_t pixel_count = (size_t)width * (size_t)height;
    if (pixel_count > SIZE_MAX / sizeof(uint32_t) ||
        pixel_count * sizeof(uint32_t) > UINT_MAX) {
        return false;
    }
    uint32_t* pixels = (uint32_t*)malloc(pixel_count * sizeof(uint32_t));
    if (!pixels) return false;
    memcpy(pixels, rgba_pixels, pixel_count * sizeof(uint32_t));

    free(sprite->pixels);
    sprite->pixels = pixels;
    sprite->width = width;
    sprite->height = height;
    free(sprite->atlas_frames);
    sprite->atlas_frames = NULL;
    sprite->atlas_frame_count = 0;
    free(sprite->animation_frames);
    sprite->animation_frames = NULL;
    sprite->animation_frame_count = 0;
    sprite->current_animation_frame = 0;
    sprite->animation_time = 0.0f;
    night_sprite_clear_animations(sprite);
    return true;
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
    free(sprite->atlas_frames);
    sprite->atlas_frames = NULL;
    sprite->atlas_frame_count = 0;
    free(sprite->animation_frames);
    sprite->animation_frames = NULL;
    sprite->animation_frame_count = 0;
    night_sprite_clear_animations(sprite);
    return true;
#else
    (void)asset_path;
    return false;
#endif
}

static bool atlas_attribute_value(const char* element, const char* element_end,
                                 const char* attribute, const char** out_value,
                                 size_t* out_length) {
    size_t attribute_length = strlen(attribute);
    const char* cursor = element;
    while (cursor < element_end) {
        while (cursor < element_end && (*cursor == ' ' || *cursor == '\t' ||
               *cursor == '\r' || *cursor == '\n' || *cursor == '/')) ++cursor;
        const char* name_start = cursor;
        while (cursor < element_end && ((*cursor >= 'A' && *cursor <= 'Z') ||
               (*cursor >= 'a' && *cursor <= 'z') || *cursor == '_')) ++cursor;
        size_t name_length = (size_t)(cursor - name_start);
        while (cursor < element_end && (*cursor == ' ' || *cursor == '\t' ||
               *cursor == '\r' || *cursor == '\n')) ++cursor;
        if (cursor >= element_end || *cursor != '=') {
            while (cursor < element_end && *cursor != ' ' && *cursor != '\t' &&
                   *cursor != '\r' && *cursor != '\n') ++cursor;
            continue;
        }
        ++cursor;
        while (cursor < element_end && (*cursor == ' ' || *cursor == '\t' ||
               *cursor == '\r' || *cursor == '\n')) ++cursor;
        if (cursor >= element_end || (*cursor != '"' && *cursor != '\'')) return false;
        char quote = *cursor++;
        const char* value_start = cursor;
        while (cursor < element_end && *cursor != quote) ++cursor;
        if (cursor >= element_end) return false;
        if (name_length == attribute_length &&
            memcmp(name_start, attribute, attribute_length) == 0) {
            *out_value = value_start;
            *out_length = (size_t)(cursor - value_start);
            return true;
        }
        ++cursor;
    }
    return false;
}

static bool atlas_integer(const char* element, const char* element_end,
                          const char* name, int32_t default_value, bool required,
                          int32_t* out_value) {
    const char* value = NULL;
    size_t length = 0;
    if (!atlas_attribute_value(element, element_end, name, &value, &length)) {
        if (required) return false;
        *out_value = default_value;
        return true;
    }
    errno = 0;
    char* parsed_end = NULL;
    long parsed = strtol(value, &parsed_end, 10);
    if (errno || (size_t)(parsed_end - value) != length ||
        parsed < INT32_MIN || parsed > INT32_MAX) return false;
    *out_value = (int32_t)parsed;
    return true;
}

static bool parse_sparrow_atlas(const uint8_t* xml_data, size_t xml_size,
                                int32_t image_width, int32_t image_height,
                                NightSpriteFrame** out_frames, size_t* out_count) {
    if (!xml_data || !xml_size || xml_size > NIGHT_SPRITE_MAX_ATLAS_BYTES ||
        !out_frames || !out_count) return false;
    char* xml = (char*)malloc(xml_size + 1);
    NightSpriteFrame* frames = (NightSpriteFrame*)calloc(4096, sizeof(NightSpriteFrame));
    if (!xml || !frames) {
        free(xml);
        free(frames);
        return false;
    }
    memcpy(xml, xml_data, xml_size);
    xml[xml_size] = '\0';

    size_t count = 0;
    char* cursor = xml;
    while ((cursor = strstr(cursor, "<SubTexture")) != NULL) {
        char after_tag = cursor[11];
        if ((after_tag >= 'A' && after_tag <= 'Z') ||
            (after_tag >= 'a' && after_tag <= 'z') || after_tag == '_') {
            cursor += 11;
            continue;
        }
        char* element_end = strchr(cursor + 11, '>');
        if (!element_end || count == 4096) goto fail;
        NightSpriteFrame* frame = &frames[count];
        const char* name = NULL;
        size_t name_length = 0;
        int32_t frame_width;
        int32_t frame_height;
        if (!atlas_attribute_value(cursor + 11, element_end, "name", &name, &name_length) ||
            !name_length || name_length >= sizeof(frame->name) ||
            !atlas_integer(cursor + 11, element_end, "x", 0, true, &frame->x) ||
            !atlas_integer(cursor + 11, element_end, "y", 0, true, &frame->y) ||
            !atlas_integer(cursor + 11, element_end, "width", 0, true, &frame->width) ||
            !atlas_integer(cursor + 11, element_end, "height", 0, true, &frame->height) ||
            !atlas_integer(cursor + 11, element_end, "frameX", 0, false, &frame->frame_x) ||
            !atlas_integer(cursor + 11, element_end, "frameY", 0, false, &frame->frame_y) ||
            !atlas_integer(cursor + 11, element_end, "frameWidth", frame->width, false,
                           &frame_width) ||
            !atlas_integer(cursor + 11, element_end, "frameHeight", frame->height, false,
                           &frame_height) ||
            frame->x < 0 || frame->y < 0 || frame->width <= 0 || frame->height <= 0 ||
            frame_width <= 0 || frame_height <= 0 ||
            (int64_t)frame->x + frame->width > image_width ||
            (int64_t)frame->y + frame->height > image_height) {
            goto fail;
        }
        memcpy(frame->name, name, name_length);
        frame->name[name_length] = '\0';
        ++count;
        cursor = element_end + 1;
    }
    free(xml);
    if (!count) {
        free(frames);
        return false;
    }
    *out_frames = frames;
    *out_count = count;
    return true;

fail:
    free(xml);
    free(frames);
    return false;
}

NIGHT_API bool night_sprite_play(NightSprite* sprite, const char* animation_prefix,
                                 float frames_per_second, bool loop) {
    if (!sprite || !sprite->atlas_frames || !animation_prefix || !animation_prefix[0] ||
        !isfinite(frames_per_second) || frames_per_second <= 0.0f ||
        frames_per_second > 1000.0f) return false;
    size_t prefix_length = strlen(animation_prefix);
    size_t match_count = 0;
    for (size_t i = 0; i < sprite->atlas_frame_count; ++i) {
        if (strncmp(sprite->atlas_frames[i].name, animation_prefix, prefix_length) == 0) {
            ++match_count;
        }
    }
    if (!match_count) return false;
    size_t* animation_frames = (size_t*)malloc(match_count * sizeof(size_t));
    if (!animation_frames) return false;
    size_t next_frame = 0;
    for (size_t i = 0; i < sprite->atlas_frame_count; ++i) {
        if (strncmp(sprite->atlas_frames[i].name, animation_prefix, prefix_length) == 0) {
            animation_frames[next_frame++] = i;
        }
    }
    free(sprite->animation_frames);
    sprite->animation_frames = animation_frames;
    sprite->animation_frame_count = match_count;
    sprite->current_animation_frame = 0;
    sprite->named_animation_active = false;
    sprite->animation_frames_per_second = frames_per_second;
    sprite->animation_time = 0.0f;
    sprite->animation_loop = loop;
    return true;
}

NIGHT_API bool night_sprite_load_sparrow(NightSprite* sprite, const char* image_asset_path,
                                         const char* atlas_asset_path,
                                         const char* animation_prefix, float frames_per_second,
                                         bool loop) {
    if (!sprite || !image_asset_path || !atlas_asset_path) return false;
    const uint8_t* xml_data = NULL;
    size_t xml_size = 0;
    if (!night_asset_read(atlas_asset_path, &xml_data, &xml_size) ||
        xml_size > NIGHT_SPRITE_MAX_ATLAS_BYTES) return false;

    NightSpriteFrame* frames = NULL;
    size_t frame_count = 0;
    if (!night_sprite_load(sprite, image_asset_path, NIGHT_IMAGE_PNG) ||
        !parse_sparrow_atlas(xml_data, xml_size, sprite->width, sprite->height,
                             &frames, &frame_count)) {
        free(frames);
        return false;
    }
    sprite->atlas_frames = frames;
    sprite->atlas_frame_count = frame_count;
    if (!night_sprite_play(sprite, animation_prefix, frames_per_second, loop)) {
        free(sprite->atlas_frames);
        sprite->atlas_frames = NULL;
        sprite->atlas_frame_count = 0;
        return false;
    }
    return true;
}

NIGHT_API void night_sprite_update(NightSprite* sprite, float delta_time) {
    size_t frame_count = sprite && sprite->named_animation_active
        ? sprite->animations[sprite->active_animation_index].pose_count
        : (sprite ? sprite->animation_frame_count : 0);
    if (!sprite || !frame_count || !isfinite(delta_time) ||
        delta_time <= 0.0f) return;
    double frame_duration = 1.0 / (double)sprite->animation_frames_per_second;
    double elapsed = (double)sprite->animation_time + (double)delta_time;
    double frame_steps = floor(elapsed / frame_duration);
    if (frame_steps < 1.0) {
        sprite->animation_time = (float)elapsed;
        return;
    }
    double remainder = fmod(elapsed, frame_duration);
    if (sprite->animation_loop) {
        size_t steps = (size_t)fmod(frame_steps, (double)frame_count);
        sprite->current_animation_frame =
            (sprite->current_animation_frame + steps) % frame_count;
        sprite->animation_time = (float)remainder;
    } else {
        size_t frames_remaining =
            frame_count - 1 - sprite->current_animation_frame;
        if (frame_steps >= (double)frames_remaining) {
            sprite->current_animation_frame = frame_count - 1;
            sprite->animation_time = 0.0f;
        } else {
            sprite->current_animation_frame += (size_t)frame_steps;
            sprite->animation_time = (float)remainder;
        }
    }
}

NIGHT_API size_t night_sprite_frame_count(const NightSprite* sprite) {
    if (!sprite) return 0;
    return sprite->named_animation_active
        ? sprite->animations[sprite->active_animation_index].pose_count
        : sprite->animation_frame_count;
}

NIGHT_API size_t night_sprite_frame_index(const NightSprite* sprite) {
    return sprite ? sprite->current_animation_frame : 0;
}

NIGHT_API void night_sprite_set_position(NightSprite* sprite, float x, float y) {
    if (!sprite || !isfinite(x) || !isfinite(y) ||
        (double)x < (double)INT32_MIN || (double)x > (double)INT32_MAX ||
        (double)y < (double)INT32_MIN || (double)y > (double)INT32_MAX) return;
    sprite->x = x;
    sprite->y = y;
}

NIGHT_API bool night_sprite_set_scale(NightSprite* sprite, float scale_x, float scale_y) {
    if (!sprite || !isfinite(scale_x) || !isfinite(scale_y) ||
        fabsf(scale_x) > 100.0f || fabsf(scale_y) > 100.0f) return false;
    sprite->scale_x = scale_x;
    sprite->scale_y = scale_y;
    return true;
}

NIGHT_API void night_sprite_draw(const NightSprite* sprite) {
    if (!sprite || !sprite->pixels || !isfinite(sprite->x) || !isfinite(sprite->y) ||
        (double)sprite->x < (double)INT32_MIN || (double)sprite->x > (double)INT32_MAX ||
        (double)sprite->y < (double)INT32_MIN || (double)sprite->y > (double)INT32_MAX) return;
    if (sprite->named_animation_active) {
        const NightSpriteAnimation* animation =
            &sprite->animations[sprite->active_animation_index];
        const NightSpritePose* pose = &animation->poses[sprite->current_animation_frame];
        for (size_t i = 0; i < pose->part_count; ++i) {
            const NightSpritePart* part = &pose->parts[i];
            const NightSpriteFrame* frame = &sprite->atlas_frames[part->frame_index];
            float transform[6];
            transform[0] = sprite->scale_x * part->transform[0];
            transform[1] = sprite->scale_y * part->transform[1];
            transform[2] = sprite->scale_x * part->transform[2];
            transform[3] = sprite->scale_y * part->transform[3];
            transform[4] = sprite->scale_x * part->transform[4] + sprite->x;
            transform[5] = sprite->scale_y * part->transform[5] + sprite->y;
            night_fb_blit_rgba_region_transform(sprite->pixels, sprite->width,
                sprite->height, frame->x, frame->y, frame->width, frame->height,
                transform);
        }
        return;
    }
    if (sprite->animation_frame_count) {
        const NightSpriteFrame* frame = &sprite->atlas_frames[
            sprite->animation_frames[sprite->current_animation_frame]];
        if (sprite->scale_x != 1.0f || sprite->scale_y != 1.0f) {
            const float transform[6] = {
                sprite->scale_x, 0.0f, 0.0f, sprite->scale_y,
                sprite->x - (float)frame->frame_x * sprite->scale_x,
                sprite->y - (float)frame->frame_y * sprite->scale_y
            };
            night_fb_blit_rgba_region_transform(sprite->pixels, sprite->width,
                sprite->height, frame->x, frame->y, frame->width, frame->height,
                transform);
            return;
        }
        int64_t draw_x = (int64_t)sprite->x - frame->frame_x;
        int64_t draw_y = (int64_t)sprite->y - frame->frame_y;
        if (draw_x < INT32_MIN || draw_x > INT32_MAX ||
            draw_y < INT32_MIN || draw_y > INT32_MAX) return;
        night_fb_blit_rgba_region(sprite->pixels, sprite->width, sprite->height,
            frame->x, frame->y, frame->width, frame->height,
            (int32_t)draw_x, (int32_t)draw_y);
        return;
    }
    if (sprite->scale_x != 1.0f || sprite->scale_y != 1.0f) {
        const float transform[6] = {
            sprite->scale_x, 0.0f, 0.0f, sprite->scale_y, sprite->x, sprite->y
        };
        night_fb_blit_rgba_region_transform(sprite->pixels, sprite->width,
            sprite->height, 0, 0, sprite->width, sprite->height, transform);
        return;
    }
    night_fb_blit_rgba(sprite->pixels, sprite->width, sprite->height,
                       (int32_t)sprite->x, (int32_t)sprite->y);
}
