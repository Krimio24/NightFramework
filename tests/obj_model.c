#include "night_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static bool write_u16(FILE* file, uint16_t value) {
    uint8_t bytes[] = {(uint8_t)value, (uint8_t)(value >> 8)};
    return fwrite(bytes, 1, sizeof(bytes), file) == sizeof(bytes);
}

static bool write_u32(FILE* file, uint32_t value) {
    uint8_t bytes[] = {
        (uint8_t)value, (uint8_t)(value >> 8),
        (uint8_t)(value >> 16), (uint8_t)(value >> 24)
    };
    return fwrite(bytes, 1, sizeof(bytes), file) == sizeof(bytes);
}

static bool write_u64(FILE* file, uint64_t value) {
    uint8_t bytes[8];
    for (size_t i = 0; i < sizeof(bytes); ++i) {
        bytes[i] = (uint8_t)(value >> (i * 8));
    }
    return fwrite(bytes, 1, sizeof(bytes), file) == sizeof(bytes);
}

static bool write_entry(FILE* file, const char* name, const char* contents) {
    size_t name_length = strlen(name);
    size_t contents_length = strlen(contents);
    return name_length <= UINT16_MAX &&
           write_u16(file, (uint16_t)name_length) &&
           write_u64(file, (uint64_t)contents_length) &&
           fwrite(name, 1, name_length, file) == name_length &&
           fwrite(contents, 1, contents_length, file) == contents_length;
}

static bool write_test_pack(const char* path) {
    static const char cube[] =
        "v -1 -1 0\n"
        "v 1 -1 0\n"
        "v 1 1 0\n"
        "v -1 1 0\n"
        "f -4 -3 -2 -1\n";
    static const char invalid[] =
        "v 0 0 0\n"
        "f 1 2\n";
    FILE* file = fopen(path, "wb");
    if (!file) return false;
    static const uint8_t header[8] = {'N', 'I', 'G', 'H', 'T', 'P', 'A', 'K'};
    bool ok = fwrite(header, 1, sizeof(header), file) == sizeof(header) &&
              write_u32(file, 1) &&
              write_u32(file, 2) &&
              write_entry(file, "cube.obj", cube) &&
              write_entry(file, "invalid.obj", invalid);
    if (fclose(file) != 0) ok = false;
    return ok;
}

int main(void) {
    NightVec3 vertices[] = {
        {-1.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}
    };
    NightModel* created = night_model_create(vertices, 3);
    if (!created || created->vertex_count != 3 ||
        created->triangle_vertices[1].x != 1.0f) {
        night_model_destroy(created);
        return 1;
    }
    vertices[1].x = 7.0f;
    if (created->triangle_vertices[1].x != 1.0f) {
        night_model_destroy(created);
        return 2;
    }
    night_model_destroy(created);
    vertices[1].x = 1.0f;
    vertices[2].y = NAN;
    if (night_model_create(vertices, 3) || night_model_create(vertices, 2) ||
        night_model_create(vertices, SIZE_MAX - 2)) {
        return 3;
    }
    vertices[2].y = 1.0f;

    const char* pack_path = "night_obj_model_test.pak";
    if (!write_test_pack(pack_path)) {
        remove(pack_path);
        return 4;
    }
    if (!night_assets_open(pack_path)) {
        remove(pack_path);
        return 5;
    }

    NightModel* model = night_model_load_obj("cube.obj");
    bool valid_model = model && model->vertex_count == 6;
    night_model_destroy(model);
    bool rejects_invalid_face = night_model_load_obj("invalid.obj") == NULL;
    bool rejects_missing_asset = night_model_load_obj("missing.obj") == NULL;

    night_assets_close();
    remove(pack_path);
    return valid_model && rejects_invalid_face && rejects_missing_asset ? 0 : 6;
}
