#include "night_internal.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

NIGHT_API NightModel* night_model_create(const NightVec3* triangle_vertices,
                                         size_t vertex_count) {
    if (!triangle_vertices || vertex_count < 3 || vertex_count % 3 != 0 ||
        vertex_count > SIZE_MAX / sizeof(*triangle_vertices)) {
        return NULL;
    }
    for (size_t i = 0; i < vertex_count; ++i) {
        NightVec3 vertex = triangle_vertices[i];
        if (!isfinite(vertex.x) || !isfinite(vertex.y) || !isfinite(vertex.z)) {
            return NULL;
        }
    }

    NightModel* model = (NightModel*)malloc(sizeof(*model));
    if (!model) return NULL;
    model->triangle_vertices = (NightVec3*)malloc(
        vertex_count * sizeof(*model->triangle_vertices));
    if (!model->triangle_vertices) {
        free(model);
        return NULL;
    }
    memcpy(model->triangle_vertices, triangle_vertices,
           vertex_count * sizeof(*model->triangle_vertices));
    model->vertex_count = vertex_count;
    return model;
}

typedef struct NightObjBuilder {
    NightVec3* positions;
    size_t position_count;
    size_t position_capacity;
    NightVec3* triangle_vertices;
    size_t triangle_vertex_count;
    size_t triangle_vertex_capacity;
} NightObjBuilder;

static char* skip_space(char* cursor) {
    while (*cursor && isspace((unsigned char)*cursor)) ++cursor;
    return cursor;
}

static bool reserve_vec3(NightVec3** values, size_t* capacity, size_t required) {
    if (required <= *capacity) return true;
    if (required > SIZE_MAX / sizeof(**values)) return false;
    size_t next = *capacity ? *capacity : 16;
    while (next < required) {
        if (next > SIZE_MAX / 2) {
            next = required;
            break;
        }
        next *= 2;
    }
    if (next > SIZE_MAX / sizeof(**values)) return false;
    NightVec3* resized = (NightVec3*)realloc(*values, next * sizeof(**values));
    if (!resized) return false;
    *values = resized;
    *capacity = next;
    return true;
}

static bool append_position(NightObjBuilder* builder, NightVec3 position) {
    if (builder->position_count == SIZE_MAX ||
        !reserve_vec3(&builder->positions, &builder->position_capacity,
                      builder->position_count + 1)) {
        return false;
    }
    builder->positions[builder->position_count++] = position;
    return true;
}

static bool append_triangle_vertex(NightObjBuilder* builder, NightVec3 vertex) {
    if (builder->triangle_vertex_count == SIZE_MAX ||
        !reserve_vec3(&builder->triangle_vertices, &builder->triangle_vertex_capacity,
                      builder->triangle_vertex_count + 1)) {
        return false;
    }
    builder->triangle_vertices[builder->triangle_vertex_count++] = vertex;
    return true;
}

static bool parse_float(char** cursor, float* value) {
    *cursor = skip_space(*cursor);
    if (!**cursor || **cursor == '#') return false;
    errno = 0;
    char* end = NULL;
    float parsed = strtof(*cursor, &end);
    if (end == *cursor || errno == ERANGE || !isfinite(parsed) ||
        (*end && !isspace((unsigned char)*end) && *end != '#')) {
        return false;
    }
    *value = parsed;
    *cursor = end;
    return true;
}

static bool parse_face_index(char* token, size_t position_count, size_t* index) {
    errno = 0;
    char* end = NULL;
    long parsed = strtol(token, &end, 10);
    if (end == token || errno == ERANGE ||
        (*end && *end != '/') || parsed == 0) {
        return false;
    }

    if (parsed > 0) {
        unsigned long one_based = (unsigned long)parsed;
        if (one_based > position_count) return false;
        *index = (size_t)(one_based - 1);
        return true;
    }

    if (parsed == LONG_MIN) return false;
    unsigned long relative = (unsigned long)(-parsed);
    if (relative > position_count) return false;
    *index = position_count - (size_t)relative;
    return true;
}

static bool append_face(NightObjBuilder* builder, char* cursor) {
    NightVec3* face = NULL;
    size_t face_count = 0;
    size_t face_capacity = 0;
    bool valid = true;

    while (true) {
        cursor = skip_space(cursor);
        if (!*cursor || *cursor == '#') break;
        char* token_end = cursor;
        while (*token_end && !isspace((unsigned char)*token_end)) ++token_end;
        char saved = *token_end;
        *token_end = '\0';

        size_t position_index = 0;
        if (!parse_face_index(cursor, builder->position_count, &position_index) ||
            face_count == SIZE_MAX ||
            !reserve_vec3(&face, &face_capacity, face_count + 1)) {
            valid = false;
            *token_end = saved;
            break;
        }
        face[face_count++] = builder->positions[position_index];
        *token_end = saved;
        cursor = token_end;
    }

    if (face_count < 3) valid = false;
    for (size_t i = 1; valid && i + 1 < face_count; ++i) {
        valid = append_triangle_vertex(builder, face[0]) &&
                append_triangle_vertex(builder, face[i]) &&
                append_triangle_vertex(builder, face[i + 1]);
    }
    free(face);
    return valid;
}

static bool parse_obj(char* contents, NightObjBuilder* builder) {
    char* line = contents;
    while (*line) {
        char* next_line = strchr(line, '\n');
        if (next_line) *next_line = '\0';
        size_t line_length = strlen(line);
        if (line_length && line[line_length - 1] == '\r') {
            line[line_length - 1] = '\0';
        }

        char* cursor = skip_space(line);
        if (*cursor && *cursor != '#') {
            char* record = cursor;
            while (*cursor && !isspace((unsigned char)*cursor)) ++cursor;
            if (*cursor) *cursor++ = '\0';
            if (strcmp(record, "v") == 0) {
                NightVec3 position;
                if (!parse_float(&cursor, &position.x) ||
                    !parse_float(&cursor, &position.y) ||
                    !parse_float(&cursor, &position.z) ||
                    !append_position(builder, position)) {
                    return false;
                }
            } else if (strcmp(record, "f") == 0) {
                if (!append_face(builder, cursor)) return false;
            }
        }

        if (!next_line) break;
        line = next_line + 1;
    }
    return builder->triangle_vertex_count > 0;
}

NIGHT_API NightModel* night_model_load_obj(const char* asset_path) {
    const uint8_t* asset_data = NULL;
    size_t asset_size = 0;
    if (!night_asset_read(asset_path, &asset_data, &asset_size) ||
        asset_size == SIZE_MAX || memchr(asset_data, '\0', asset_size) != NULL) {
        return NULL;
    }

    char* contents = (char*)malloc(asset_size + 1);
    if (!contents) return NULL;
    memcpy(contents, asset_data, asset_size);
    contents[asset_size] = '\0';

    NightObjBuilder builder = {0};
    bool parsed = parse_obj(contents, &builder);
    free(contents);
    free(builder.positions);
    if (!parsed) {
        free(builder.triangle_vertices);
        return NULL;
    }

    NightModel* model = (NightModel*)malloc(sizeof(*model));
    if (!model) {
        free(builder.triangle_vertices);
        return NULL;
    }
    model->triangle_vertices = builder.triangle_vertices;
    model->vertex_count = builder.triangle_vertex_count;
    return model;
}

NIGHT_API void night_model_destroy(NightModel* model) {
    if (!model) return;
    free(model->triangle_vertices);
    free(model);
}
