#include "night_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool write_entry(FILE* file, const char* name, const uint8_t* data, size_t size) {
    size_t name_length = strlen(name);
    if (!name_length || name_length > UINT16_MAX) return false;
    uint8_t header[10];
    header[0] = (uint8_t)name_length;
    header[1] = (uint8_t)(name_length >> 8);
    for (size_t i = 0; i < 8; ++i) header[2 + i] = (uint8_t)((uint64_t)size >> (i * 8));
    return fwrite(header, 1, sizeof(header), file) == sizeof(header) &&
           fwrite(name, 1, name_length, file) == name_length &&
           fwrite(data, 1, size, file) == size;
}

static bool write_file_entry(FILE* archive, const char* name, const char* path) {
    FILE* input = fopen(path, "rb");
    if (!input) return false;
    bool result = false;
    if (fseek(input, 0, SEEK_END) == 0) {
        long length = ftell(input);
        if (length > 0 && length <= 32 * 1024 * 1024 &&
            fseek(input, 0, SEEK_SET) == 0) {
            uint8_t* data = (uint8_t*)malloc((size_t)length);
            if (data) {
                result = fread(data, 1, (size_t)length, input) == (size_t)length &&
                         write_entry(archive, name, data, (size_t)length);
                free(data);
            }
        }
    }
    fclose(input);
    return result;
}

int main(int argc, char** argv) {
    static const unsigned char png[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a,
        0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
        0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
        0x08, 0x06, 0x00, 0x00, 0x00, 0x1f, 0x15, 0xc4,
        0x89, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x44, 0x41,
        0x54, 0x78, 0x9c, 0x63, 0x70, 0x68, 0x38, 0xf0,
        0x1f, 0x00, 0x05, 0x04, 0x02, 0x80, 0x3c, 0x9e,
        0x03, 0x80, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45,
        0x4e, 0x44, 0xae, 0x42, 0x60, 0x82
    };
    if (argc < 2 || argc > 4 ||
        (argc == 4 && strcmp(argv[3], "--require-cjk") != 0)) return 1;
    FILE* file = fopen(argv[1], "wb");
    if (!file) return 2;
    uint8_t header[] = {
        'N', 'I', 'G', 'H', 'T', 'P', 'A', 'K', 1, 0, 0, 0,
        (uint8_t)(argc >= 3 ? 11 : 10), 0, 0, 0
    };
    static const char atlas[] =
        "<TextureAtlas>"
        "<SubTexture name=\"logo bumpin0000\" x=\"0\" y=\"0\" width=\"1\" height=\"1\" "
        "frameX=\"-1\" frameY=\"-2\" frameWidth=\"2\" frameHeight=\"3\"/>"
        "<SubTexture name=\"logo bumpin0001\" x=\"0\" y=\"0\" width=\"1\" height=\"1\"/>"
        "</TextureAtlas>";
    static const char texture_atlas[] =
        "{\"ATLAS\":{\"SPRITES\":[{\"SPRITE\":{\"name\":\"0\",\"x\":0,\"y\":0,"
        "\"w\":1,\"h\":1,\"rotated\":false}}]}}";
    static const char animation[] =
        "{\"MD\":{\"FRT\":24},\"AN\":{\"TL\":{\"L\":[{\"FR\":["
        "{\"N\":\"Idle\",\"I\":0,\"DU\":2,\"E\":[{\"SI\":{\"SN\":\"Body\","
        "\"FF\":0,\"LP\":\"LP\",\"MX\":[1,0,0,1,0,0]}}]}]}]}},"
        "\"SD\":{\"S\":[{\"SN\":\"Body\",\"TL\":{\"L\":[{\"FR\":["
        "{\"I\":0,\"DU\":1,\"E\":[{\"ASI\":{\"N\":\"0\","
        "\"MX\":[1,0,0,1,0,0]}}]},"
        "{\"I\":1,\"DU\":1,\"E\":[{\"ASI\":{\"N\":\"0\","
        "\"MX\":[1,0,0,1,1,0]}}]}]}]}}]}}";
    static const char haptics[] =
        "{\"version\":1,\"name\":\"rumble\",\"bpm\":120,\"beatsPerBar\":4,"
        "\"events\":[{\"atMs\":0,\"durationMs\":100,\"left\":0.8,\"right\":0.2},"
        "{\"atMs\":50,\"durationMs\":150,\"left\":0,\"right\":0.75}]}";
    static const char invalid_haptics[] =
        "{\"version\":1,\"events\":["
        "{\"atMs\":150,\"durationMs\":100,\"left\":0.8,\"right\":0.2},"
        "{\"atMs\":100,\"durationMs\":100,\"left\":0.2,\"right\":0.8}]}";
    static const uint8_t invalid_font[12] = {'b', 'a', 'd', ' ', 'f', 'o', 'n', 't'};
    static const uint8_t test_wav[52] = {
        'R', 'I', 'F', 'F', 44, 0, 0, 0, 'W', 'A', 'V', 'E',
        'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
        0x40, 0x1f, 0, 0, 0x40, 0x1f, 0, 0, 1, 0, 8, 0,
        'd', 'a', 't', 'a', 8, 0, 0, 0, 128, 128, 128, 128,
        128, 128, 128, 128
    };
    bool wrote_archive =
        fwrite(header, 1, sizeof(header), file) == sizeof(header) &&
        write_entry(file, "test", (const uint8_t*)"data", 4) &&
        write_entry(file, "pixel.png", png, sizeof(png)) &&
        write_entry(file, "logo-bumpin.xml", (const uint8_t*)atlas, sizeof(atlas) - 1) &&
        write_entry(file, "simple-atlas.json", (const uint8_t*)texture_atlas,
                    sizeof(texture_atlas) - 1) &&
        write_entry(file, "simple-animation.json", (const uint8_t*)animation,
                    sizeof(animation) - 1) &&
        write_entry(file, "rumble.haptics", (const uint8_t*)haptics,
                    sizeof(haptics) - 1) &&
        write_entry(file, "overlap.haptics", (const uint8_t*)invalid_haptics,
                    sizeof(invalid_haptics) - 1) &&
        write_entry(file, "editor-chart.json", (const uint8_t*)haptics,
                    sizeof(haptics) - 1) &&
        write_entry(file, "invalid.ttf", invalid_font, sizeof(invalid_font)) &&
        write_entry(file, "test.wav", test_wav, sizeof(test_wav)) &&
        (argc < 3 || write_file_entry(file, "test-font.ttf", argv[2]));
    if (fclose(file) != 0 || !wrote_archive) return 3;

    bool opened = night_assets_open(argv[1]);
    const uint8_t* data = NULL;
    size_t size = 0;
    bool found_asset = night_asset_read("test", &data, &size);
    bool correct_asset = found_asset && size == 4 && memcmp(data, "data", 4) == 0;
    bool rejected_traversal = !night_asset_read("../test", &data, &size);
    NightFont* invalid_font_handle = night_font_load("invalid.ttf", 24);
    NightFont* missing_font_handle = night_font_load("missing.ttf", 24);
    bool rejects_invalid_fonts = !invalid_font_handle && !missing_font_handle &&
                                 !night_font_load("invalid.ttf", 0);
    double test_wav_duration = night_audio_wav_duration("test.wav");
    bool reads_wav_duration = test_wav_duration > 0.0009 &&
                              test_wav_duration < 0.0011 &&
                              night_audio_wav_duration("invalid.ttf") == 0.0;
    night_font_destroy(invalid_font_handle);
    night_font_destroy(missing_font_handle);
    NightSprite* sprite = night_sprite_create();
    bool decoded_png = sprite && night_sprite_load(sprite, "pixel.png", NIGHT_IMAGE_PNG);
    bool loaded_atlas = sprite && night_sprite_load_sparrow(
        sprite, "pixel.png", "logo-bumpin.xml", "logo bumpin", 10.0f, true);
    bool atlas_frames = loaded_atlas && night_sprite_frame_count(sprite) == 2 &&
                        night_sprite_frame_index(sprite) == 0;
    night_sprite_update(sprite, 0.1f);
    bool animated = sprite && night_sprite_frame_index(sprite) == 1;
    night_sprite_update(sprite, 0.1f);
    bool looped = sprite && night_sprite_frame_index(sprite) == 0;
    bool loaded_animate = sprite && night_sprite_load_animate_atlas(
        sprite, "pixel.png", "simple-atlas.json", "simple-animation.json", "Idle", true);
    bool animate_shape = loaded_animate && night_sprite_frame_count(sprite) == 2 &&
                         night_sprite_frame_index(sprite) == 0;
    bool transformed_draw = false;
    if (loaded_animate && night_fb_resize(4, 4)) {
        memset(g_night.framebuffer, 0, 16 * sizeof(uint32_t));
        night_sprite_draw(sprite);
        bool first_pixel = g_night.framebuffer[0] != 0;
        night_sprite_update(sprite, 0.042f);
        memset(g_night.framebuffer, 0, 16 * sizeof(uint32_t));
        night_sprite_draw(sprite);
        transformed_draw = first_pixel && g_night.framebuffer[1] != 0;
    }
    static const uint8_t replacement_pixels[] = {
        255, 0, 0, 255, 0, 255, 0, 255
    };
    bool set_pixels = sprite && night_sprite_set_pixels(sprite, replacement_pixels, 2, 1) &&
                      night_sprite_frame_count(sprite) == 0;
    bool reject_invalid_pixels = sprite &&
        !night_sprite_set_pixels(sprite, replacement_pixels, 0, 1) &&
        !night_sprite_set_pixels(sprite, NULL, 1, 1);
    bool pixels_drawn = false;
    if (set_pixels && night_fb_resize(2, 1)) {
        memset(g_night.framebuffer, 0, 2 * sizeof(uint32_t));
        night_sprite_draw(sprite);
        pixels_drawn = g_night.framebuffer[0] == 0xFF0000FFu &&
                       g_night.framebuffer[1] == 0xFF00FF00u;
    }
    bool font_rendered = argc < 3;
    NightFont* test_font = argc >= 3 ? night_font_load("test-font.ttf", 28) : NULL;
    if (argc >= 3 && test_font && night_fb_resize(256, 64)) {
        memset(g_night.framebuffer, 0,
               (size_t)g_night.fb_width * (size_t)g_night.fb_height * sizeof(uint32_t));
        float short_text = night_font_measure(test_font, "A", 1.0f);
        float multiline_text = night_font_measure(test_font, "A\nYARARA", 1.0f);
        float malformed_utf8 = night_font_measure(test_font, "\xC3", 1.0f);
        night_font_draw(test_font, 8.0f, 4.0f, "\xC3\x81rbol", 1.0f,
                        night_rgba(255, 255, 255, 255));
        bool pixels_drawn_by_font = false;
        size_t framebuffer_size =
            (size_t)g_night.fb_width * (size_t)g_night.fb_height;
        for (size_t i = 0; i < framebuffer_size; ++i) {
            if (g_night.framebuffer[i] != 0) {
                pixels_drawn_by_font = true;
                break;
            }
        }
        font_rendered = short_text > 0.0f && multiline_text > short_text &&
                        malformed_utf8 > 0.0f &&
                        pixels_drawn_by_font;
    }
    if (argc == 4 && test_font && font_rendered &&
        night_fb_resize(512, 96)) {
        size_t framebuffer_size =
            (size_t)g_night.fb_width * (size_t)g_night.fb_height;
        uint32_t* japanese_pixels =
            (uint32_t*)malloc(framebuffer_size * sizeof(uint32_t));
        if (japanese_pixels) {
            memset(g_night.framebuffer, 0,
                   framebuffer_size * sizeof(uint32_t));
            night_font_draw(test_font, 8.0f, 8.0f, "重音テト", 1.0f,
                            night_rgba(255, 255, 255, 255));
            memcpy(japanese_pixels, g_night.framebuffer,
                   framebuffer_size * sizeof(uint32_t));
            memset(g_night.framebuffer, 0,
                   framebuffer_size * sizeof(uint32_t));
            night_font_draw(test_font, 8.0f, 8.0f, "????", 1.0f,
                            night_rgba(255, 255, 255, 255));
            bool cjk_glyphs_rendered =
                memcmp(japanese_pixels, g_night.framebuffer,
                       framebuffer_size * sizeof(uint32_t)) != 0;
            font_rendered = font_rendered && cjk_glyphs_rendered;
            free(japanese_pixels);
        } else {
            font_rendered = false;
        }
    }
    night_font_destroy(test_font);
    night_sprite_destroy(sprite);
    free(g_night.framebuffer);
    free(g_night.overlay_framebuffer);
    free(g_night.antialias_buffer);
    free(g_night.depthbuffer);
    g_night.framebuffer = NULL;
    g_night.overlay_framebuffer = NULL;
    g_night.antialias_buffer = NULL;
    g_night.depthbuffer = NULL;
    g_night.fb_width = 0;
    g_night.fb_height = 0;
    NightMemory* memory = night_memory_create();
    bool memory_initialized = memory &&
        night_memory_status(memory) == NIGHT_MEMORY_EMPTY &&
        night_memory_get_limit() == NIGHT_MEMORY_DEFAULT_LIMIT_BYTES;
    night_memory_destroy(memory);
    NightHaptics* haptics_pattern = night_haptics_create();
    bool haptics_loaded = haptics_pattern &&
        night_haptics_load(haptics_pattern, "rumble.haptics") &&
        night_haptics_pulse_count(haptics_pattern) == 2 &&
        night_haptics_duration(haptics_pattern) > 0.199 &&
        night_haptics_duration(haptics_pattern) < 0.201;
    bool accepts_editor_json = haptics_loaded &&
        night_haptics_load(haptics_pattern, "editor-chart.json") &&
        night_haptics_pulse_count(haptics_pattern) == 2;
    double event_start = -1.0;
    double event_duration = 0.0;
    float event_left = 0.0f;
    float event_right = 0.0f;
    bool reads_haptics_event = accepts_editor_json &&
        night_haptics_get_event(haptics_pattern, 0, &event_start,
                                &event_duration, &event_left, &event_right) &&
        event_start == 0.0 && event_duration > 0.099 && event_duration < 0.101 &&
        event_left > 0.799f && event_left < 0.801f &&
        event_right > 0.199f && event_right < 0.201f &&
        !night_haptics_get_event(haptics_pattern, 2, &event_start,
                                 &event_duration, &event_left, &event_right);
    bool haptics_can_start_and_stop = accepts_editor_json &&
        night_haptics_play(haptics_pattern, -1) &&
        night_haptics_is_playing(haptics_pattern);
    night_haptics_stop(haptics_pattern);
    haptics_can_start_and_stop = haptics_can_start_and_stop &&
        !night_haptics_is_playing(haptics_pattern);
    bool rejects_unsorted_haptics = haptics_pattern &&
        !night_haptics_load(haptics_pattern, "overlap.haptics") &&
        strstr(night_haptics_error(haptics_pattern), "ordered by start time") != NULL;
    night_haptics_destroy(haptics_pattern);
    night_assets_close();
    remove(argv[1]);
    return opened && correct_asset && rejected_traversal && rejects_invalid_fonts &&
           reads_wav_duration &&
           (argc < 3 || font_rendered) && decoded_png && atlas_frames &&
           animated && looped && animate_shape && transformed_draw && set_pixels &&
           reject_invalid_pixels && pixels_drawn && memory_initialized &&
           haptics_loaded && accepts_editor_json && reads_haptics_event &&
           haptics_can_start_and_stop &&
           rejects_unsorted_haptics
        ? 0 : 4;
}
