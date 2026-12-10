#include "night_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const uint8_t NIGHT_PAK_MAGIC[8] = {'N', 'I', 'G', 'H', 'T', 'P', 'A', 'K'};

static uint16_t read_u16_le(const uint8_t* data) {
    return (uint16_t)data[0] | (uint16_t)((uint16_t)data[1] << 8);
}

static uint32_t read_u32_le(const uint8_t* data) {
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static uint64_t read_u64_le(const uint8_t* data) {
    uint64_t value = 0;
    for (uint32_t i = 0; i < 8; ++i) {
        value |= (uint64_t)data[i] << (i * 8);
    }
    return value;
}

static bool valid_asset_path(const char* path) {
    if (!path || !path[0] || path[0] == '/' || path[0] == '\\') return false;
    if (strchr(path, ':')) return false;
    const char* segment = path;
    for (const char* p = path; ; ++p) {
        if (*p == '\\' || *p == '/' || *p == '\0') {
            size_t length = (size_t)(p - segment);
            if (length == 2 && segment[0] == '.' && segment[1] == '.') return false;
            if (length == 0 || (length == 1 && segment[0] == '.')) return false;
            if (*p == '\0') break;
            segment = p + 1;
        }
    }
    return true;
}

bool night_assets_open(const char* path) {
    if (!path || !path[0]) return false;
    FILE* file = fopen(path, "rb");
    if (!file) return false;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return false;
    }
    long file_size = ftell(file);
    if (file_size < 16 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return false;
    }

    uint8_t* archive = (uint8_t*)malloc((size_t)file_size);
    if (!archive) {
        fclose(file);
        return false;
    }
    size_t read_size = fread(archive, 1, (size_t)file_size, file);
    fclose(file);
    if (read_size != (size_t)file_size ||
        memcmp(archive, NIGHT_PAK_MAGIC, sizeof(NIGHT_PAK_MAGIC)) != 0 ||
        read_u32_le(archive + 8) != 1) {
        free(archive);
        return false;
    }

    uint32_t count = read_u32_le(archive + 12);
    size_t offset = 16;
    for (uint32_t i = 0; i < count; ++i) {
        if (offset > read_size || read_size - offset < 10) {
            free(archive);
            return false;
        }
        uint16_t name_length = read_u16_le(archive + offset);
        uint64_t data_length = read_u64_le(archive + offset + 2);
        offset += 10;
        if (name_length == 0 || offset > read_size || read_size - offset < name_length) {
            free(archive);
            return false;
        }
        if (data_length > (uint64_t)(read_size - offset - name_length)) {
            free(archive);
            return false;
        }
        if (memchr(archive + offset, '\0', name_length) != NULL) {
            free(archive);
            return false;
        }
        offset += name_length + (size_t)data_length;
    }
    if (offset != read_size) {
        free(archive);
        return false;
    }

    free(g_night.asset_archive);
    g_night.asset_archive = archive;
    g_night.asset_archive_size = read_size;
    return true;
}

void night_assets_close(void) {
    free(g_night.asset_archive);
    g_night.asset_archive = NULL;
    g_night.asset_archive_size = 0;
}

NIGHT_API bool night_asset_read(const char* asset_path, const uint8_t** data, size_t* size) {
    if (!valid_asset_path(asset_path) || !data || !size ||
        !g_night.asset_archive || g_night.asset_archive_size < 16) {
        return false;
    }

    const uint8_t* archive = g_night.asset_archive;
    size_t archive_size = g_night.asset_archive_size;
    uint32_t count = read_u32_le(archive + 12);
    size_t offset = 16;
    size_t requested_length = strlen(asset_path);

    for (uint32_t i = 0; i < count; ++i) {
        uint16_t name_length = read_u16_le(archive + offset);
        uint64_t data_length = read_u64_le(archive + offset + 2);
        offset += 10;
        const uint8_t* name = archive + offset;
        const uint8_t* bytes = name + name_length;
        if (requested_length == name_length) {
            bool matches = true;
            for (size_t j = 0; j < requested_length; ++j) {
                char ch = asset_path[j] == '\\' ? '/' : asset_path[j];
                if ((uint8_t)ch != name[j]) {
                    matches = false;
                    break;
                }
            }
            if (matches) {
                *data = bytes;
                *size = (size_t)data_length;
                return true;
            }
        }
        offset = (size_t)(bytes - archive) + (size_t)data_length;
        if (offset > archive_size) return false;
    }
    return false;
}
