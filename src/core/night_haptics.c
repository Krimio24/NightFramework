#include "night_internal.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NIGHT_HAPTICS_MAX_FILE_BYTES (64u * 1024u)
#define NIGHT_HAPTICS_MAX_PULSES 256u
#define NIGHT_HAPTICS_MAX_DURATION_SECONDS 86400.0

typedef struct NightHapticsPulse {
    double start_seconds;
    double duration_seconds;
    float low_frequency;
    float high_frequency;
} NightHapticsPulse;

struct NightHaptics {
    NightHapticsPulse* pulses;
    size_t pulse_count;
    double duration_seconds;
    double elapsed_seconds;
    double output_until_seconds;
    float output_low_frequency;
    float output_high_frequency;
    int32_t gamepad_index;
    bool playing;
    bool output_active;
    char error[192];
};

static void haptics_set_error(NightHaptics* haptics, const char* message) {
    if (!haptics) return;
    snprintf(haptics->error, sizeof(haptics->error), "%s",
             message ? message : "Unknown haptics error");
}

static bool haptics_has_extension(const char* path) {
    if (!path) return false;
    const char* extension = strrchr(path, '.');
    static const char* const expected[] = {".haptics", ".json"};
    if (!extension) return false;
    for (size_t option = 0; option < sizeof(expected) / sizeof(expected[0]); ++option) {
        size_t length = strlen(expected[option]);
        if (strlen(extension) != length) continue;
        size_t i = 0;
        while (i < length &&
               tolower((unsigned char)extension[i]) == expected[option][i]) {
            ++i;
        }
        if (i == length) return true;
    }
    return false;
}

typedef struct HapticsJsonCursor {
    char* cursor;
} HapticsJsonCursor;

static void haptics_json_space(HapticsJsonCursor* json) {
    while (*json->cursor == ' ' || *json->cursor == '\t' ||
           *json->cursor == '\r' || *json->cursor == '\n') {
        ++json->cursor;
    }
}

static bool haptics_json_take(HapticsJsonCursor* json, char expected) {
    haptics_json_space(json);
    if (*json->cursor != expected) return false;
    ++json->cursor;
    return true;
}

static bool haptics_json_string(HapticsJsonCursor* json,
                                char* output, size_t capacity) {
    haptics_json_space(json);
    if (*json->cursor != '"') return false;
    ++json->cursor;
    size_t length = 0;
    while (*json->cursor && *json->cursor != '"') {
        unsigned char ch = (unsigned char)*json->cursor++;
        if (ch < 0x20) return false;
        if (ch == '\\') {
            ch = (unsigned char)*json->cursor++;
            if (!ch) return false;
            if (ch == 'u') {
                for (int i = 0; i < 4; ++i) {
                    if (!isxdigit((unsigned char)*json->cursor)) return false;
                    ++json->cursor;
                }
                ch = '?';
            } else if (ch == '"' || ch == '\\' || ch == '/') {
                /* The escaped character is already in ch. */
            } else if (ch == 'b') ch = '\b';
            else if (ch == 'f') ch = '\f';
            else if (ch == 'n') ch = '\n';
            else if (ch == 'r') ch = '\r';
            else if (ch == 't') ch = '\t';
            else return false;
        }
        if (output) {
            if (length + 1 >= capacity) return false;
            output[length] = (char)ch;
        }
        ++length;
    }
    if (*json->cursor != '"') return false;
    ++json->cursor;
    if (output) output[length] = '\0';
    return true;
}

static bool haptics_json_number(HapticsJsonCursor* json, double* value) {
    haptics_json_space(json);
    char* start = json->cursor;
    char* cursor = start;
    if (*cursor == '-') ++cursor;
    if (*cursor == '0') {
        ++cursor;
    } else {
        if (*cursor < '1' || *cursor > '9') return false;
        while (*cursor >= '0' && *cursor <= '9') ++cursor;
    }
    if (*cursor == '.') {
        ++cursor;
        if (*cursor < '0' || *cursor > '9') return false;
        while (*cursor >= '0' && *cursor <= '9') ++cursor;
    }
    if (*cursor == 'e' || *cursor == 'E') {
        ++cursor;
        if (*cursor == '+' || *cursor == '-') ++cursor;
        if (*cursor < '0' || *cursor > '9') return false;
        while (*cursor >= '0' && *cursor <= '9') ++cursor;
    }
    char terminator = *cursor;
    *cursor = '\0';
    errno = 0;
    char* parsed_end = NULL;
    double parsed = strtod(start, &parsed_end);
    *cursor = terminator;
    if (parsed_end != cursor || errno == ERANGE || !isfinite(parsed)) return false;
    json->cursor = cursor;
    *value = parsed;
    return true;
}

static bool haptics_json_skip_value(HapticsJsonCursor* json, unsigned int depth);

static bool haptics_json_skip_object(HapticsJsonCursor* json, unsigned int depth) {
    if (!haptics_json_take(json, '{')) return false;
    haptics_json_space(json);
    if (haptics_json_take(json, '}')) return true;
    for (;;) {
        if (!haptics_json_string(json, NULL, 0) ||
            !haptics_json_take(json, ':') ||
            !haptics_json_skip_value(json, depth + 1)) {
            return false;
        }
        if (haptics_json_take(json, '}')) return true;
        if (!haptics_json_take(json, ',')) return false;
    }
}

static bool haptics_json_skip_array(HapticsJsonCursor* json, unsigned int depth) {
    if (!haptics_json_take(json, '[')) return false;
    haptics_json_space(json);
    if (haptics_json_take(json, ']')) return true;
    for (;;) {
        if (!haptics_json_skip_value(json, depth + 1)) return false;
        if (haptics_json_take(json, ']')) return true;
        if (!haptics_json_take(json, ',')) return false;
    }
}

static bool haptics_json_skip_value(HapticsJsonCursor* json, unsigned int depth) {
    if (depth > 32) return false;
    haptics_json_space(json);
    if (*json->cursor == '"') return haptics_json_string(json, NULL, 0);
    if (*json->cursor == '{') return haptics_json_skip_object(json, depth);
    if (*json->cursor == '[') return haptics_json_skip_array(json, depth);
    if (strncmp(json->cursor, "true", 4) == 0) {
        json->cursor += 4;
        return true;
    }
    if (strncmp(json->cursor, "false", 5) == 0) {
        json->cursor += 5;
        return true;
    }
    if (strncmp(json->cursor, "null", 4) == 0) {
        json->cursor += 4;
        return true;
    }
    double ignored = 0.0;
    return haptics_json_number(json, &ignored);
}

static bool haptics_append_pulse(NightHapticsPulse** pulses, size_t* count,
                                 size_t* capacity, NightHapticsPulse pulse) {
    if (*count >= NIGHT_HAPTICS_MAX_PULSES) return false;
    if (*count == *capacity) {
        size_t next_capacity = *capacity == 0 ? 8 : *capacity * 2;
        if (next_capacity > NIGHT_HAPTICS_MAX_PULSES) {
            next_capacity = NIGHT_HAPTICS_MAX_PULSES;
        }
        NightHapticsPulse* grown = (NightHapticsPulse*)realloc(
            *pulses, next_capacity * sizeof(NightHapticsPulse));
        if (!grown) return false;
        *pulses = grown;
        *capacity = next_capacity;
    }
    (*pulses)[(*count)++] = pulse;
    return true;
}

static bool haptics_parse_event(HapticsJsonCursor* json,
                                NightHapticsPulse* pulse,
                                double* previous_start_ms,
                                double* max_end_ms,
                                char* error, size_t error_capacity) {
    double at_ms = 0.0;
    double duration_ms = 0.0;
    double left = 0.0;
    double right = 0.0;
    bool has_at = false;
    bool has_duration = false;
    bool has_left = false;
    bool has_right = false;

    if (!haptics_json_take(json, '{')) {
        snprintf(error, error_capacity, "Each haptics event must be a JSON object");
        return false;
    }
    haptics_json_space(json);
    if (haptics_json_take(json, '}')) {
        snprintf(error, error_capacity, "Haptics event is missing required values");
        return false;
    }
    for (;;) {
        char key[64];
        double value = 0.0;
        if (!haptics_json_string(json, key, sizeof(key)) ||
            !haptics_json_take(json, ':')) {
            snprintf(error, error_capacity, "Malformed haptics event object");
            return false;
        }
        bool* seen = NULL;
        double* destination = NULL;
        if (strcmp(key, "atMs") == 0) {
            seen = &has_at;
            destination = &at_ms;
        } else if (strcmp(key, "durationMs") == 0) {
            seen = &has_duration;
            destination = &duration_ms;
        } else if (strcmp(key, "left") == 0) {
            seen = &has_left;
            destination = &left;
        } else if (strcmp(key, "right") == 0) {
            seen = &has_right;
            destination = &right;
        }
        if (destination) {
            if (*seen || !haptics_json_number(json, &value)) {
                snprintf(error, error_capacity, "Invalid or duplicate haptics event value");
                return false;
            }
            *seen = true;
            *destination = value;
        } else if (!haptics_json_skip_value(json, 0)) {
            snprintf(error, error_capacity, "Invalid extra value in haptics event");
            return false;
        }
        if (haptics_json_take(json, '}')) break;
        if (!haptics_json_take(json, ',')) {
            snprintf(error, error_capacity, "Malformed haptics event separator");
            return false;
        }
    }

    double end_ms = at_ms + duration_ms;
    if (!has_at || !has_duration || !has_left || !has_right ||
        at_ms < 0.0 || duration_ms <= 0.0 || duration_ms > 10000.0 ||
        left < 0.0 || left > 1.0 || right < 0.0 || right > 1.0 ||
        !isfinite(end_ms) || end_ms > NIGHT_HAPTICS_MAX_DURATION_SECONDS * 1000.0) {
        snprintf(error, error_capacity, "Haptics event values are missing or outside supported limits");
        return false;
    }
    if (at_ms < *previous_start_ms) {
        snprintf(error, error_capacity, "Haptics events must be ordered by start time");
        return false;
    }
    pulse->start_seconds = at_ms / 1000.0;
    pulse->duration_seconds = duration_ms / 1000.0;
    pulse->low_frequency = (float)right;
    pulse->high_frequency = (float)left;
    *previous_start_ms = at_ms;
    if (end_ms > *max_end_ms) *max_end_ms = end_ms;
    return true;
}

static bool haptics_parse_events(HapticsJsonCursor* json,
                                 NightHapticsPulse** pulses,
                                 size_t* count,
                                 double* duration,
                                 char* error, size_t error_capacity) {
    size_t capacity = 0;
    double previous_start_ms = -1.0;
    double max_end_ms = 0.0;
    if (!haptics_json_take(json, '[')) {
        snprintf(error, error_capacity, "'events' must be a JSON array");
        return false;
    }
    haptics_json_space(json);
    if (haptics_json_take(json, ']')) {
        snprintf(error, error_capacity, "Haptics chart must contain at least one event");
        return false;
    }
    for (;;) {
        NightHapticsPulse pulse = {0};
        if (*count >= NIGHT_HAPTICS_MAX_PULSES ||
            !haptics_parse_event(json, &pulse, &previous_start_ms,
                                 &max_end_ms, error, error_capacity) ||
            !haptics_append_pulse(pulses, count, &capacity, pulse)) {
            if (*count >= NIGHT_HAPTICS_MAX_PULSES) {
                snprintf(error, error_capacity, "Haptics chart exceeds the 256 event limit");
            } else if (error[0] == '\0') {
                snprintf(error, error_capacity, "Out of memory while loading haptics chart");
            }
            return false;
        }
        if (haptics_json_take(json, ']')) break;
        if (!haptics_json_take(json, ',')) {
            snprintf(error, error_capacity, "Malformed haptics event list");
            return false;
        }
    }
    *duration = max_end_ms / 1000.0;
    return true;
}

static bool haptics_parse_asset(const uint8_t* data, size_t size,
                                NightHapticsPulse** out_pulses,
                                size_t* out_count, double* out_duration,
                                char* error, size_t error_capacity) {
    char* text = NULL;
    NightHapticsPulse* pulses = NULL;
    size_t count = 0;
    bool has_version = false;
    bool has_events = false;
    double duration = 0.0;
    bool success = false;

    if (!data || size == 0 || size > NIGHT_HAPTICS_MAX_FILE_BYTES ||
        memchr(data, '\0', size) != NULL) {
        snprintf(error, error_capacity, "Haptics JSON is empty, oversized, or contains a NUL byte");
        goto cleanup;
    }
    text = (char*)malloc(size + 1);
    if (!text) {
        snprintf(error, error_capacity, "Out of memory while reading haptics JSON");
        goto cleanup;
    }
    memcpy(text, data, size);
    text[size] = '\0';
    HapticsJsonCursor json = {text};
    if (!haptics_json_take(&json, '{')) {
        snprintf(error, error_capacity, "Haptics file must contain a JSON object");
        goto cleanup;
    }
    haptics_json_space(&json);
    if (haptics_json_take(&json, '}')) {
        snprintf(error, error_capacity, "Haptics chart object is empty");
        goto cleanup;
    }
    for (;;) {
        char key[64];
        if (!haptics_json_string(&json, key, sizeof(key)) ||
            !haptics_json_take(&json, ':')) {
            snprintf(error, error_capacity, "Malformed haptics chart object");
            goto cleanup;
        }
        if (strcmp(key, "version") == 0) {
            double version = 0.0;
            if (has_version || !haptics_json_number(&json, &version) || version != 1.0) {
                snprintf(error, error_capacity, "Haptics chart version must be 1");
                goto cleanup;
            }
            has_version = true;
        } else if (strcmp(key, "events") == 0) {
            if (has_events ||
                !haptics_parse_events(&json, &pulses, &count, &duration,
                                      error, error_capacity)) {
                if (error[0] == '\0') {
                    snprintf(error, error_capacity, "Haptics chart has duplicate events");
                }
                goto cleanup;
            }
            has_events = true;
        } else if (!haptics_json_skip_value(&json, 0)) {
            snprintf(error, error_capacity, "Invalid value in haptics chart");
            goto cleanup;
        }
        if (haptics_json_take(&json, '}')) break;
        if (!haptics_json_take(&json, ',')) {
            snprintf(error, error_capacity, "Malformed haptics chart separator");
            goto cleanup;
        }
    }
    haptics_json_space(&json);
    if (*json.cursor != '\0' || !has_version || !has_events || count == 0) {
        snprintf(error, error_capacity,
                 "Haptics chart must be complete, version 1, and contain events");
        goto cleanup;
    }
    *out_pulses = pulses;
    *out_count = count;
    *out_duration = duration;
    pulses = NULL;
    success = true;

cleanup:
    free(text);
    free(pulses);
    return success;
}

NIGHT_API NightHaptics* night_haptics_create(void) {
    NightHaptics* haptics = (NightHaptics*)calloc(1, sizeof(NightHaptics));
    if (haptics) {
        haptics->gamepad_index = -1;
        haptics_set_error(haptics, "");
    }
    return haptics;
}

NIGHT_API void night_haptics_destroy(NightHaptics* haptics) {
    if (!haptics) return;
    night_haptics_stop(haptics);
    free(haptics->pulses);
    free(haptics);
}

NIGHT_API bool night_haptics_load(NightHaptics* haptics, const char* asset_path) {
    if (!haptics) return false;
    night_haptics_stop(haptics);
    free(haptics->pulses);
    haptics->pulses = NULL;
    haptics->pulse_count = 0;
    haptics->duration_seconds = 0.0;
    haptics->elapsed_seconds = 0.0;
    if (!haptics_has_extension(asset_path)) {
        haptics_set_error(haptics, "Haptics asset path must end in .haptics or .json");
        return false;
    }
    const uint8_t* data = NULL;
    size_t size = 0;
    if (!night_asset_read(asset_path, &data, &size)) {
        haptics_set_error(haptics, "Could not read haptics asset from the asset package");
        return false;
    }
    char error[sizeof(haptics->error)] = {0};
    if (!haptics_parse_asset(data, size, &haptics->pulses, &haptics->pulse_count,
                             &haptics->duration_seconds, error, sizeof(error))) {
        haptics_set_error(haptics, error);
        return false;
    }
    haptics_set_error(haptics, "");
    return true;
}

NIGHT_API bool night_haptics_play(NightHaptics* haptics, int32_t gamepad_index) {
    if (!haptics || haptics->pulse_count == 0) {
        haptics_set_error(haptics, "Load a valid haptics file before playing");
        return false;
    }
    if (gamepad_index < -1) {
        haptics_set_error(haptics, "Gamepad index must be -1 or a connected gamepad");
        return false;
    }
    if (gamepad_index >= 0 && !night_gamepad_connected(gamepad_index)) {
        haptics_set_error(haptics, "Requested gamepad is not connected");
        return false;
    }
    haptics->elapsed_seconds = 0.0;
    haptics->output_until_seconds = 0.0;
    haptics->output_low_frequency = 0.0f;
    haptics->output_high_frequency = 0.0f;
    haptics->output_active = false;
    haptics->gamepad_index = gamepad_index;
    haptics->playing = true;
    haptics_set_error(haptics, "");
    return true;
}

NIGHT_API void night_haptics_stop(NightHaptics* haptics) {
    if (!haptics) return;
    if (haptics->playing && haptics->gamepad_index >= 0 &&
        night_gamepad_connected(haptics->gamepad_index)) {
        night_gamepad_rumble(haptics->gamepad_index, 0.0f, 0.0f, 0.0f);
    }
    haptics->playing = false;
    haptics->elapsed_seconds = 0.0;
    haptics->output_until_seconds = 0.0;
    haptics->output_low_frequency = 0.0f;
    haptics->output_high_frequency = 0.0f;
    haptics->output_active = false;
}

NIGHT_API bool night_haptics_update(NightHaptics* haptics, float delta_time) {
    if (!haptics || !isfinite(delta_time) || delta_time < 0.0f ||
        delta_time > 60.0f) {
        haptics_set_error(haptics, "Haptics delta time must be finite and in [0, 60]");
        return false;
    }
    if (!haptics->playing) return true;
    if (haptics->gamepad_index >= 0 &&
        !night_gamepad_connected(haptics->gamepad_index)) {
        haptics->playing = false;
        haptics_set_error(haptics, "Gamepad disconnected during haptics playback");
        return false;
    }
    double next_time = haptics->elapsed_seconds + (double)delta_time;
    if (!isfinite(next_time)) {
        haptics->playing = false;
        haptics_set_error(haptics, "Haptics playback time overflowed");
        return false;
    }
    float output_low = 0.0f;
    float output_high = 0.0f;
    double next_boundary = haptics->duration_seconds;
    for (size_t i = 0; i < haptics->pulse_count; ++i) {
        const NightHapticsPulse* pulse = &haptics->pulses[i];
        double pulse_end = pulse->start_seconds + pulse->duration_seconds;
        if (pulse->start_seconds <= next_time && pulse_end > next_time) {
            if (pulse->low_frequency > output_low) output_low = pulse->low_frequency;
            if (pulse->high_frequency > output_high) output_high = pulse->high_frequency;
            if (pulse_end < next_boundary) next_boundary = pulse_end;
        }
        if (pulse->start_seconds > next_time &&
            pulse->start_seconds < next_boundary) {
            next_boundary = pulse->start_seconds;
        }
    }

    bool output_changed = output_low != haptics->output_low_frequency ||
                          output_high != haptics->output_high_frequency;
    if (output_low != 0.0f || output_high != 0.0f) {
        if (output_changed || !haptics->output_active ||
            next_time >= haptics->output_until_seconds) {
            double remaining = next_boundary - next_time;
            if (remaining > 0.0) {
                bool applied;
                if (haptics->gamepad_index >= 0) {
                    applied = night_gamepad_rumble(haptics->gamepad_index,
                                                   output_low, output_high,
                                                   (float)remaining);
                } else {
                    float intensity = output_low > output_high
                        ? output_low : output_high;
                    applied = night_vibrate((float)remaining, intensity);
                }
                if (!applied) {
                    haptics->playing = false;
                    haptics_set_error(haptics,
                                      "Haptics are unsupported or the device rejected the pulse");
                    return false;
                }
                haptics->output_active = true;
                haptics->output_low_frequency = output_low;
                haptics->output_high_frequency = output_high;
                haptics->output_until_seconds = next_boundary;
            }
        }
    } else if (haptics->output_active) {
        if (haptics->gamepad_index >= 0) {
            night_gamepad_rumble(haptics->gamepad_index, 0.0f, 0.0f, 0.0f);
        }
        haptics->output_active = false;
        haptics->output_low_frequency = 0.0f;
        haptics->output_high_frequency = 0.0f;
        haptics->output_until_seconds = next_time;
    }

    haptics->elapsed_seconds = next_time;
    if (haptics->elapsed_seconds >= haptics->duration_seconds) {
        if (haptics->output_active && haptics->gamepad_index >= 0) {
            night_gamepad_rumble(haptics->gamepad_index, 0.0f, 0.0f, 0.0f);
        }
        haptics->playing = false;
        haptics->output_active = false;
    }
    return true;
}

NIGHT_API bool night_haptics_is_playing(const NightHaptics* haptics) {
    return haptics && haptics->playing;
}

NIGHT_API size_t night_haptics_pulse_count(const NightHaptics* haptics) {
    return haptics ? haptics->pulse_count : 0;
}

NIGHT_API bool night_haptics_get_event(const NightHaptics* haptics, size_t index,
                                       double* start_seconds,
                                       double* duration_seconds,
                                       float* left, float* right) {
    if (!haptics || index >= haptics->pulse_count || !start_seconds ||
        !duration_seconds || !left || !right) {
        return false;
    }
    const NightHapticsPulse* pulse = &haptics->pulses[index];
    *start_seconds = pulse->start_seconds;
    *duration_seconds = pulse->duration_seconds;
    *left = pulse->high_frequency;
    *right = pulse->low_frequency;
    return true;
}

NIGHT_API double night_haptics_duration(const NightHaptics* haptics) {
    return haptics ? haptics->duration_seconds : 0.0;
}

NIGHT_API const char* night_haptics_error(const NightHaptics* haptics) {
    return haptics ? haptics->error : "Invalid haptics handle";
}
