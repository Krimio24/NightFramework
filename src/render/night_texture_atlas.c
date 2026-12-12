#include "night_internal.h"
#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NIGHT_JSON_MAX_BYTES (8u * 1024u * 1024u)
#define NIGHT_JSON_MAX_DEPTH 64
#define NIGHT_JSON_MAX_TOKENS 200000
#define NIGHT_ANIMATE_MAX_SYMBOLS 4096
#define NIGHT_ANIMATE_MAX_CLIPS 256
#define NIGHT_ANIMATE_MAX_FRAMES 4096
#define NIGHT_ANIMATE_MAX_PARTS_PER_POSE 4096
#define NIGHT_ANIMATE_MAX_TOTAL_PARTS 100000

typedef enum NightJsonType {
    NIGHT_JSON_OBJECT,
    NIGHT_JSON_ARRAY,
    NIGHT_JSON_STRING,
    NIGHT_JSON_PRIMITIVE
} NightJsonType;

typedef struct NightJsonToken {
    NightJsonType type;
    size_t start;
    size_t end;
    size_t next;
    size_t children;
} NightJsonToken;

typedef struct NightJsonDocument {
    char* text;
    size_t length;
    NightJsonToken* tokens;
    size_t token_count;
    size_t token_capacity;
} NightJsonDocument;

typedef struct NightJsonParser {
    NightJsonDocument* document;
    size_t cursor;
    size_t depth;
} NightJsonParser;

typedef struct NightAnimateSymbol {
    char name[128];
    size_t token;
} NightAnimateSymbol;

static void json_skip_space(NightJsonParser* parser) {
    while (parser->cursor < parser->document->length) {
        char ch = parser->document->text[parser->cursor];
        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') break;
        ++parser->cursor;
    }
}

static size_t json_add_token(NightJsonDocument* document, NightJsonType type,
                             size_t start, size_t end) {
    if (document->token_count >= NIGHT_JSON_MAX_TOKENS) return SIZE_MAX;
    if (document->token_count == document->token_capacity) {
        size_t capacity = document->token_capacity ? document->token_capacity * 2 : 256;
        if (capacity > NIGHT_JSON_MAX_TOKENS) capacity = NIGHT_JSON_MAX_TOKENS;
        NightJsonToken* tokens = (NightJsonToken*)realloc(
            document->tokens, capacity * sizeof(NightJsonToken));
        if (!tokens) return SIZE_MAX;
        document->tokens = tokens;
        document->token_capacity = capacity;
    }
    size_t index = document->token_count++;
    NightJsonToken* token = &document->tokens[index];
    token->type = type;
    token->start = start;
    token->end = end;
    token->next = index + 1;
    token->children = 0;
    return index;
}

static bool json_parse_string(NightJsonParser* parser, size_t* out_token) {
    ++parser->cursor;
    size_t start = parser->cursor;
    while (parser->cursor < parser->document->length) {
        unsigned char ch = (unsigned char)parser->document->text[parser->cursor++];
        if (ch == '"') {
            size_t token = json_add_token(
                parser->document, NIGHT_JSON_STRING, start, parser->cursor - 1);
            if (token == SIZE_MAX) return false;
            *out_token = token;
            return true;
        }
        if (ch < 0x20) return false;
        if (ch == '\\') {
            if (parser->cursor >= parser->document->length) return false;
            char escaped = parser->document->text[parser->cursor++];
            if (escaped == 'u') {
                if (parser->document->length - parser->cursor < 4) return false;
                for (int i = 0; i < 4; ++i) {
                    char hex = parser->document->text[parser->cursor++];
                    if (!((hex >= '0' && hex <= '9') || (hex >= 'a' && hex <= 'f') ||
                          (hex >= 'A' && hex <= 'F'))) return false;
                }
            } else if (escaped != '"' && escaped != '\\' && escaped != '/' &&
                       escaped != 'b' && escaped != 'f' && escaped != 'n' &&
                       escaped != 'r' && escaped != 't') {
                return false;
            }
        }
    }
    return false;
}

static bool json_parse_value(NightJsonParser* parser, size_t* out_token) {
    json_skip_space(parser);
    if (parser->cursor >= parser->document->length ||
        parser->depth >= NIGHT_JSON_MAX_DEPTH) return false;

    char ch = parser->document->text[parser->cursor];
    if (ch == '"') return json_parse_string(parser, out_token);
    if (ch == '{' || ch == '[') {
        NightJsonType type = ch == '{' ? NIGHT_JSON_OBJECT : NIGHT_JSON_ARRAY;
        char closing = ch == '{' ? '}' : ']';
        size_t token = json_add_token(
            parser->document, type, parser->cursor, parser->cursor + 1);
        if (token == SIZE_MAX) return false;
        ++parser->cursor;
        ++parser->depth;
        json_skip_space(parser);
        if (parser->cursor < parser->document->length &&
            parser->document->text[parser->cursor] == closing) {
            ++parser->cursor;
        } else {
            for (;;) {
                if (type == NIGHT_JSON_OBJECT) {
                    if (parser->cursor >= parser->document->length ||
                        parser->document->text[parser->cursor] != '"') return false;
                    size_t key_token;
                    if (!json_parse_string(parser, &key_token)) return false;
                    ++parser->document->tokens[token].children;
                    json_skip_space(parser);
                    if (parser->cursor >= parser->document->length ||
                        parser->document->text[parser->cursor++] != ':') return false;
                }
                size_t child_token;
                if (!json_parse_value(parser, &child_token)) return false;
                ++parser->document->tokens[token].children;
                json_skip_space(parser);
                if (parser->cursor >= parser->document->length) return false;
                char separator = parser->document->text[parser->cursor++];
                if (separator == closing) break;
                if (separator != ',') return false;
                json_skip_space(parser);
            }
        }
        --parser->depth;
        parser->document->tokens[token].end = parser->cursor;
        parser->document->tokens[token].next = parser->document->token_count;
        *out_token = token;
        return true;
    }

    size_t start = parser->cursor;
    while (parser->cursor < parser->document->length) {
        ch = parser->document->text[parser->cursor];
        if (ch == ',' || ch == ']' || ch == '}' ||
            ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') break;
        ++parser->cursor;
    }
    if (parser->cursor == start) return false;
    size_t token = json_add_token(
        parser->document, NIGHT_JSON_PRIMITIVE, start, parser->cursor);
    if (token == SIZE_MAX) return false;
    parser->document->tokens[token].next = parser->document->token_count;
    *out_token = token;
    return true;
}

static bool json_document_open(const char* asset_path, NightJsonDocument* document) {
    memset(document, 0, sizeof(*document));
    const uint8_t* bytes = NULL;
    size_t size = 0;
    if (!night_asset_read(asset_path, &bytes, &size) ||
        !size || size > NIGHT_JSON_MAX_BYTES || size == SIZE_MAX) return false;
    document->text = (char*)malloc(size + 1);
    if (!document->text) return false;
    memcpy(document->text, bytes, size);
    document->text[size] = '\0';
    document->length = size;

    NightJsonParser parser = {document, 0, 0};
    size_t root;
    if (!json_parse_value(&parser, &root)) return false;
    json_skip_space(&parser);
    if (root != 0 || parser.cursor != size) return false;
    return true;
}

static void json_document_close(NightJsonDocument* document) {
    free(document->tokens);
    free(document->text);
    memset(document, 0, sizeof(*document));
}

static bool json_string_copy(const NightJsonDocument* document, size_t token_index,
                             char* output, size_t capacity) {
    if (token_index >= document->token_count || !capacity ||
        document->tokens[token_index].type != NIGHT_JSON_STRING) return false;
    const NightJsonToken* token = &document->tokens[token_index];
    size_t out_length = 0;
    for (size_t i = token->start; i < token->end; ++i) {
        unsigned char ch = (unsigned char)document->text[i];
        if (ch == '\\') {
            if (++i >= token->end) return false;
            switch (document->text[i]) {
                case '"': ch = '"'; break;
                case '\\': ch = '\\'; break;
                case '/': ch = '/'; break;
                case 'b': ch = '\b'; break;
                case 'f': ch = '\f'; break;
                case 'n': ch = '\n'; break;
                case 'r': ch = '\r'; break;
                case 't': ch = '\t'; break;
                case 'u':
                    if (token->end - i < 5) return false;
                    if (document->text[i + 1] != '0' || document->text[i + 2] != '0') {
                        return false;
                    }
                    {
                        char first = document->text[i + 3];
                        char second = document->text[i + 4];
                        unsigned int high =
                            first >= '0' && first <= '9' ? (unsigned int)(first - '0') :
                            first >= 'a' && first <= 'f' ? (unsigned int)(first - 'a' + 10) :
                            first >= 'A' && first <= 'F' ? (unsigned int)(first - 'A' + 10) : 16;
                        unsigned int low =
                            second >= '0' && second <= '9' ? (unsigned int)(second - '0') :
                            second >= 'a' && second <= 'f' ? (unsigned int)(second - 'a' + 10) :
                            second >= 'A' && second <= 'F' ? (unsigned int)(second - 'A' + 10) : 16;
                        if (high > 15 || low > 15) return false;
                        ch = (unsigned char)((high << 4) | low);
                    }
                    i += 4;
                    break;
                default: return false;
            }
        }
        if (out_length + 1 >= capacity) return false;
        output[out_length++] = (char)ch;
    }
    output[out_length] = '\0';
    return true;
}

static bool json_token_equals(const NightJsonDocument* document, size_t token,
                              const char* text) {
    char value[256];
    return json_string_copy(document, token, value, sizeof(value)) &&
           strcmp(value, text) == 0;
}

static size_t json_object_get(const NightJsonDocument* document, size_t object,
                              const char* key) {
    if (object >= document->token_count ||
        document->tokens[object].type != NIGHT_JSON_OBJECT) return SIZE_MAX;
    size_t cursor = object + 1;
    size_t end = document->tokens[object].next;
    while (cursor < end) {
        size_t key_token = cursor;
        size_t value_token = key_token + 1;
        if (value_token >= end) return SIZE_MAX;
        if (json_token_equals(document, key_token, key)) return value_token;
        cursor = document->tokens[value_token].next;
    }
    return SIZE_MAX;
}

static size_t json_array_count(const NightJsonDocument* document, size_t array) {
    if (array >= document->token_count ||
        document->tokens[array].type != NIGHT_JSON_ARRAY) return 0;
    return document->tokens[array].children;
}

static size_t json_array_at(const NightJsonDocument* document, size_t array, size_t index) {
    if (array >= document->token_count ||
        document->tokens[array].type != NIGHT_JSON_ARRAY ||
        index >= document->tokens[array].children) return SIZE_MAX;
    size_t cursor = array + 1;
    while (index--) cursor = document->tokens[cursor].next;
    return cursor;
}

static bool json_integer(const NightJsonDocument* document, size_t token,
                         int32_t* out_value) {
    if (token >= document->token_count ||
        document->tokens[token].type != NIGHT_JSON_PRIMITIVE) return false;
    const NightJsonToken* value = &document->tokens[token];
    size_t length = value->end - value->start;
    if (!length || length >= 32) return false;
    char buffer[32];
    memcpy(buffer, document->text + value->start, length);
    buffer[length] = '\0';
    errno = 0;
    char* end = NULL;
    long parsed = strtol(buffer, &end, 10);
    if (errno || *end || parsed < INT32_MIN || parsed > INT32_MAX) return false;
    *out_value = (int32_t)parsed;
    return true;
}

static bool json_number(const NightJsonDocument* document, size_t token,
                        float* out_value) {
    if (token >= document->token_count ||
        document->tokens[token].type != NIGHT_JSON_PRIMITIVE) return false;
    const NightJsonToken* value = &document->tokens[token];
    size_t length = value->end - value->start;
    if (!length || length >= 64) return false;
    char buffer[64];
    memcpy(buffer, document->text + value->start, length);
    buffer[length] = '\0';
    errno = 0;
    char* end = NULL;
    double parsed = strtod(buffer, &end);
    if (errno || *end || !isfinite(parsed) || parsed < -FLT_MAX || parsed > FLT_MAX) {
        return false;
    }
    *out_value = (float)parsed;
    return isfinite(*out_value);
}

static bool json_boolean(const NightJsonDocument* document, size_t token,
                         bool* out_value) {
    if (token >= document->token_count ||
        document->tokens[token].type != NIGHT_JSON_PRIMITIVE) return false;
    const NightJsonToken* value = &document->tokens[token];
    size_t length = value->end - value->start;
    if (length == 4 && memcmp(document->text + value->start, "true", 4) == 0) {
        *out_value = true;
        return true;
    }
    if (length == 5 && memcmp(document->text + value->start, "false", 5) == 0) {
        *out_value = false;
        return true;
    }
    return false;
}

static bool json_get_integer(const NightJsonDocument* document, size_t object,
                             const char* key, int32_t* out_value) {
    size_t token = json_object_get(document, object, key);
    return token != SIZE_MAX && json_integer(document, token, out_value);
}

static bool json_get_string(const NightJsonDocument* document, size_t object,
                            const char* key, char* output, size_t capacity) {
    size_t token = json_object_get(document, object, key);
    return token != SIZE_MAX && json_string_copy(document, token, output, capacity);
}

void night_sprite_clear_animations(NightSprite* sprite) {
    if (!sprite) return;
    for (size_t i = 0; i < sprite->animation_count; ++i) {
        NightSpriteAnimation* animation = &sprite->animations[i];
        for (size_t frame = 0; frame < animation->pose_count; ++frame) {
            free(animation->poses[frame].parts);
        }
        free(animation->poses);
    }
    free(sprite->animations);
    sprite->animations = NULL;
    sprite->animation_count = 0;
    sprite->active_animation_index = 0;
    sprite->named_animation_active = false;
}

static bool sprite_store_animation(NightSprite* sprite, NightSpriteAnimation* animation) {
    for (size_t i = 0; i < sprite->animation_count; ++i) {
        if (strcmp(sprite->animations[i].name, animation->name) == 0) {
            NightSpriteAnimation* old = &sprite->animations[i];
            for (size_t frame = 0; frame < old->pose_count; ++frame) {
                free(old->poses[frame].parts);
            }
            free(old->poses);
            *old = *animation;
            if (sprite->named_animation_active && sprite->active_animation_index == i) {
                sprite->current_animation_frame = 0;
                sprite->animation_time = 0.0f;
            }
            memset(animation, 0, sizeof(*animation));
            return true;
        }
    }
    NightSpriteAnimation* grown = (NightSpriteAnimation*)realloc(
        sprite->animations, (sprite->animation_count + 1) * sizeof(NightSpriteAnimation));
    if (!grown) return false;
    sprite->animations = grown;
    sprite->animations[sprite->animation_count++] = *animation;
    memset(animation, 0, sizeof(*animation));
    return true;
}

NIGHT_API bool night_sprite_add_animation(NightSprite* sprite, const char* name,
                                          const size_t* frame_indices, size_t frame_count,
                                          float frames_per_second, bool loop) {
    if (!sprite || !sprite->atlas_frames || !name || !name[0] ||
        strlen(name) >= sizeof(((NightSpriteAnimation*)0)->name) ||
        !frame_indices || !frame_count || frame_count > NIGHT_ANIMATE_MAX_FRAMES ||
        !isfinite(frames_per_second) || frames_per_second <= 0.0f ||
        frames_per_second > 1000.0f) return false;

    NightSpriteAnimation animation = {0};
    memcpy(animation.name, name, strlen(name) + 1);
    animation.poses = (NightSpritePose*)calloc(frame_count, sizeof(NightSpritePose));
    if (!animation.poses) return false;
    animation.pose_count = frame_count;
    animation.frames_per_second = frames_per_second;
    animation.loop = loop;
    for (size_t i = 0; i < frame_count; ++i) {
        if (frame_indices[i] >= sprite->atlas_frame_count) {
            for (size_t frame = 0; frame < frame_count; ++frame) {
                free(animation.poses[frame].parts);
            }
            free(animation.poses);
            return false;
        }
        NightSpritePart* part = (NightSpritePart*)calloc(1, sizeof(NightSpritePart));
        if (!part) {
            for (size_t frame = 0; frame < frame_count; ++frame) {
                free(animation.poses[frame].parts);
            }
            free(animation.poses);
            return false;
        }
        part->frame_index = frame_indices[i];
        part->transform[0] = 1.0f;
        part->transform[3] = 1.0f;
        animation.poses[i].parts = part;
        animation.poses[i].part_count = 1;
        animation.poses[i].part_capacity = 1;
    }
    if (!sprite_store_animation(sprite, &animation)) {
        for (size_t frame = 0; frame < animation.pose_count; ++frame) {
            free(animation.poses[frame].parts);
        }
        free(animation.poses);
        return false;
    }
    return true;
}

NIGHT_API bool night_sprite_play_animation(NightSprite* sprite, const char* name, bool loop) {
    if (!sprite || !name || !name[0]) return false;
    for (size_t i = 0; i < sprite->animation_count; ++i) {
        if (strcmp(sprite->animations[i].name, name) == 0) {
            sprite->active_animation_index = i;
            sprite->named_animation_active = true;
            sprite->current_animation_frame = 0;
            sprite->animation_time = 0.0f;
            sprite->animation_frames_per_second =
                sprite->animations[i].frames_per_second;
            sprite->animation_loop = loop;
            return true;
        }
    }
    return false;
}

static bool parse_texture_atlas(NightSprite* sprite, const NightJsonDocument* document) {
    size_t root = 0;
    size_t atlas = json_object_get(document, root, "ATLAS");
    size_t sprites = json_object_get(document, atlas, "SPRITES");
    size_t count = json_array_count(document, sprites);
    if (!count || count > 4096) return false;
    NightSpriteFrame* frames = (NightSpriteFrame*)calloc(count, sizeof(NightSpriteFrame));
    if (!frames) return false;

    for (size_t i = 0; i < count; ++i) {
        size_t entry = json_array_at(document, sprites, i);
        size_t sprite_data = json_object_get(document, entry, "SPRITE");
        NightSpriteFrame* frame = &frames[i];
        bool rotated = false;
        size_t rotated_token = json_object_get(document, sprite_data, "rotated");
        if (!json_get_string(document, sprite_data, "name", frame->name, sizeof(frame->name)) ||
            !json_get_integer(document, sprite_data, "x", &frame->x) ||
            !json_get_integer(document, sprite_data, "y", &frame->y) ||
            !json_get_integer(document, sprite_data, "w", &frame->width) ||
            !json_get_integer(document, sprite_data, "h", &frame->height) ||
            frame->x < 0 || frame->y < 0 || frame->width <= 0 || frame->height <= 0 ||
            (int64_t)frame->x + frame->width > sprite->width ||
            (int64_t)frame->y + frame->height > sprite->height) {
            free(frames);
            return false;
        }
        if (rotated_token != SIZE_MAX &&
            (!json_boolean(document, rotated_token, &rotated) || rotated)) {
            free(frames);
            return false;
        }
    }
    free(sprite->atlas_frames);
    sprite->atlas_frames = frames;
    sprite->atlas_frame_count = count;
    return true;
}

NIGHT_API bool night_sprite_load_texture_atlas(NightSprite* sprite,
                                               const char* image_asset_path,
                                               const char* atlas_json_path) {
    if (!sprite || !image_asset_path || !atlas_json_path ||
        !night_sprite_load(sprite, image_asset_path, NIGHT_IMAGE_PNG)) return false;
    NightJsonDocument document;
    if (!json_document_open(atlas_json_path, &document)) {
        json_document_close(&document);
        return false;
    }
    bool loaded = parse_texture_atlas(sprite, &document);
    json_document_close(&document);
    return loaded;
}

static bool json_get_matrix(const NightJsonDocument* document, size_t object,
                            float matrix[6]) {
    for (size_t i = 0; i < 6; ++i) {
        matrix[i] = i == 0 || i == 3 ? 1.0f : 0.0f;
    }
    size_t array = json_object_get(document, object, "MX");
    if (array == SIZE_MAX) return true;
    if (json_array_count(document, array) != 6) return false;
    for (size_t i = 0; i < 6; ++i) {
        size_t token = json_array_at(document, array, i);
        if (!json_number(document, token, &matrix[i])) return false;
    }
    return true;
}

static void matrix_multiply(const float parent[6], const float child[6],
                            float result[6]) {
    result[0] = parent[0] * child[0] + parent[2] * child[1];
    result[1] = parent[1] * child[0] + parent[3] * child[1];
    result[2] = parent[0] * child[2] + parent[2] * child[3];
    result[3] = parent[1] * child[2] + parent[3] * child[3];
    result[4] = parent[0] * child[4] + parent[2] * child[5] + parent[4];
    result[5] = parent[1] * child[4] + parent[3] * child[5] + parent[5];
}

static size_t atlas_find_frame(const NightSprite* sprite, const char* name) {
    for (size_t i = 0; i < sprite->atlas_frame_count; ++i) {
        if (strcmp(sprite->atlas_frames[i].name, name) == 0) return i;
    }
    return SIZE_MAX;
}

static size_t animate_find_symbol(const NightAnimateSymbol* symbols,
                                  size_t symbol_count, const char* name) {
    for (size_t i = 0; i < symbol_count; ++i) {
        if (strcmp(symbols[i].name, name) == 0) return symbols[i].token;
    }
    return SIZE_MAX;
}

static bool pose_append(NightSpritePose* pose, size_t frame_index,
                        const float transform[6], size_t* total_parts) {
    if (pose->part_count >= NIGHT_ANIMATE_MAX_PARTS_PER_POSE ||
        *total_parts >= NIGHT_ANIMATE_MAX_TOTAL_PARTS) return false;
    if (pose->part_count == pose->part_capacity) {
        size_t capacity = pose->part_capacity ? pose->part_capacity * 2 : 8;
        if (capacity > NIGHT_ANIMATE_MAX_PARTS_PER_POSE) {
            capacity = NIGHT_ANIMATE_MAX_PARTS_PER_POSE;
        }
        NightSpritePart* parts = (NightSpritePart*)realloc(
            pose->parts, capacity * sizeof(NightSpritePart));
        if (!parts) return false;
        pose->parts = parts;
        pose->part_capacity = capacity;
    }
    NightSpritePart* part = &pose->parts[pose->part_count++];
    part->frame_index = frame_index;
    memcpy(part->transform, transform, sizeof(part->transform));
    ++*total_parts;
    return true;
}

static bool animate_render_symbol(NightSprite* sprite, const NightJsonDocument* document,
                                  const NightAnimateSymbol* symbols, size_t symbol_count,
                                  const char* symbol_name, int32_t symbol_frame,
                                  bool loop, const float parent[6], NightSpritePose* pose,
                                  size_t* total_parts, size_t recursion_depth);

static bool animate_render_element(NightSprite* sprite, const NightJsonDocument* document,
                                   const NightAnimateSymbol* symbols, size_t symbol_count,
                                   size_t element, int32_t elapsed, const float parent[6],
                                   NightSpritePose* pose, size_t* total_parts,
                                   size_t recursion_depth) {
    size_t atlas_instance = json_object_get(document, element, "ASI");
    if (atlas_instance != SIZE_MAX) {
        char name[128];
        float local[6], combined[6];
        if (!json_get_string(document, atlas_instance, "N", name, sizeof(name)) ||
            !json_get_matrix(document, atlas_instance, local)) return false;
        size_t frame_index = atlas_find_frame(sprite, name);
        if (frame_index == SIZE_MAX) return false;
        matrix_multiply(parent, local, combined);
        return pose_append(pose, frame_index, combined, total_parts);
    }

    size_t symbol_instance = json_object_get(document, element, "SI");
    if (symbol_instance == SIZE_MAX) return true;
    char name[128];
    float local[6], combined[6];
    if (!json_get_string(document, symbol_instance, "SN", name, sizeof(name)) ||
        !json_get_matrix(document, symbol_instance, local)) return false;
    size_t frame_offset = json_object_get(document, symbol_instance, "FF");
    int32_t first_frame = 0;
    if (frame_offset != SIZE_MAX &&
        (!json_integer(document, frame_offset, &first_frame) || first_frame < 0)) {
        return false;
    }
    size_t loop_token = json_object_get(document, symbol_instance, "LP");
    bool child_loops = loop_token != SIZE_MAX &&
                       json_token_equals(document, loop_token, "LP");
    matrix_multiply(parent, local, combined);
    if (elapsed > INT32_MAX - first_frame) return false;
    return animate_render_symbol(sprite, document, symbols, symbol_count, name,
        first_frame + elapsed, child_loops, combined, pose, total_parts,
        recursion_depth + 1);
}

static bool animate_frame_data(const NightJsonDocument* document, size_t frame,
                               int32_t* out_start, int32_t* out_duration) {
    return json_get_integer(document, frame, "I", out_start) &&
           json_get_integer(document, frame, "DU", out_duration) &&
           *out_start >= 0 && *out_duration > 0;
}

static size_t animate_active_frame(const NightJsonDocument* document, size_t frames,
                                   int32_t timeline_frame, int32_t* out_start) {
    size_t count = json_array_count(document, frames);
    for (size_t i = 0; i < count; ++i) {
        size_t keyframe = json_array_at(document, frames, i);
        int32_t start, duration;
        if (!animate_frame_data(document, keyframe, &start, &duration)) return SIZE_MAX;
        if (timeline_frame >= start &&
            (int64_t)timeline_frame < (int64_t)start + duration) {
            *out_start = start;
            return keyframe;
        }
    }
    return SIZE_MAX;
}

static bool animate_render_timeline(NightSprite* sprite, const NightJsonDocument* document,
                                   const NightAnimateSymbol* symbols, size_t symbol_count,
                                   size_t layers, int32_t timeline_frame,
                                   const float parent[6], NightSpritePose* pose,
                                   size_t* total_parts, size_t recursion_depth) {
    size_t layer_count = json_array_count(document, layers);
    while (layer_count) {
        size_t layer = json_array_at(document, layers, --layer_count);
        size_t frames = json_object_get(document, layer, "FR");
        int32_t keyframe_start = 0;
        size_t keyframe = animate_active_frame(document, frames, timeline_frame,
                                               &keyframe_start);
        if (keyframe == SIZE_MAX) continue;
        size_t elements = json_object_get(document, keyframe, "E");
        size_t element_count = json_array_count(document, elements);
        for (size_t i = 0; i < element_count; ++i) {
            size_t element = json_array_at(document, elements, i);
            if (!animate_render_element(sprite, document, symbols, symbol_count,
                    element, timeline_frame - keyframe_start, parent, pose,
                    total_parts, recursion_depth)) return false;
        }
    }
    return true;
}

static bool animate_render_symbol(NightSprite* sprite, const NightJsonDocument* document,
                                  const NightAnimateSymbol* symbols, size_t symbol_count,
                                  const char* symbol_name, int32_t symbol_frame,
                                  bool loop, const float parent[6], NightSpritePose* pose,
                                  size_t* total_parts, size_t recursion_depth) {
    if (recursion_depth > 24) return false;
    size_t symbol = animate_find_symbol(symbols, symbol_count, symbol_name);
    if (symbol == SIZE_MAX) return false;
    size_t timeline = json_object_get(document, symbol, "TL");
    size_t layers = json_object_get(document, timeline, "L");
    size_t layer_count = json_array_count(document, layers);
    int32_t duration = 0;
    for (size_t i = 0; i < layer_count; ++i) {
        size_t layer = json_array_at(document, layers, i);
        size_t frames = json_object_get(document, layer, "FR");
        size_t frame_count = json_array_count(document, frames);
        for (size_t j = 0; j < frame_count; ++j) {
            int32_t start, length;
            if (!animate_frame_data(document, json_array_at(document, frames, j),
                                    &start, &length)) return false;
            if ((int64_t)start + length > duration) duration = start + length;
        }
    }
    if (duration <= 0) return false;
    if (loop) {
        symbol_frame %= duration;
    } else if (symbol_frame >= duration) {
        symbol_frame = duration - 1;
    }
    return animate_render_timeline(sprite, document, symbols, symbol_count, layers,
        symbol_frame, parent, pose, total_parts, recursion_depth);
}

static bool animate_build_pose(NightSprite* sprite, const NightJsonDocument* document,
                               const NightAnimateSymbol* symbols, size_t symbol_count,
                               size_t layers, int32_t timeline_frame,
                               NightSpritePose* pose, size_t* total_parts) {
    const float identity[6] = {1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
    return animate_render_timeline(sprite, document, symbols, symbol_count, layers,
        timeline_frame, identity, pose, total_parts, 0);
}

static bool animate_register_clip(NightSprite* sprite, const NightJsonDocument* document,
                                  const NightAnimateSymbol* symbols, size_t symbol_count,
                                  size_t layers, const char* name, int32_t start,
                                  int32_t duration, float frames_per_second) {
    if (duration <= 0 || duration > NIGHT_ANIMATE_MAX_FRAMES ||
        (int64_t)start + duration > INT32_MAX) return false;
    NightSpriteAnimation animation = {0};
    if (strlen(name) >= sizeof(animation.name)) return false;
    memcpy(animation.name, name, strlen(name) + 1);
    animation.poses = (NightSpritePose*)calloc((size_t)duration, sizeof(NightSpritePose));
    if (!animation.poses) return false;
    animation.pose_count = (size_t)duration;
    animation.frames_per_second = frames_per_second;
    animation.loop = true;

    size_t total_parts = 0;
    for (int32_t frame = 0; frame < duration; ++frame) {
        if (!animate_build_pose(sprite, document, symbols, symbol_count, layers,
                start + frame, &animation.poses[frame], &total_parts)) {
            for (size_t i = 0; i < animation.pose_count; ++i) {
                free(animation.poses[i].parts);
            }
            free(animation.poses);
            return false;
        }
    }
    if (!sprite_store_animation(sprite, &animation)) {
        for (size_t i = 0; i < animation.pose_count; ++i) {
            free(animation.poses[i].parts);
        }
        free(animation.poses);
        return false;
    }
    return true;
}

static bool animate_parse_clips(NightSprite* sprite,
                                const NightJsonDocument* document) {
    size_t root = 0;
    size_t animation = json_object_get(document, root, "AN");
    size_t timeline = json_object_get(document, animation, "TL");
    size_t layers = json_object_get(document, timeline, "L");
    size_t symbols_object = json_object_get(document, root, "SD");
    size_t symbols_array = json_object_get(document, symbols_object, "S");
    size_t symbol_count = json_array_count(document, symbols_array);
    if (layers == SIZE_MAX || !symbol_count || symbol_count > NIGHT_ANIMATE_MAX_SYMBOLS) {
        return false;
    }
    NightAnimateSymbol* symbols = (NightAnimateSymbol*)calloc(
        symbol_count, sizeof(NightAnimateSymbol));
    if (!symbols) return false;
    for (size_t i = 0; i < symbol_count; ++i) {
        symbols[i].token = json_array_at(document, symbols_array, i);
        if (!json_get_string(document, symbols[i].token, "SN",
                             symbols[i].name, sizeof(symbols[i].name))) {
            free(symbols);
            return false;
        }
    }

    float frames_per_second = 24.0f;
    size_t metadata = json_object_get(document, root, "MD");
    size_t fps_token = json_object_get(document, metadata, "FRT");
    if (fps_token != SIZE_MAX &&
        (!json_number(document, fps_token, &frames_per_second) ||
         frames_per_second <= 0.0f || frames_per_second > 1000.0f)) {
        free(symbols);
        return false;
    }

    size_t clip_count = 0;
    for (size_t i = 0; i < json_array_count(document, layers); ++i) {
        size_t frames = json_object_get(
            document, json_array_at(document, layers, i), "FR");
        for (size_t j = 0; j < json_array_count(document, frames); ++j) {
            size_t frame = json_array_at(document, frames, j);
            size_t name_token = json_object_get(document, frame, "N");
            if (name_token != SIZE_MAX &&
                document->tokens[name_token].type == NIGHT_JSON_STRING) {
                char name[128];
                if (!json_string_copy(document, name_token, name, sizeof(name))) {
                    free(symbols);
                    return false;
                }
                if (name[0]) ++clip_count;
            }
        }
    }
    if (!clip_count || clip_count > NIGHT_ANIMATE_MAX_CLIPS) {
        free(symbols);
        return false;
    }

    size_t added = 0;
    bool success = true;
    for (size_t i = 0; i < json_array_count(document, layers) && success; ++i) {
        size_t frames = json_object_get(
            document, json_array_at(document, layers, i), "FR");
        for (size_t j = 0; j < json_array_count(document, frames) && success; ++j) {
            size_t frame = json_array_at(document, frames, j);
            size_t name_token = json_object_get(document, frame, "N");
            if (name_token == SIZE_MAX ||
                document->tokens[name_token].type != NIGHT_JSON_STRING) continue;
            char name[128];
            if (!json_string_copy(document, name_token, name, sizeof(name))) {
                success = false;
                break;
            }
            if (!name[0]) continue;
            int32_t start, duration;
            if (!animate_frame_data(document, frame, &start, &duration) ||
                !animate_register_clip(sprite, document, symbols, symbol_count, layers,
                                       name, start, duration, frames_per_second)) {
                success = false;
                break;
            }
            ++added;
        }
    }
    free(symbols);
    if (!success || added != clip_count) {
        night_sprite_clear_animations(sprite);
        return false;
    }
    return true;
}

NIGHT_API bool night_sprite_load_animate_atlas(NightSprite* sprite,
                                               const char* image_asset_path,
                                               const char* atlas_json_path,
                                               const char* animation_json_path,
                                               const char* initial_animation, bool loop) {
    if (!sprite || !animation_json_path || !initial_animation ||
        !night_sprite_load_texture_atlas(sprite, image_asset_path, atlas_json_path)) {
        return false;
    }
    NightJsonDocument document;
    if (!json_document_open(animation_json_path, &document)) {
        json_document_close(&document);
        return false;
    }
    bool loaded = animate_parse_clips(sprite, &document);
    json_document_close(&document);
    if (!loaded) return false;
    if (!night_sprite_play_animation(sprite, initial_animation, loop)) {
        night_sprite_clear_animations(sprite);
        return false;
    }
    return true;
}
