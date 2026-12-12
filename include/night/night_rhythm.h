#ifndef NIGHT_RHYTHM_H
#define NIGHT_RHYTHM_H

#include "night_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NightRhythm NightRhythm;

typedef struct NightRhythmConfig {
    double bpm;
    uint32_t beats_per_bar;
    uint32_t subdivisions_per_beat;
    double start_offset_seconds;
} NightRhythmConfig;

typedef struct NightRhythmEvent {
    uint64_t beat_index;
    uint64_t bar_index;
    uint32_t beat_in_bar;
    uint32_t subdivision_index;
    double song_time_seconds;
    double phase;
} NightRhythmEvent;

typedef enum NightRhythmStatus {
    NIGHT_RHYTHM_STOPPED = 0,
    NIGHT_RHYTHM_RUNNING,
    NIGHT_RHYTHM_PAUSED
} NightRhythmStatus;

NIGHT_API NightRhythmConfig night_rhythm_default_config(void);
NIGHT_API NightRhythm* night_rhythm_create(const NightRhythmConfig* config);
NIGHT_API void night_rhythm_destroy(NightRhythm* rhythm);

NIGHT_API bool night_rhythm_start(NightRhythm* rhythm);
NIGHT_API void night_rhythm_pause(NightRhythm* rhythm);
NIGHT_API bool night_rhythm_resume(NightRhythm* rhythm);
NIGHT_API void night_rhythm_stop(NightRhythm* rhythm);
NIGHT_API bool night_rhythm_set_bpm(NightRhythm* rhythm, double bpm);
NIGHT_API bool night_rhythm_set_song_time(NightRhythm* rhythm,
                                          double song_time_seconds);

/* Advance the conductor and queue each crossed beat/subdivision event. */
NIGHT_API void night_rhythm_update(NightRhythm* rhythm,
                                   double delta_time_seconds);
NIGHT_API bool night_rhythm_poll_event(NightRhythm* rhythm,
                                       NightRhythmEvent* out_event);
NIGHT_API NightRhythmStatus night_rhythm_status(const NightRhythm* rhythm);
NIGHT_API double night_rhythm_song_time(const NightRhythm* rhythm);
NIGHT_API double night_rhythm_beat_phase(const NightRhythm* rhythm);
NIGHT_API uint64_t night_rhythm_beat_index(const NightRhythm* rhythm);

#ifdef __cplusplus
}
#endif

#endif /* NIGHT_RHYTHM_H */
