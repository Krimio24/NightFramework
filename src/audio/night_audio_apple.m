#import "night_internal.h"
#import <TargetConditionals.h>

#if TARGET_OS_IPHONE
#import <AVFoundation/AVFoundation.h>
#import <CoreHaptics/CoreHaptics.h>
#import <dispatch/dispatch.h>
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static AVAudioEngine* g_audio_engine;
static AVAudioPlayerNode* g_audio_player;
static AVAudioPCMBuffer* g_audio_buffer;
static CHHapticEngine* g_haptic_engine;
static id<CHHapticPatternPlayer> g_haptic_player;
static dispatch_queue_t g_haptics_queue;
static dispatch_source_t g_haptics_timer;
static float* g_music_envelope;
static size_t g_music_envelope_count;
static double g_music_duration;
static double g_envelope_interval;
static double g_last_haptic_time = -1.0;
static float g_previous_envelope;

static void report_audio_error(const char* operation, NSError* error) {
    fprintf(stderr, "[NightFramework] iOS audio %s failed: %s\n", operation,
            error.localizedDescription.UTF8String
                ? error.localizedDescription.UTF8String
                : "unknown error");
}

static void stop_haptics_timer(void) {
    if (!g_haptics_timer) return;
    dispatch_source_cancel(g_haptics_timer);
    if (g_haptics_queue) {
        dispatch_sync(g_haptics_queue, ^{});
    }
    g_haptics_timer = nil;
}

static void release_music_envelope(void) {
    stop_haptics_timer();
    free(g_music_envelope);
    g_music_envelope = NULL;
    g_music_envelope_count = 0;
    g_music_duration = 0.0;
    g_envelope_interval = 0.0;
    g_last_haptic_time = -1.0;
    g_previous_envelope = 0.0f;
}

static void stop_audio(void) {
    release_music_envelope();
    [g_audio_player stop];
    [g_audio_engine stop];
    [g_haptic_engine stopWithCompletionHandler:nil];
    g_audio_player = nil;
    g_audio_buffer = nil;
    g_audio_engine = nil;
    g_haptic_player = nil;
    g_haptic_engine = nil;
}

static BOOL prepare_haptics(void) {
    if (![CHHapticEngine capabilitiesForHardware].supportsHaptics) {
        fprintf(stderr, "[NightFramework] This iOS device does not support Core Haptics.\n");
        return NO;
    }

    NSError* error = nil;
    g_haptic_engine = [[CHHapticEngine alloc] initAndReturnError:&error];
    if (!g_haptic_engine) {
        report_audio_error("haptic engine creation", error);
        return NO;
    }
    g_haptic_engine.playsHapticsOnly = YES;
    g_haptic_engine.resetHandler = ^{
        NSError* restart_error = nil;
        if (![g_haptic_engine startAndReturnError:&restart_error]) {
            report_audio_error("haptic engine recovery", restart_error);
        }
    };
    if (![g_haptic_engine startAndReturnError:&error]) {
        report_audio_error("haptic engine start", error);
        g_haptic_engine = nil;
        return NO;
    }
    return YES;
}

static void play_music_haptic(float level) {
    if (!g_haptic_engine) return;
    NSError* error = nil;
    CHHapticEventParameter* intensity = [[CHHapticEventParameter alloc]
        initWithParameterID:CHHapticEventParameterIDHapticIntensity
                      value:fminf(0.9f, fmaxf(0.2f, level))];
    CHHapticEventParameter* sharpness = [[CHHapticEventParameter alloc]
        initWithParameterID:CHHapticEventParameterIDHapticSharpness value:0.35f];
    CHHapticEvent* event = [[CHHapticEvent alloc]
        initWithEventType:CHHapticEventTypeHapticTransient
               parameters:@[intensity, sharpness]
             relativeTime:0.0];
    CHHapticPattern* pattern = [[CHHapticPattern alloc]
        initWithEvents:@[event] parameters:@[] error:&error];
    if (!pattern) {
        report_audio_error("haptic pattern creation", error);
        return;
    }
    g_haptic_player = [g_haptic_engine createPlayerWithPattern:pattern error:&error];
    if (!g_haptic_player ||
        ![g_haptic_player startAtTime:CHHapticTimeImmediate error:&error]) {
        report_audio_error("haptic playback", error);
    }
}

static void update_music_haptics(void) {
    if (!g_audio_player.isPlaying || !g_music_envelope ||
        g_music_envelope_count == 0 || g_music_duration <= 0.0) {
        return;
    }
    AVAudioTime* render_time = g_audio_player.lastRenderTime;
    AVAudioTime* player_time = render_time
        ? [g_audio_player playerTimeForNodeTime:render_time]
        : nil;
    if (!player_time || !player_time.isSampleTimeValid ||
        g_audio_buffer.format.sampleRate <= 0.0) {
        return;
    }
    double playback_time = (double)player_time.sampleTime /
                           g_audio_buffer.format.sampleRate;
    if (g_music_duration > 0.0) playback_time = fmod(playback_time, g_music_duration);
    size_t index = (size_t)(playback_time / g_envelope_interval);
    if (index >= g_music_envelope_count) index = g_music_envelope_count - 1;
    float level = g_music_envelope[index];
    BOOL onset = level >= 0.24f &&
        (g_previous_envelope < 0.18f || level - g_previous_envelope >= 0.12f);
    if (onset && (g_last_haptic_time < 0.0 ||
                  playback_time - g_last_haptic_time >= 0.16)) {
        play_music_haptic(level);
        g_last_haptic_time = playback_time;
    }
    g_previous_envelope = level;
}

static BOOL build_music_envelope(const int16_t* samples, size_t frame_count,
                                 int channels, int sample_rate) {
    const size_t window_frames = (size_t)MAX(1, sample_rate / 12);
    g_music_envelope_count = (frame_count + window_frames - 1) / window_frames;
    if (g_music_envelope_count == 0 ||
        g_music_envelope_count > SIZE_MAX / sizeof(float)) {
        return NO;
    }
    g_music_envelope = (float*)calloc(g_music_envelope_count, sizeof(float));
    if (!g_music_envelope) return NO;

    float maximum = 0.0f;
    for (size_t bin = 0; bin < g_music_envelope_count; ++bin) {
        size_t start = bin * window_frames;
        size_t end = MIN(frame_count, start + window_frames);
        double sum = 0.0;
        for (size_t frame = start; frame < end; ++frame) {
            for (int channel = 0; channel < channels; ++channel) {
                float sample = (float)samples[frame * (size_t)channels +
                                              (size_t)channel] / 32768.0f;
                sum += (double)sample * sample;
            }
        }
        size_t value_count = (end - start) * (size_t)channels;
        float rms = value_count
            ? (float)sqrt(sum / (double)value_count)
            : 0.0f;
        g_music_envelope[bin] = rms;
        if (rms > maximum) maximum = rms;
    }
    if (maximum > 0.0001f) {
        for (size_t i = 0; i < g_music_envelope_count; ++i) {
            g_music_envelope[i] /= maximum;
        }
    }
    g_envelope_interval = (double)window_frames / (double)sample_rate;
    g_music_duration = (double)frame_count / (double)sample_rate;
    return YES;
}

bool night_audio_platform_play_ogg(const uint8_t* data, size_t size,
                                   float volume, bool loop, bool music_haptics) {
    if (!data || size == 0 || size > (size_t)INT_MAX) {
        fprintf(stderr, "[NightFramework] iOS OGG playback received invalid asset data.\n");
        return false;
    }
    stop_audio();

    int channels = 0;
    int sample_rate = 0;
    short* decoded = NULL;
    int frames = stb_vorbis_decode_memory(data, (int)size, &channels,
                                          &sample_rate, &decoded);
    if (frames <= 0 || !decoded || sample_rate <= 0 ||
        channels < 1 || channels > 2 ||
        (uint64_t)frames > UINT32_MAX) {
        free(decoded);
        fprintf(stderr, "[NightFramework] iOS could not decode this OGG Vorbis asset.\n");
        return false;
    }

    AVAudioSession* session = [AVAudioSession sharedInstance];
    NSError* error = nil;
    if (![session setCategory:AVAudioSessionCategoryPlayback
                         mode:AVAudioSessionModeDefault
                      options:AVAudioSessionCategoryOptionMixWithOthers
                        error:&error] ||
        ![session setActive:YES error:&error]) {
        report_audio_error("audio session setup", error);
        free(decoded);
        return false;
    }

    AVAudioFormat* format = [[AVAudioFormat alloc]
        initWithCommonFormat:AVAudioPCMFormatFloat32
                  sampleRate:(double)sample_rate
                    channels:(AVAudioChannelCount)channels
                 interleaved:NO];
    AVAudioPCMBuffer* buffer = format
        ? [[AVAudioPCMBuffer alloc] initWithPCMFormat:format
                                       frameCapacity:(AVAudioFrameCount)frames]
        : nil;
    if (!buffer || !buffer.floatChannelData) {
        fprintf(stderr, "[NightFramework] iOS could not allocate the decoded OGG buffer.\n");
        free(decoded);
        return false;
    }
    buffer.frameLength = (AVAudioFrameCount)frames;
    for (int channel = 0; channel < channels; ++channel) {
        float* output = buffer.floatChannelData[channel];
        for (int frame = 0; frame < frames; ++frame) {
            output[frame] = (float)decoded[(size_t)frame * (size_t)channels +
                                           (size_t)channel] / 32768.0f;
        }
    }
    if (music_haptics && !build_music_envelope(
            decoded, (size_t)frames, channels, sample_rate)) {
        release_music_envelope();
        music_haptics = false;
        fprintf(stderr, "[NightFramework] Could not allocate the music haptics envelope; playing without haptics.\n");
    }
    free(decoded);

    g_audio_engine = [[AVAudioEngine alloc] init];
    g_audio_player = [[AVAudioPlayerNode alloc] init];
    g_audio_buffer = buffer;
    [g_audio_engine attachNode:g_audio_player];
    [g_audio_engine connect:g_audio_player
                         to:g_audio_engine.mainMixerNode
                     format:format];
    g_audio_player.volume = volume;
    [g_audio_engine prepare];
    if (![g_audio_engine startAndReturnError:&error]) {
        report_audio_error("engine start", error);
        stop_audio();
        return false;
    }
    if (music_haptics && !prepare_haptics()) release_music_envelope();

    AVAudioPlayerNodeBufferOptions options = loop
        ? AVAudioPlayerNodeBufferLoops
        : (AVAudioPlayerNodeBufferOptions)0;
    [g_audio_player scheduleBuffer:buffer
                           atTime:nil
                          options:options
                 completionHandler:nil];
    [g_audio_player play];

    if (music_haptics && g_haptic_engine) {
        if (!g_haptics_queue) {
            g_haptics_queue = dispatch_queue_create(
                "night.audio.music-haptics", DISPATCH_QUEUE_SERIAL);
        }
        g_haptics_timer = dispatch_source_create(
            DISPATCH_SOURCE_TYPE_TIMER, 0, 0, g_haptics_queue);
        if (g_haptics_timer) {
            dispatch_source_set_timer(g_haptics_timer, DISPATCH_TIME_NOW,
                                      NSEC_PER_MSEC * 80,
                                      NSEC_PER_MSEC * 10);
            dispatch_source_set_event_handler(g_haptics_timer, ^{
                update_music_haptics();
            });
            dispatch_resume(g_haptics_timer);
        }
    }
    return true;
}

void night_audio_platform_stop(void) {
    stop_audio();
}

void night_audio_platform_pause(void) {
    [g_audio_player pause];
}

void night_audio_platform_resume(void) {
    if (!g_audio_engine || !g_audio_player) return;
    NSError* error = nil;
    if (!g_audio_engine.isRunning &&
        ![g_audio_engine startAndReturnError:&error]) {
        report_audio_error("engine resume", error);
        return;
    }
    [g_audio_player play];
}

bool night_audio_platform_is_playing(void) {
    return g_audio_player.isPlaying;
}

void night_audio_platform_set_volume(float volume) {
    g_audio_player.volume = volume;
}

void night_audio_platform_shutdown(void) {
    stop_audio();
}

#else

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
