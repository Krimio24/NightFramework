#include "night_internal.h"
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define NIGHT_FONT_FIRST_CODEPOINT 32
#define NIGHT_FONT_GLYPH_COUNT 224
#define NIGHT_FONT_MAX_HEIGHT 128
#define NIGHT_FONT_MAX_ASSET_SIZE (32u * 1024u * 1024u)
#define NIGHT_FONT_MAX_DRAW_SCALE 32.0f
#define NIGHT_FONT_MAX_CACHED_GLYPHS 1024

typedef struct NightFontGlyph {
    uint32_t codepoint;
    unsigned char* bitmap;
    int width;
    int height;
    int x_offset;
    int y_offset;
    float advance;
} NightFontGlyph;

struct NightFont {
    uint8_t* font_data;
    stbtt_fontinfo info;
    NightFontGlyph glyphs[NIGHT_FONT_GLYPH_COUNT];
    float raster_scale;
    float ascent;
    float line_height;
    NightFontGlyph* extended_glyphs;
    size_t extended_glyph_count;
    size_t extended_glyph_capacity;
};

static bool night_font_initialize_glyph(NightFont* font, uint32_t codepoint,
                                        NightFontGlyph* glyph) {
    int advance = 0;
    int left_side_bearing = 0;
    memset(glyph, 0, sizeof(*glyph));
    glyph->codepoint = codepoint;
    stbtt_GetCodepointHMetrics(
        &font->info, (int)codepoint, &advance, &left_side_bearing);
    (void)left_side_bearing;
    glyph->advance = (float)advance * font->raster_scale;
    glyph->bitmap = stbtt_GetCodepointBitmap(
        &font->info, font->raster_scale, font->raster_scale, (int)codepoint,
        &glyph->width, &glyph->height, &glyph->x_offset, &glyph->y_offset);
    return glyph->bitmap || glyph->width == 0 || glyph->height == 0;
}

static bool supported_font_signature(const uint8_t* data, size_t size) {
    static const uint8_t true_type_signature[] = {0x00, 0x01, 0x00, 0x00};
    static const uint8_t legacy_signature[] = {'t', 'r', 'u', 'e'};
    return data && size >= 12 &&
        (memcmp(data, true_type_signature, sizeof(true_type_signature)) == 0 ||
         memcmp(data, legacy_signature, sizeof(legacy_signature)) == 0);
}

static void night_font_release(NightFont* font) {
    if (!font) return;
    for (size_t i = 0; i < NIGHT_FONT_GLYPH_COUNT; ++i) {
        if (font->glyphs[i].bitmap) {
            stbtt_FreeBitmap(font->glyphs[i].bitmap, font->info.userdata);
        }
    }
    for (size_t i = 0; i < font->extended_glyph_count; ++i) {
        if (font->extended_glyphs[i].bitmap) {
            stbtt_FreeBitmap(
                font->extended_glyphs[i].bitmap, font->info.userdata);
        }
    }
    free(font->extended_glyphs);
    free(font->font_data);
    free(font);
}

NIGHT_API NightFont* night_font_load(const char* asset_path, int32_t pixel_height) {
    const uint8_t* asset_data = NULL;
    size_t asset_size = 0;
    if (!asset_path || pixel_height < 1 || pixel_height > NIGHT_FONT_MAX_HEIGHT ||
        !night_asset_read(asset_path, &asset_data, &asset_size) ||
        asset_size > NIGHT_FONT_MAX_ASSET_SIZE ||
        !supported_font_signature(asset_data, asset_size)) {
        return NULL;
    }

    NightFont* font = (NightFont*)calloc(1, sizeof(*font));
    if (!font) return NULL;
    font->font_data = (uint8_t*)malloc(asset_size);
    if (!font->font_data) {
        night_font_release(font);
        return NULL;
    }
    memcpy(font->font_data, asset_data, asset_size);

    int offset = stbtt_GetFontOffsetForIndex(font->font_data, 0);
    if (offset < 0 || !stbtt_InitFont(&font->info, font->font_data, offset)) {
        night_font_release(font);
        return NULL;
    }

    font->raster_scale = stbtt_ScaleForPixelHeight(&font->info, (float)pixel_height);
    int ascent = 0;
    int descent = 0;
    int line_gap = 0;
    stbtt_GetFontVMetrics(&font->info, &ascent, &descent, &line_gap);
    font->ascent = (float)ascent * font->raster_scale;
    font->line_height =
        (float)(ascent - descent + line_gap) * font->raster_scale;
    if (!isfinite(font->raster_scale) || font->raster_scale <= 0.0f ||
        !isfinite(font->line_height) || font->line_height <= 0.0f) {
        night_font_release(font);
        return NULL;
    }

    for (int codepoint = NIGHT_FONT_FIRST_CODEPOINT;
         codepoint < NIGHT_FONT_FIRST_CODEPOINT + NIGHT_FONT_GLYPH_COUNT;
         ++codepoint) {
        NightFontGlyph* glyph =
            &font->glyphs[codepoint - NIGHT_FONT_FIRST_CODEPOINT];
        if (!night_font_initialize_glyph(font, (uint32_t)codepoint, glyph)) {
            night_font_release(font);
            return NULL;
        }
    }
    return font;
}

NIGHT_API void night_font_destroy(NightFont* font) {
    night_font_release(font);
}

static uint32_t night_font_next_codepoint(const char** cursor) {
    const unsigned char* p = (const unsigned char*)*cursor;
    uint32_t codepoint;
    size_t length;
    if (p[0] < 0x80) {
        codepoint = p[0];
        length = 1;
    } else if (p[0] >= 0xC2 && p[0] <= 0xDF && (p[1] & 0xC0) == 0x80) {
        codepoint = ((uint32_t)(p[0] & 0x1F) << 6) | (p[1] & 0x3F);
        length = 2;
    } else if (p[0] >= 0xE0 && p[0] <= 0xEF && p[1] != 0 && p[2] != 0 &&
               (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 &&
               !(p[0] == 0xE0 && p[1] < 0xA0) &&
               !(p[0] == 0xED && p[1] >= 0xA0)) {
        codepoint = ((uint32_t)(p[0] & 0x0F) << 12) |
                    ((uint32_t)(p[1] & 0x3F) << 6) | (p[2] & 0x3F);
        length = 3;
    } else if (p[0] >= 0xF0 && p[0] <= 0xF4 &&
               p[1] != 0 && p[2] != 0 && p[3] != 0 &&
               (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 &&
               (p[3] & 0xC0) == 0x80 &&
               !(p[0] == 0xF0 && p[1] < 0x90) &&
               !(p[0] == 0xF4 && p[1] >= 0x90)) {
        codepoint = ((uint32_t)(p[0] & 0x07) << 18) |
                    ((uint32_t)(p[1] & 0x3F) << 12) |
                    ((uint32_t)(p[2] & 0x3F) << 6) | (p[3] & 0x3F);
        length = 4;
    } else {
        *cursor += 1;
        return '?';
    }
    *cursor += length;
    return codepoint;
}

static const NightFontGlyph* night_font_get_glyph(
    const NightFont* font, uint32_t* codepoint
) {
    if (*codepoint >= NIGHT_FONT_FIRST_CODEPOINT &&
        *codepoint < NIGHT_FONT_FIRST_CODEPOINT + NIGHT_FONT_GLYPH_COUNT) {
        return &font->glyphs[*codepoint - NIGHT_FONT_FIRST_CODEPOINT];
    }
    if (stbtt_FindGlyphIndex(&font->info, (int)*codepoint) == 0) {
        *codepoint = '?';
        return &font->glyphs[*codepoint - NIGHT_FONT_FIRST_CODEPOINT];
    }

    /* Glyph caching is a logically const rendering optimization. */
    NightFont* mutable_font = (NightFont*)font;
    for (size_t i = 0; i < mutable_font->extended_glyph_count; ++i) {
        if (mutable_font->extended_glyphs[i].codepoint == *codepoint) {
            return &mutable_font->extended_glyphs[i];
        }
    }
    if (mutable_font->extended_glyph_count >= NIGHT_FONT_MAX_CACHED_GLYPHS) {
        *codepoint = '?';
        return &font->glyphs[*codepoint - NIGHT_FONT_FIRST_CODEPOINT];
    }
    if (mutable_font->extended_glyph_count == mutable_font->extended_glyph_capacity) {
        size_t capacity = mutable_font->extended_glyph_capacity
            ? mutable_font->extended_glyph_capacity * 2 : 16;
        if (capacity > NIGHT_FONT_MAX_CACHED_GLYPHS) {
            capacity = NIGHT_FONT_MAX_CACHED_GLYPHS;
        }
        NightFontGlyph* glyphs = (NightFontGlyph*)realloc(
            mutable_font->extended_glyphs, capacity * sizeof(NightFontGlyph));
        if (!glyphs) {
            *codepoint = '?';
            return &font->glyphs[*codepoint - NIGHT_FONT_FIRST_CODEPOINT];
        }
        mutable_font->extended_glyphs = glyphs;
        mutable_font->extended_glyph_capacity = capacity;
    }

    NightFontGlyph* glyph = &mutable_font->extended_glyphs[
        mutable_font->extended_glyph_count];
    if (!night_font_initialize_glyph(mutable_font, *codepoint, glyph)) {
        if (glyph->bitmap) {
            stbtt_FreeBitmap(glyph->bitmap, mutable_font->info.userdata);
        }
        *codepoint = '?';
        return &font->glyphs[*codepoint - NIGHT_FONT_FIRST_CODEPOINT];
    }
    mutable_font->extended_glyph_count++;
    return glyph;
}

static bool valid_draw_scale(float scale) {
    return isfinite(scale) && scale > 0.0f && scale <= NIGHT_FONT_MAX_DRAW_SCALE;
}

NIGHT_API float night_font_measure(const NightFont* font, const char* text, float scale) {
    if (!font || !text || !valid_draw_scale(scale)) return 0.0f;
    float line_width = 0.0f;
    float max_width = 0.0f;
    int previous_codepoint = 0;
    for (const char* cursor = text; *cursor;) {
        uint32_t codepoint = night_font_next_codepoint(&cursor);
        if (codepoint == '\n') {
            if (line_width > max_width) max_width = line_width;
            line_width = 0.0f;
            previous_codepoint = 0;
            continue;
        }
        const NightFontGlyph* glyph = night_font_get_glyph(font, &codepoint);
        if (previous_codepoint) {
            line_width += (float)stbtt_GetCodepointKernAdvance(
                &font->info, previous_codepoint, (int)codepoint
            ) * font->raster_scale * scale;
        }
        line_width += glyph->advance * scale;
        previous_codepoint = (int)codepoint;
    }
    return line_width > max_width ? line_width : max_width;
}

NIGHT_API void night_font_draw(const NightFont* font, float x, float y,
                               const char* text, float scale, NightColor color) {
    if (!font || !text || color.a == 0 || !isfinite(x) || !isfinite(y) ||
        !valid_draw_scale(scale)) {
        return;
    }

    float cursor_x = x;
    float baseline = y + font->ascent * scale;
    int previous_codepoint = 0;
    for (const char* cursor = text; *cursor;) {
        uint32_t codepoint = night_font_next_codepoint(&cursor);
        if (codepoint == '\n') {
            cursor_x = x;
            baseline += font->line_height * scale;
            previous_codepoint = 0;
            continue;
        }

        const NightFontGlyph* glyph = night_font_get_glyph(font, &codepoint);
        if (previous_codepoint) {
            cursor_x += (float)stbtt_GetCodepointKernAdvance(
                &font->info, previous_codepoint, (int)codepoint
            ) * font->raster_scale * scale;
        }
        for (int row = 0; row < glyph->height; ++row) {
            for (int column = 0; column < glyph->width; ++column) {
                uint8_t coverage = glyph->bitmap[row * glyph->width + column];
                if (!coverage) continue;
                NightColor pixel = color;
                pixel.a = (uint8_t)(((unsigned int)color.a * coverage + 127u) / 255u);
                night_fb_fill_rect(
                    cursor_x + ((float)glyph->x_offset + (float)column) * scale,
                    baseline + ((float)glyph->y_offset + (float)row) * scale,
                    scale, scale, pixel
                );
            }
        }
        cursor_x += glyph->advance * scale;
        previous_codepoint = (int)codepoint;
    }
}
