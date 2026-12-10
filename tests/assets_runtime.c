#include "night_internal.h"
#include <stdio.h>
#include <string.h>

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
    if (argc != 2) return 1;
    FILE* file = fopen(argv[1], "wb");
    if (!file) return 2;
    static const uint8_t header[] = {
        'N', 'I', 'G', 'H', 'T', 'P', 'A', 'K', 1, 0, 0, 0, 2, 0, 0, 0
    };
    static const uint8_t first_entry[] = {
        4, 0, 4, 0, 0, 0, 0, 0, 0, 0, 't', 'e', 's', 't', 'd', 'a', 't', 'a'
    };
    static const uint8_t png_entry_header[] = {
        9, 0, 70, 0, 0, 0, 0, 0, 0, 0, 'p', 'i', 'x', 'e', 'l', '.', 'p', 'n', 'g'
    };
    bool wrote_archive =
        fwrite(header, 1, sizeof(header), file) == sizeof(header) &&
        fwrite(first_entry, 1, sizeof(first_entry), file) == sizeof(first_entry) &&
        fwrite(png_entry_header, 1, sizeof(png_entry_header), file) == sizeof(png_entry_header) &&
        fwrite(png, 1, sizeof(png), file) == sizeof(png);
    if (fclose(file) != 0 || !wrote_archive) return 3;

    bool opened = night_assets_open(argv[1]);
    const uint8_t* data = NULL;
    size_t size = 0;
    bool found_asset = night_asset_read("test", &data, &size);
    bool correct_asset = found_asset && size == 4 && memcmp(data, "data", 4) == 0;
    bool rejected_traversal = !night_asset_read("../test", &data, &size);
    NightSprite* sprite = night_sprite_create();
    bool decoded_png = sprite && night_sprite_load(sprite, "pixel.png", NIGHT_IMAGE_PNG);
    night_sprite_destroy(sprite);
    night_assets_close();
    remove(argv[1]);
    return opened && correct_asset && rejected_traversal && decoded_png ? 0 : 4;
}
