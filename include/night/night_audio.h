#ifndef NIGHT_AUDIO_H
#define NIGHT_AUDIO_H

#include "night_types.h"
#include "night_math.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t NightAudioBus;
typedef uint32_t NightAudioEventId;
typedef uint32_t NightAudioVoiceId;

typedef enum NightAudioWave {
    NIGHT_WAVE_SINE = 0,
    NIGHT_WAVE_SQUARE,
    NIGHT_WAVE_TRIANGLE,
    NIGHT_WAVE_NOISE
} NightAudioWave;

typedef struct NightAudioEventDesc {
    const char* name;
    NightAudioWave wave;
    float base_freq_hz;
    float duration_sec;
    float volume;
    float pitch_jitter;      /* Random +/- pitch variation per trigger */
    bool spatial;            /* Enable 3D spatial attenuation & panning */
    float min_distance;
    float max_distance;
} NightAudioEventDesc;

typedef struct NightAudioMusicDesc {
    const char* assetPath;
    float volume;
    bool loop;
    bool musicHaptics; /* iOS: derive Core Haptics cues from the OGG envelope. */
} NightAudioMusicDesc;

/* Lifecycle (called automatically by night_init / night_shutdown if enable_audio=true) */
NIGHT_API bool night_audio_init(uint32_t sample_rate);
NIGHT_API void night_audio_shutdown(void);
NIGHT_API void night_audio_update(float dt);

/* 3D Spatial Listener */
NIGHT_API void night_audio_set_listener(NightVec3 position, NightVec3 forward, NightVec3 up);
NIGHT_API void night_audio_set_master_volume(float volume);
NIGHT_API bool night_audio_music_play_desc(const NightAudioMusicDesc* sound);
NIGHT_API bool night_audio_music_play(const char* asset_path, float volume, bool loop);
NIGHT_API void night_audio_music_stop(void);
NIGHT_API void night_audio_music_pause(void);
NIGHT_API void night_audio_music_resume(void);
NIGHT_API bool night_audio_music_is_playing(void);
NIGHT_API void night_audio_music_set_volume(float volume);
/* PCM/float WAVE playback from assets.pak is currently available on Windows. */
NIGHT_API bool night_audio_play_wav(const char* asset_path, bool loop);
NIGHT_API void night_audio_stop_wav(void);
NIGHT_API double night_audio_wav_duration(const char* asset_path);

/* Event-based Audio */
NIGHT_API NightAudioEventId night_audio_register_event(const NightAudioEventDesc* desc);
NIGHT_API NightAudioVoiceId night_audio_trigger(const char* event_name);
NIGHT_API NightAudioVoiceId night_audio_trigger_at(const char* event_name, NightVec3 position);
NIGHT_API void night_audio_set_voice_position(NightAudioVoiceId voice, NightVec3 position);
NIGHT_API void night_audio_stop_voice(NightAudioVoiceId voice);
NIGHT_API void night_audio_stop_all(void);

/* Software mix buffer (used internally and by WebAudio / headless targets) */
NIGHT_API void night_audio_mix_stereo_i16(int16_t* out_interleaved, size_t frame_count);

#ifdef __cplusplus
}
#endif

#endif /* NIGHT_AUDIO_H */
