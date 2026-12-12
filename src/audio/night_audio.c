#include "night_internal.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#include <mmsystem.h>
#endif

#define NIGHT_AUDIO_MAX_EVENTS 64
#define NIGHT_AUDIO_MAX_VOICES 64
#define NIGHT_AUDIO_NAME_CAPACITY 64

typedef struct NightAudioEvent {
    bool used;
    NightAudioEventId id;
    char name[NIGHT_AUDIO_NAME_CAPACITY];
    NightAudioEventDesc desc;
} NightAudioEvent;

typedef struct NightAudioVoice {
    bool active;
    NightAudioVoiceId id;
    uint32_t event_index;
    float phase;
    float elapsed;
    float frequency;
    NightVec3 position;
    uint32_t noise_state;
} NightAudioVoice;

static NightAudioEvent g_events[NIGHT_AUDIO_MAX_EVENTS];
static NightAudioVoice g_voices[NIGHT_AUDIO_MAX_VOICES];
static uint32_t g_sample_rate;
static uint32_t g_next_event_id = 1;
static uint32_t g_next_voice_id = 1;
static float g_master_volume = 1.0f;
static float g_music_volume = 1.0f;
static NightVec3 g_listener_position;
static NightVec3 g_listener_forward = {0.0f, 0.0f, -1.0f};
static NightVec3 g_listener_up = {0.0f, 1.0f, 0.0f};

static float clamp_float(float value, float min_value, float max_value) {
    if (value < min_value) return min_value;
    if (value > max_value) return max_value;
    return value;
}

static NightAudioEvent* find_event_by_name(const char* name) {
    if (!name) return NULL;
    for (uint32_t i = 0; i < NIGHT_AUDIO_MAX_EVENTS; ++i) {
        if (g_events[i].used && strcmp(g_events[i].name, name) == 0) {
            return &g_events[i];
        }
    }
    return NULL;
}

NIGHT_API bool night_audio_init(uint32_t sample_rate) {
    if (sample_rate == 0) return false;
    memset(g_events, 0, sizeof(g_events));
    memset(g_voices, 0, sizeof(g_voices));
    g_sample_rate = sample_rate;
    g_next_event_id = 1;
    g_next_voice_id = 1;
    g_master_volume = 1.0f;
    g_music_volume = 1.0f;
    g_listener_position = night_vec3(0.0f, 0.0f, 0.0f);
    g_listener_forward = night_vec3(0.0f, 0.0f, -1.0f);
    g_listener_up = night_vec3(0.0f, 1.0f, 0.0f);
    return true;
}

NIGHT_API void night_audio_shutdown(void) {
    night_audio_stop_wav();
    night_audio_platform_shutdown();
    memset(g_events, 0, sizeof(g_events));
    memset(g_voices, 0, sizeof(g_voices));
    g_sample_rate = 0;
}

NIGHT_API void night_audio_update(float dt) {
    (void)dt;
}

NIGHT_API void night_audio_set_listener(NightVec3 position, NightVec3 forward, NightVec3 up) {
    g_listener_position = position;
    g_listener_forward = night_vec3_norm(forward);
    g_listener_up = night_vec3_norm(up);
}

NIGHT_API void night_audio_set_master_volume(float volume) {
    g_master_volume = clamp_float(volume, 0.0f, 1.0f);
}

NIGHT_API bool night_audio_music_play_desc(const NightAudioMusicDesc* sound) {
    const uint8_t* data = NULL;
    size_t size = 0;
    if (!g_sample_rate || !sound || !sound->assetPath || !sound->assetPath[0] ||
        !isfinite(sound->volume) ||
        !night_asset_read(sound->assetPath, &data, &size)) {
        fprintf(stderr, "[NightFramework] Could not load music asset '%s'.\n",
                sound && sound->assetPath ? sound->assetPath : "(null)");
        return false;
    }

    g_music_volume = clamp_float(sound->volume, 0.0f, 1.0f);
    if (!night_audio_platform_play_ogg(data, size, g_music_volume, sound->loop,
                                       sound->musicHaptics)) {
        fprintf(stderr, "[NightFramework] Platform OGG playback is unavailable or failed for '%s'.\n",
                sound->assetPath);
        return false;
    }
    return true;
}

NIGHT_API bool night_audio_music_play(const char* asset_path, float volume, bool loop) {
    NightAudioMusicDesc sound = {0};
    sound.assetPath = asset_path;
    sound.volume = volume;
    sound.loop = loop;
    return night_audio_music_play_desc(&sound);
}

NIGHT_API void night_audio_music_stop(void) {
    night_audio_platform_stop();
}

NIGHT_API void night_audio_music_pause(void) {
    night_audio_platform_pause();
}

NIGHT_API void night_audio_music_resume(void) {
    night_audio_platform_resume();
}

NIGHT_API bool night_audio_music_is_playing(void) {
    return night_audio_platform_is_playing();
}

NIGHT_API void night_audio_music_set_volume(float volume) {
    if (!isfinite(volume)) {
        fprintf(stderr, "[NightFramework] Music volume must be finite.\n");
        return;
    }
    g_music_volume = clamp_float(volume, 0.0f, 1.0f);
    night_audio_platform_set_volume(g_music_volume);
}

static uint16_t audio_read_u16_le(const uint8_t* data) {
    return (uint16_t)data[0] | (uint16_t)((uint16_t)data[1] << 8);
}

static uint32_t audio_read_u32_le(const uint8_t* data) {
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static bool audio_read_wav(
    const char* asset_path, const uint8_t** data_out, size_t* size_out,
    uint32_t* byte_rate_out, uint32_t* data_size_out
) {
    const uint8_t* data = NULL;
    size_t size = 0;
    if (!asset_path || !night_asset_read(asset_path, &data, &size) || size < 12 ||
        memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WAVE", 4) != 0) {
        return false;
    }

    uint64_t riff_end = (uint64_t)audio_read_u32_le(data + 4) + 8u;
    if (riff_end > size || riff_end < 12) return false;
    bool has_format = false;
    bool has_data = false;
    uint32_t byte_rate = 0;
    uint32_t data_size = 0;
    uint64_t offset = 12;
    while (offset + 8 <= riff_end) {
        const uint8_t* chunk = data + (size_t)offset;
        uint32_t chunk_size = audio_read_u32_le(chunk + 4);
        uint64_t chunk_data = offset + 8;
        if ((uint64_t)chunk_size > riff_end - chunk_data) return false;
        if (memcmp(chunk, "fmt ", 4) == 0) {
            if (chunk_size < 16) return false;
            uint16_t channels = audio_read_u16_le(data + (size_t)chunk_data + 2);
            uint32_t sample_rate = audio_read_u32_le(data + (size_t)chunk_data + 4);
            byte_rate = audio_read_u32_le(data + (size_t)chunk_data + 8);
            if (!channels || !sample_rate || !byte_rate) return false;
            has_format = true;
        } else if (memcmp(chunk, "data", 4) == 0) {
            data_size = chunk_size;
            has_data = true;
        }
        offset = chunk_data + chunk_size + (chunk_size & 1u);
    }
    if (!has_format || !has_data || !data_size || !byte_rate) return false;
    if (data_out) *data_out = data;
    if (size_out) *size_out = size;
    if (byte_rate_out) *byte_rate_out = byte_rate;
    if (data_size_out) *data_size_out = data_size;
    return true;
}

NIGHT_API double night_audio_wav_duration(const char* asset_path) {
    uint32_t byte_rate = 0;
    uint32_t data_size = 0;
    if (!audio_read_wav(asset_path, NULL, NULL, &byte_rate, &data_size)) return 0.0;
    return (double)data_size / (double)byte_rate;
}

NIGHT_API bool night_audio_play_wav(const char* asset_path, bool loop) {
    const uint8_t* data = NULL;
    if (!audio_read_wav(asset_path, &data, NULL, NULL, NULL)) {
        fprintf(stderr, "[NightFramework] Invalid or missing WAV asset '%s'.\n",
                asset_path ? asset_path : "(null)");
        return false;
    }
#if defined(_WIN32)
    DWORD flags = SND_ASYNC | SND_MEMORY;
    if (loop) flags |= SND_LOOP;
    if (!PlaySoundA((LPCSTR)data, NULL, flags)) {
        fprintf(stderr, "[NightFramework] Windows could not play WAV asset '%s'.\n",
                asset_path);
        return false;
    }
    return true;
#else
    (void)data;
    (void)loop;
    fprintf(stderr, "[NightFramework] WAV playback is currently supported on Windows only.\n");
    return false;
#endif
}

NIGHT_API void night_audio_stop_wav(void) {
#if defined(_WIN32)
    PlaySoundA(NULL, NULL, 0);
#endif
}

#if (!defined(_WIN32) || !defined(_MSC_VER)) && \
    !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
bool night_audio_platform_play_ogg(const uint8_t* data, size_t size,
                                   float volume, bool loop, bool music_haptics) {
    (void)data;
    (void)size;
    (void)volume;
    (void)loop;
    (void)music_haptics;
    return false;
}

void night_audio_platform_stop(void) {}
void night_audio_platform_pause(void) {}
void night_audio_platform_resume(void) {}
bool night_audio_platform_is_playing(void) { return false; }
void night_audio_platform_set_volume(float volume) { (void)volume; }
void night_audio_platform_shutdown(void) { night_audio_platform_stop(); }
#endif

NIGHT_API NightAudioEventId night_audio_register_event(const NightAudioEventDesc* desc) {
    if (!g_sample_rate || !desc || !desc->name || !desc->name[0] ||
        desc->wave < NIGHT_WAVE_SINE || desc->wave > NIGHT_WAVE_NOISE ||
        !isfinite(desc->base_freq_hz) || !isfinite(desc->duration_sec) ||
        !isfinite(desc->volume) || !isfinite(desc->pitch_jitter) ||
        !isfinite(desc->min_distance) || !isfinite(desc->max_distance) ||
        desc->base_freq_hz <= 0.0f || desc->duration_sec <= 0.0f) {
        return 0;
    }

    NightAudioEvent* event = find_event_by_name(desc->name);
    if (!event) {
        for (uint32_t i = 0; i < NIGHT_AUDIO_MAX_EVENTS; ++i) {
            if (!g_events[i].used) {
                event = &g_events[i];
                break;
            }
        }
    }
    if (!event) return 0;

    size_t name_length = strlen(desc->name);
    if (name_length >= sizeof(event->name)) return 0;
    if (!event->used) {
        event->id = g_next_event_id++;
        if (g_next_event_id == 0) g_next_event_id = 1;
    }
    event->used = true;
    memcpy(event->name, desc->name, name_length + 1);
    event->desc = *desc;
    event->desc.name = event->name;
    event->desc.volume = clamp_float(desc->volume, 0.0f, 1.0f);
    event->desc.pitch_jitter = clamp_float(desc->pitch_jitter, 0.0f, 1.0f);
    event->desc.min_distance = fmaxf(desc->min_distance, 0.0f);
    event->desc.max_distance = fmaxf(desc->max_distance, event->desc.min_distance + 0.001f);
    return event->id;
}

static NightAudioVoiceId trigger_event(NightAudioEvent* event, NightVec3 position) {
    if (!g_sample_rate || !event) return 0;
    for (uint32_t i = 0; i < NIGHT_AUDIO_MAX_VOICES; ++i) {
        if (!g_voices[i].active) {
            NightAudioVoice* voice = &g_voices[i];
            uint32_t seed = g_next_voice_id * 747796405u + 2891336453u;
            float random = (float)(seed & 0x00ffffffu) / 8388608.0f - 1.0f;
            voice->active = true;
            voice->id = g_next_voice_id++;
            if (g_next_voice_id == 0) g_next_voice_id = 1;
            voice->event_index = (uint32_t)(event - g_events);
            voice->phase = 0.0f;
            voice->elapsed = 0.0f;
            voice->frequency = event->desc.base_freq_hz *
                (1.0f + random * event->desc.pitch_jitter);
            voice->position = position;
            voice->noise_state = seed ? seed : 1u;
            return voice->id;
        }
    }
    return 0;
}

NIGHT_API NightAudioVoiceId night_audio_trigger(const char* event_name) {
    NightAudioEvent* event = find_event_by_name(event_name);
    return trigger_event(event, g_listener_position);
}

NIGHT_API NightAudioVoiceId night_audio_trigger_at(const char* event_name, NightVec3 position) {
    NightAudioEvent* event = find_event_by_name(event_name);
    return trigger_event(event, position);
}

NIGHT_API void night_audio_set_voice_position(NightAudioVoiceId id, NightVec3 position) {
    for (uint32_t i = 0; i < NIGHT_AUDIO_MAX_VOICES; ++i) {
        if (g_voices[i].active && g_voices[i].id == id) {
            g_voices[i].position = position;
            return;
        }
    }
}

NIGHT_API void night_audio_stop_voice(NightAudioVoiceId id) {
    for (uint32_t i = 0; i < NIGHT_AUDIO_MAX_VOICES; ++i) {
        if (g_voices[i].active && g_voices[i].id == id) {
            g_voices[i].active = false;
            return;
        }
    }
}

NIGHT_API void night_audio_stop_all(void) {
    for (uint32_t i = 0; i < NIGHT_AUDIO_MAX_VOICES; ++i) {
        g_voices[i].active = false;
    }
}

static float audio_wave_sample(NightAudioVoice* voice, NightAudioWave wave) {
    float sample;
    switch (wave) {
        case NIGHT_WAVE_SQUARE:
            sample = voice->phase < 0.5f ? 1.0f : -1.0f;
            break;
        case NIGHT_WAVE_TRIANGLE:
            sample = 1.0f - 4.0f * fabsf(voice->phase - floorf(voice->phase + 0.5f));
            break;
        case NIGHT_WAVE_NOISE:
            voice->noise_state ^= voice->noise_state << 13;
            voice->noise_state ^= voice->noise_state >> 17;
            voice->noise_state ^= voice->noise_state << 5;
            sample = (float)(voice->noise_state & 0xffffu) / 32767.5f - 1.0f;
            break;
        case NIGHT_WAVE_SINE:
        default:
            sample = sinf(voice->phase * 6.28318530718f);
            break;
    }
    return sample;
}

static float spatial_attenuation_and_pan(const NightAudioEventDesc* desc,
                                         NightVec3 position, float* pan) {
    NightVec3 offset = night_vec3_sub(position, g_listener_position);
    float distance = night_vec3_len(offset);
    if (distance <= desc->min_distance) {
        *pan = 0.0f;
        return 1.0f;
    }
    NightVec3 right = night_vec3_norm(night_vec3_cross(g_listener_forward, g_listener_up));
    *pan = clamp_float(night_vec3_dot(night_vec3_scale(offset, 1.0f / distance), right),
                       -1.0f, 1.0f);
    if (distance >= desc->max_distance) return 0.0f;
    return (desc->max_distance - distance) /
           (desc->max_distance - desc->min_distance);
}

NIGHT_API void night_audio_mix_stereo_i16(int16_t* out, size_t frame_count) {
    if (!out) return;
    if (frame_count > SIZE_MAX / (2 * sizeof(*out))) return;
    if (!g_sample_rate) {
        memset(out, 0, frame_count * 2 * sizeof(*out));
        return;
    }

    for (size_t frame = 0; frame < frame_count; ++frame) {
        float left = 0.0f;
        float right = 0.0f;
        for (uint32_t i = 0; i < NIGHT_AUDIO_MAX_VOICES; ++i) {
            NightAudioVoice* voice = &g_voices[i];
            if (!voice->active) continue;
            NightAudioEvent* event = &g_events[voice->event_index];
            if (!event->used || voice->elapsed >= event->desc.duration_sec) {
                voice->active = false;
                continue;
            }

            float sample = audio_wave_sample(voice, event->desc.wave);
            float attenuation = 1.0f;
            float pan = 0.0f;
            if (event->desc.spatial) {
                attenuation = spatial_attenuation_and_pan(&event->desc, voice->position, &pan);
            }
            float envelope = 1.0f - voice->elapsed / event->desc.duration_sec;
            float amplitude = sample * event->desc.volume * g_master_volume *
                              attenuation * envelope;
            if (event->desc.spatial) {
                left += amplitude * sqrtf((1.0f - pan) * 0.5f);
                right += amplitude * sqrtf((1.0f + pan) * 0.5f);
            } else {
                left += amplitude;
                right += amplitude;
            }

            voice->phase += voice->frequency / (float)g_sample_rate;
            voice->phase -= floorf(voice->phase);
            voice->elapsed += 1.0f / (float)g_sample_rate;
        }

        left = clamp_float(left, -1.0f, 1.0f);
        right = clamp_float(right, -1.0f, 1.0f);
        out[frame * 2] = (int16_t)(left * 32767.0f);
        out[frame * 2 + 1] = (int16_t)(right * 32767.0f);
    }
}
