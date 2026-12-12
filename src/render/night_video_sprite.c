#include "night_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mfidl.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfreadwrite.h>
#include <mmsystem.h>
#include <propvarutil.h>
#include <wchar.h>

#define NIGHT_VIDEO_UNITS_PER_SECOND 10000000LL
#define NIGHT_VIDEO_MAX_DIMENSION 8192

#define NIGHT_VIDEO_RELEASE(object) \
    do { if (object) { (object)->lpVtbl->Release(object); (object) = NULL; } } while (0)

struct NightVideoSprite {
    NightSprite* image;
    IMFSourceReader* reader;
    wchar_t* temporary_path;
    uint8_t* frame_pixels;
    uint8_t* audio_samples;
    size_t frame_bytes;
    size_t audio_sample_bytes;
    size_t audio_sample_capacity;
    int32_t frame_width;
    int32_t frame_height;
    LONG frame_stride;
    uint32_t audio_sample_rate;
    uint32_t audio_byte_rate;
    uint32_t audio_block_align;
    HWAVEOUT audio_output;
    WAVEHDR audio_header;
    uint64_t audio_start_offset;
    double duration;
    double time;
    double displayed_time;
    double pending_time;
    float width;
    float height;
    bool has_pending_frame;
    bool loop;
    bool com_initialized;
    bool media_foundation_started;
    bool audio_header_prepared;
    bool audio_playing;
    NightVideoSpriteStatus status;
    char error[256];
};

static void night_video_set_error(NightVideoSprite* sprite,
                                  const char* message, HRESULT result) {
    if (!sprite) return;
    if (result == S_OK) {
        snprintf(sprite->error, sizeof(sprite->error), "%s", message);
    } else {
        snprintf(sprite->error, sizeof(sprite->error), "%s (0x%08lx)",
                 message, (unsigned long)result);
    }
    sprite->status = NIGHT_VIDEO_SPRITE_ERROR;
    fprintf(stderr, "[NightFramework] Video: %s\n", sprite->error);
}

static void night_video_audio_stop(NightVideoSprite* sprite) {
    if (!sprite) return;
    if (sprite->audio_output) {
        waveOutReset(sprite->audio_output);
        if (sprite->audio_header_prepared) {
            MMRESULT result = waveOutUnprepareHeader(
                sprite->audio_output, &sprite->audio_header,
                sizeof(sprite->audio_header));
            if (result != MMSYSERR_NOERROR) {
                fprintf(stderr, "[NightFramework] Video audio: "
                        "could not unprepare playback buffer (%u).\n",
                        (unsigned)result);
            } else {
                sprite->audio_header_prepared = false;
            }
        }
        MMRESULT result = waveOutClose(sprite->audio_output);
        if (result != MMSYSERR_NOERROR) {
            fprintf(stderr, "[NightFramework] Video audio: "
                    "could not close output device (%u).\n",
                    (unsigned)result);
        } else {
            sprite->audio_output = NULL;
        }
    }
    sprite->audio_playing = false;
    sprite->audio_start_offset = 0;
    memset(&sprite->audio_header, 0, sizeof(sprite->audio_header));
}

static bool night_video_audio_start(NightVideoSprite* sprite, double seconds) {
    if (!sprite || !sprite->audio_samples || !sprite->audio_sample_bytes ||
        !sprite->audio_sample_rate || !sprite->audio_block_align ||
        !isfinite(seconds) || seconds < 0.0) {
        if (sprite) {
            night_video_set_error(sprite, "video audio is not ready to play", S_OK);
        }
        return false;
    }

    night_video_audio_stop(sprite);
    double offset_value = seconds * sprite->audio_byte_rate;
    if (offset_value >= (double)sprite->audio_sample_bytes) return true;
    uint64_t offset = (uint64_t)offset_value;
    offset -= offset % sprite->audio_block_align;
    if (offset >= sprite->audio_sample_bytes) return true;

    WAVEFORMATEX format;
    memset(&format, 0, sizeof(format));
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = (WORD)(sprite->audio_block_align / 2u);
    format.nSamplesPerSec = sprite->audio_sample_rate;
    format.nAvgBytesPerSec = sprite->audio_byte_rate;
    format.nBlockAlign = (WORD)sprite->audio_block_align;
    format.wBitsPerSample = 16;

    MMRESULT result = waveOutOpen(
        &sprite->audio_output, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL);
    if (result != MMSYSERR_NOERROR) {
        sprite->audio_output = NULL;
        night_video_set_error(sprite, "could not open the Windows audio device",
                              HRESULT_FROM_WIN32(result));
        return false;
    }

    memset(&sprite->audio_header, 0, sizeof(sprite->audio_header));
    sprite->audio_header.lpData =
        (LPSTR)(sprite->audio_samples + (size_t)offset);
    sprite->audio_header.dwBufferLength =
        (DWORD)(sprite->audio_sample_bytes - (size_t)offset);
    result = waveOutPrepareHeader(
        sprite->audio_output, &sprite->audio_header,
        sizeof(sprite->audio_header));
    if (result == MMSYSERR_NOERROR) {
        sprite->audio_header_prepared = true;
        result = waveOutWrite(
            sprite->audio_output, &sprite->audio_header,
            sizeof(sprite->audio_header));
    }
    if (result != MMSYSERR_NOERROR) {
        night_video_audio_stop(sprite);
        night_video_set_error(sprite, "could not start video audio playback",
                              HRESULT_FROM_WIN32(result));
        return false;
    }

    sprite->audio_start_offset = offset;
    sprite->audio_playing = true;
    return true;
}

static double night_video_audio_position(NightVideoSprite* sprite) {
    if (!sprite || !sprite->audio_playing || !sprite->audio_output) return -1.0;
    if ((sprite->audio_header.dwFlags & WHDR_DONE) != 0) {
        sprite->audio_playing = false;
        return (double)sprite->audio_sample_bytes / sprite->audio_byte_rate;
    }

    MMTIME position;
    memset(&position, 0, sizeof(position));
    position.wType = TIME_BYTES;
    MMRESULT result = waveOutGetPosition(
        sprite->audio_output, &position, sizeof(position));
    if (result != MMSYSERR_NOERROR || position.wType != TIME_BYTES) {
        night_video_set_error(sprite, "could not read video audio playback position",
                              HRESULT_FROM_WIN32(result));
        night_video_audio_stop(sprite);
        return -1.0;
    }

    uint64_t byte_position = sprite->audio_start_offset + position.u.cb;
    if (byte_position > sprite->audio_sample_bytes) {
        byte_position = sprite->audio_sample_bytes;
    }
    return (double)byte_position / sprite->audio_byte_rate;
}

static bool night_video_audio_append(NightVideoSprite* sprite,
                                     const BYTE* data, DWORD size) {
    if (!size) return true;
    if ((size_t)size > UINT32_MAX - sprite->audio_sample_bytes) {
        night_video_set_error(sprite, "decoded video audio is too large", S_OK);
        return false;
    }
    size_t required = sprite->audio_sample_bytes + (size_t)size;
    if (required > sprite->audio_sample_capacity) {
        size_t capacity = sprite->audio_sample_capacity
            ? sprite->audio_sample_capacity : 65536;
        while (capacity < required) {
            if (capacity > UINT32_MAX / 2u) {
                capacity = UINT32_MAX;
                break;
            }
            capacity *= 2;
        }
        uint8_t* samples = (uint8_t*)realloc(sprite->audio_samples, capacity);
        if (!samples) {
            night_video_set_error(sprite, "could not allocate decoded video audio",
                                  E_OUTOFMEMORY);
            return false;
        }
        sprite->audio_samples = samples;
        sprite->audio_sample_capacity = capacity;
    }
    memcpy(sprite->audio_samples + sprite->audio_sample_bytes, data, size);
    sprite->audio_sample_bytes = required;
    return true;
}

static bool night_video_decode_audio(NightVideoSprite* sprite) {
    IMFSourceReader* reader = NULL;
    IMFMediaType* native_type = NULL;
    IMFMediaType* audio_type = NULL;
    IMFMediaType* current_type = NULL;
    HRESULT result = MFCreateSourceReaderFromURL(
        sprite->temporary_path, NULL, &reader);
    if (SUCCEEDED(result)) {
        result = IMFSourceReader_SetStreamSelection(
            reader, MF_SOURCE_READER_ALL_STREAMS, FALSE);
    }
    if (SUCCEEDED(result)) {
        result = IMFSourceReader_SetStreamSelection(
            reader, MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE);
    }
    if (result == MF_E_INVALIDSTREAMNUMBER) {
        NIGHT_VIDEO_RELEASE(reader);
        fprintf(stderr, "[NightFramework] Video: no audio track; "
                "playing video silently.\n");
        return true;
    }
    if (SUCCEEDED(result)) {
        result = IMFSourceReader_GetNativeMediaType(
            reader, MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, &native_type);
    }
    if (result == MF_E_INVALIDSTREAMNUMBER) {
        NIGHT_VIDEO_RELEASE(reader);
        fprintf(stderr, "[NightFramework] Video: no audio track; "
                "playing video silently.\n");
        return true;
    }

    UINT32 channels = 0;
    UINT32 sample_rate = 0;
    if (SUCCEEDED(result)) {
        result = IMFMediaType_GetUINT32(
            native_type, &MF_MT_AUDIO_NUM_CHANNELS, &channels);
    }
    if (SUCCEEDED(result)) {
        result = IMFMediaType_GetUINT32(
            native_type, &MF_MT_AUDIO_SAMPLES_PER_SECOND, &sample_rate);
    }

    uint64_t block_align = (uint64_t)channels * sizeof(int16_t);
    uint64_t byte_rate = block_align * sample_rate;
    if (SUCCEEDED(result) &&
        (!channels || !sample_rate || block_align > UINT16_MAX ||
         byte_rate > UINT32_MAX)) {
        result = MF_E_INVALIDMEDIATYPE;
    }
    if (SUCCEEDED(result)) result = MFCreateMediaType(&audio_type);
    if (SUCCEEDED(result)) {
        result = IMFMediaType_SetGUID(
            audio_type, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
    }
    if (SUCCEEDED(result)) {
        result = IMFMediaType_SetGUID(
            audio_type, &MF_MT_SUBTYPE, &MFAudioFormat_PCM);
    }
    if (SUCCEEDED(result)) {
        result = IMFMediaType_SetUINT32(
            audio_type, &MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    }
    if (SUCCEEDED(result)) {
        result = IMFMediaType_SetUINT32(
            audio_type, &MF_MT_AUDIO_NUM_CHANNELS, channels);
    }
    if (SUCCEEDED(result)) {
        result = IMFMediaType_SetUINT32(
            audio_type, &MF_MT_AUDIO_SAMPLES_PER_SECOND, sample_rate);
    }
    if (SUCCEEDED(result)) {
        result = IMFMediaType_SetUINT32(
            audio_type, &MF_MT_AUDIO_BLOCK_ALIGNMENT, (UINT32)block_align);
    }
    if (SUCCEEDED(result)) {
        result = IMFMediaType_SetUINT32(
            audio_type, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (UINT32)byte_rate);
    }
    if (SUCCEEDED(result)) {
        result = IMFSourceReader_SetCurrentMediaType(
            reader, MF_SOURCE_READER_FIRST_AUDIO_STREAM, NULL, audio_type);
    }
    if (SUCCEEDED(result)) {
        result = IMFSourceReader_GetCurrentMediaType(
            reader, MF_SOURCE_READER_FIRST_AUDIO_STREAM, &current_type);
    }
    if (SUCCEEDED(result)) {
        result = IMFMediaType_GetUINT32(
            current_type, &MF_MT_AUDIO_NUM_CHANNELS, &channels);
    }
    if (SUCCEEDED(result)) {
        result = IMFMediaType_GetUINT32(
            current_type, &MF_MT_AUDIO_SAMPLES_PER_SECOND, &sample_rate);
    }
    if (SUCCEEDED(result) &&
        (!channels || !sample_rate ||
         (uint64_t)channels * 2u > UINT16_MAX ||
         (uint64_t)sample_rate * (uint64_t)channels * 2u > UINT32_MAX)) {
        result = MF_E_INVALIDMEDIATYPE;
    }
    if (SUCCEEDED(result)) {
        sprite->audio_sample_rate = sample_rate;
        sprite->audio_block_align = channels * 2u;
        sprite->audio_byte_rate = sample_rate * sprite->audio_block_align;
    }

    bool end_of_stream = false;
    while (SUCCEEDED(result) && !end_of_stream) {
        DWORD flags = 0;
        DWORD stream_index = 0;
        LONGLONG timestamp = 0;
        IMFSample* sample = NULL;
        result = IMFSourceReader_ReadSample(
            reader, MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0,
            &stream_index, &flags, &timestamp, &sample);
        if (FAILED(result)) {
            NIGHT_VIDEO_RELEASE(sample);
            break;
        }
        if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
            end_of_stream = true;
        }
        if (sample) {
            IMFMediaBuffer* buffer = NULL;
            BYTE* sample_data = NULL;
            DWORD maximum_length = 0;
            DWORD current_length = 0;
            result = IMFSample_ConvertToContiguousBuffer(sample, &buffer);
            if (SUCCEEDED(result)) {
                result = IMFMediaBuffer_Lock(
                    buffer, &sample_data, &maximum_length, &current_length);
            }
            if (SUCCEEDED(result) &&
                !night_video_audio_append(sprite, sample_data, current_length)) {
                result = E_OUTOFMEMORY;
            }
            if (sample_data) IMFMediaBuffer_Unlock(buffer);
            NIGHT_VIDEO_RELEASE(buffer);
            NIGHT_VIDEO_RELEASE(sample);
        }
    }

    if (SUCCEEDED(result) &&
        (!sprite->audio_sample_bytes ||
         sprite->audio_sample_bytes % sprite->audio_block_align != 0)) {
        result = MF_E_INVALIDMEDIATYPE;
    }
    NIGHT_VIDEO_RELEASE(current_type);
    NIGHT_VIDEO_RELEASE(audio_type);
    NIGHT_VIDEO_RELEASE(native_type);
    NIGHT_VIDEO_RELEASE(reader);

    if (FAILED(result)) {
        night_video_set_error(sprite, "could not decode the video audio track", result);
        return false;
    }
    return true;
}

static void night_video_release_decoder(NightVideoSprite* sprite) {
    if (!sprite) return;
    night_video_audio_stop(sprite);
    NIGHT_VIDEO_RELEASE(sprite->reader);
    if (sprite->media_foundation_started) {
        MFShutdown();
        sprite->media_foundation_started = false;
    }
    if (sprite->com_initialized) {
        CoUninitialize();
        sprite->com_initialized = false;
    }
    if (sprite->temporary_path) {
        DeleteFileW(sprite->temporary_path);
        free(sprite->temporary_path);
        sprite->temporary_path = NULL;
    }
    free(sprite->frame_pixels);
    sprite->frame_pixels = NULL;
    sprite->frame_bytes = 0;
    free(sprite->audio_samples);
    sprite->audio_samples = NULL;
    sprite->audio_sample_bytes = 0;
    sprite->audio_sample_capacity = 0;
    sprite->audio_sample_rate = 0;
    sprite->audio_byte_rate = 0;
    sprite->audio_block_align = 0;
    sprite->has_pending_frame = false;
}

static bool night_video_write_temporary_asset(NightVideoSprite* sprite,
                                               const char* asset_path) {
    const uint8_t* asset_data = NULL;
    size_t asset_size = 0;
    if (!night_asset_read(asset_path, &asset_data, &asset_size) ||
        asset_size == 0 || asset_size > UINT32_MAX) {
        night_video_set_error(sprite, "could not read the packed video asset", S_OK);
        return false;
    }

    wchar_t temporary_directory[MAX_PATH];
    DWORD directory_length = GetTempPathW(MAX_PATH, temporary_directory);
    if (directory_length == 0 || directory_length >= MAX_PATH) {
        night_video_set_error(sprite, "could not resolve the temporary directory",
                              HRESULT_FROM_WIN32(GetLastError()));
        return false;
    }

    HANDLE file = INVALID_HANDLE_VALUE;
    wchar_t path[MAX_PATH];
    for (unsigned attempt = 0; attempt < 16; ++attempt) {
        int written = swprintf_s(
            path, MAX_PATH, L"%sNightVideo-%lu-%lu-%u.mp4",
            temporary_directory, (unsigned long)GetCurrentProcessId(),
            (unsigned long)GetTickCount(), attempt);
        if (written < 0 || written >= MAX_PATH) {
            night_video_set_error(sprite, "temporary video path is too long", S_OK);
            return false;
        }
        file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                           FILE_ATTRIBUTE_TEMPORARY, NULL);
        if (file != INVALID_HANDLE_VALUE) break;
        if (GetLastError() != ERROR_FILE_EXISTS &&
            GetLastError() != ERROR_ALREADY_EXISTS) {
            night_video_set_error(sprite, "could not create a temporary video file",
                                  HRESULT_FROM_WIN32(GetLastError()));
            return false;
        }
    }
    if (file == INVALID_HANDLE_VALUE) {
        night_video_set_error(sprite, "could not allocate a temporary video file", S_OK);
        return false;
    }

    size_t offset = 0;
    bool success = true;
    while (offset < asset_size) {
        DWORD chunk = (DWORD)((asset_size - offset) > UINT32_MAX
            ? UINT32_MAX : asset_size - offset);
        DWORD written = 0;
        if (!WriteFile(file, asset_data + offset, chunk, &written, NULL) ||
            written == 0) {
            success = false;
            break;
        }
        offset += written;
    }
    if (!CloseHandle(file)) success = false;
    if (!success || offset != asset_size) {
        DeleteFileW(path);
        night_video_set_error(sprite, "could not write the temporary video file",
                              HRESULT_FROM_WIN32(GetLastError()));
        return false;
    }

    size_t path_length = wcslen(path);
    sprite->temporary_path = (wchar_t*)malloc((path_length + 1) * sizeof(wchar_t));
    if (!sprite->temporary_path) {
        DeleteFileW(path);
        night_video_set_error(sprite, "could not allocate the temporary path", S_OK);
        return false;
    }
    memcpy(sprite->temporary_path, path, (path_length + 1) * sizeof(wchar_t));
    return true;
}

static bool night_video_read_frame(NightVideoSprite* sprite) {
    if (!sprite || !sprite->reader) return false;
    for (;;) {
        DWORD stream_index = 0;
        DWORD flags = 0;
        LONGLONG timestamp = 0;
        IMFSample* sample = NULL;
        HRESULT result = IMFSourceReader_ReadSample(
            sprite->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0,
            &stream_index, &flags, &timestamp, &sample);
        if (FAILED(result)) {
            NIGHT_VIDEO_RELEASE(sample);
            night_video_set_error(sprite, "could not decode a video frame", result);
            return false;
        }
        if ((flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0) {
            NIGHT_VIDEO_RELEASE(sample);
            sprite->has_pending_frame = false;
            return false;
        }
        if (!sample) continue;

        IMFMediaBuffer* buffer = NULL;
        BYTE* source_pixels = NULL;
        DWORD maximum_length = 0;
        DWORD current_length = 0;
        result = IMFSample_ConvertToContiguousBuffer(sample, &buffer);
        if (SUCCEEDED(result)) {
            result = IMFMediaBuffer_Lock(
                buffer, &source_pixels, &maximum_length, &current_length);
        }
        if (FAILED(result)) {
            NIGHT_VIDEO_RELEASE(buffer);
            NIGHT_VIDEO_RELEASE(sample);
            night_video_set_error(sprite, "could not access a decoded video frame",
                                  result);
            return false;
        }

        uint32_t row_stride = sprite->frame_stride < 0
            ? (uint32_t)(-(int64_t)sprite->frame_stride)
            : (uint32_t)sprite->frame_stride;
        size_t required_length = (size_t)row_stride * (size_t)sprite->frame_height;
        if (row_stride < (uint32_t)sprite->frame_width * 4u ||
            required_length > current_length || !source_pixels) {
            IMFMediaBuffer_Unlock(buffer);
            NIGHT_VIDEO_RELEASE(buffer);
            NIGHT_VIDEO_RELEASE(sample);
            night_video_set_error(sprite, "decoded video frame has an invalid layout",
                                  S_OK);
            return false;
        }

        for (int32_t y = 0; y < sprite->frame_height; ++y) {
            int32_t source_y = sprite->frame_stride < 0
                ? sprite->frame_height - 1 - y : y;
            const uint8_t* source_row =
                source_pixels + (size_t)source_y * row_stride;
            uint8_t* destination_row =
                sprite->frame_pixels + (size_t)y * (size_t)sprite->frame_width * 4u;
            for (int32_t x = 0; x < sprite->frame_width; ++x) {
                destination_row[x * 4] = source_row[x * 4 + 2];
                destination_row[x * 4 + 1] = source_row[x * 4 + 1];
                destination_row[x * 4 + 2] = source_row[x * 4];
                destination_row[x * 4 + 3] = 255;
            }
        }

        IMFMediaBuffer_Unlock(buffer);
        NIGHT_VIDEO_RELEASE(buffer);
        NIGHT_VIDEO_RELEASE(sample);
        sprite->pending_time = (double)timestamp / NIGHT_VIDEO_UNITS_PER_SECOND;
        sprite->has_pending_frame = true;
        return true;
    }
}

static bool night_video_apply_pending_frame(NightVideoSprite* sprite) {
    if (!sprite || !sprite->has_pending_frame ||
        !night_sprite_set_pixels(sprite->image, sprite->frame_pixels,
                                 sprite->frame_width, sprite->frame_height)) {
        if (sprite && sprite->status != NIGHT_VIDEO_SPRITE_ERROR) {
            night_video_set_error(sprite, "could not upload a decoded video frame",
                                  S_OK);
        }
        return false;
    }
    sprite->displayed_time = sprite->pending_time;
    sprite->has_pending_frame = false;
    return true;
}

static bool night_video_seek_reader(NightVideoSprite* sprite, double seconds) {
    PROPVARIANT position;
    PropVariantInit(&position);
    position.vt = VT_I8;
    position.hVal.QuadPart =
        (LONGLONG)(seconds * (double)NIGHT_VIDEO_UNITS_PER_SECOND);
    HRESULT result = IMFSourceReader_SetCurrentPosition(
        sprite->reader, &GUID_NULL, &position);
    PropVariantClear(&position);
    if (FAILED(result)) {
        night_video_set_error(sprite, "could not seek in the video", result);
        return false;
    }
    IMFSourceReader_Flush(sprite->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM);
    sprite->has_pending_frame = false;
    sprite->time = seconds;
    while (night_video_read_frame(sprite)) {
        if (sprite->pending_time > seconds) break;
        if (!night_video_apply_pending_frame(sprite)) return false;
    }
    if (sprite->status == NIGHT_VIDEO_SPRITE_ERROR) return false;
    if (!sprite->has_pending_frame && sprite->time == 0.0) {
        night_video_set_error(sprite, "the video contains no decodable frames", S_OK);
        return false;
    }
    return true;
}

static bool night_video_open_reader(NightVideoSprite* sprite) {
    HRESULT result = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (SUCCEEDED(result)) {
        sprite->com_initialized = true;
    } else if (result != RPC_E_CHANGED_MODE) {
        night_video_set_error(sprite, "could not initialize COM", result);
        return false;
    }

    result = MFStartup(MF_VERSION, MFSTARTUP_FULL);
    if (FAILED(result)) {
        night_video_set_error(sprite, "could not initialize Media Foundation", result);
        return false;
    }
    sprite->media_foundation_started = true;

    IMFAttributes* attributes = NULL;
    IMFMediaType* media_type = NULL;
    IMFMediaType* current_type = NULL;
    result = MFCreateAttributes(&attributes, 1);
    if (SUCCEEDED(result)) {
        result = IMFAttributes_SetUINT32(
            attributes, &MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    }
    if (SUCCEEDED(result)) {
        result = MFCreateSourceReaderFromURL(
            sprite->temporary_path, attributes, &sprite->reader);
    }
    if (SUCCEEDED(result)) {
        result = IMFSourceReader_SetStreamSelection(
            sprite->reader, MF_SOURCE_READER_ALL_STREAMS, FALSE);
    }
    if (SUCCEEDED(result)) {
        result = IMFSourceReader_SetStreamSelection(
            sprite->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
    }
    if (SUCCEEDED(result)) result = MFCreateMediaType(&media_type);
    if (SUCCEEDED(result)) {
        result = IMFMediaType_SetGUID(media_type, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
    }
    if (SUCCEEDED(result)) {
        result = IMFMediaType_SetGUID(media_type, &MF_MT_SUBTYPE, &MFVideoFormat_RGB32);
    }
    if (SUCCEEDED(result)) {
        result = IMFSourceReader_SetCurrentMediaType(
            sprite->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, media_type);
    }
    if (SUCCEEDED(result)) {
        result = IMFSourceReader_GetCurrentMediaType(
            sprite->reader, MF_SOURCE_READER_FIRST_VIDEO_STREAM, &current_type);
    }

    UINT32 width = 0;
    UINT32 height = 0;
    UINT64 frame_size = 0;
    UINT32 stride_value = 0;
    if (SUCCEEDED(result)) {
        result = IMFMediaType_GetUINT64(
            current_type, &MF_MT_FRAME_SIZE, &frame_size);
        if (SUCCEEDED(result)) {
            width = (UINT32)(frame_size >> 32);
            height = (UINT32)(frame_size & UINT32_MAX);
        }
    }
    if (SUCCEEDED(result) && width > 0 && height > 0 &&
        width <= NIGHT_VIDEO_MAX_DIMENSION && height <= NIGHT_VIDEO_MAX_DIMENSION) {
        HRESULT stride_result = IMFMediaType_GetUINT32(
            current_type, &MF_MT_DEFAULT_STRIDE, &stride_value);
        if (SUCCEEDED(stride_result)) {
            sprite->frame_stride = (LONG)stride_value;
        } else {
            sprite->frame_stride = (LONG)(width * 4u);
        }
        sprite->frame_width = (int32_t)width;
        sprite->frame_height = (int32_t)height;
        sprite->frame_bytes = (size_t)width * (size_t)height * 4u;
        if (sprite->frame_bytes > UINT32_MAX ||
            (size_t)(sprite->frame_stride < 0
                ? -(int64_t)sprite->frame_stride : sprite->frame_stride) *
                (size_t)height > UINT32_MAX) {
            result = E_OUTOFMEMORY;
        } else {
            sprite->frame_pixels = (uint8_t*)malloc(sprite->frame_bytes);
            if (!sprite->frame_pixels) result = E_OUTOFMEMORY;
        }
    } else if (SUCCEEDED(result)) {
        result = MF_E_INVALIDMEDIATYPE;
    }

    PROPVARIANT duration;
    PropVariantInit(&duration);
    if (SUCCEEDED(result) && SUCCEEDED(IMFSourceReader_GetPresentationAttribute(
            sprite->reader, MF_SOURCE_READER_MEDIASOURCE, &MF_PD_DURATION, &duration))) {
        if (duration.vt == VT_UI8) {
            sprite->duration =
                (double)duration.uhVal.QuadPart / NIGHT_VIDEO_UNITS_PER_SECOND;
        } else if (duration.vt == VT_I8) {
            sprite->duration =
                (double)duration.hVal.QuadPart / NIGHT_VIDEO_UNITS_PER_SECOND;
        }
    }
    PropVariantClear(&duration);

    NIGHT_VIDEO_RELEASE(current_type);
    NIGHT_VIDEO_RELEASE(media_type);
    NIGHT_VIDEO_RELEASE(attributes);
    if (FAILED(result)) {
        night_video_set_error(sprite, "could not configure the video decoder", result);
        return false;
    }
    sprite->status = NIGHT_VIDEO_SPRITE_READY;
    return night_video_seek_reader(sprite, 0.0);
}

NIGHT_API NightVideoSprite* night_video_sprite_create(void) {
    NightVideoSprite* sprite =
        (NightVideoSprite*)calloc(1, sizeof(NightVideoSprite));
    if (!sprite) return NULL;
    sprite->image = night_sprite_create();
    if (!sprite->image) {
        free(sprite);
        return NULL;
    }
    sprite->status = NIGHT_VIDEO_SPRITE_EMPTY;
    return sprite;
}

NIGHT_API void night_video_sprite_destroy(NightVideoSprite* sprite) {
    if (!sprite) return;
    night_video_release_decoder(sprite);
    night_sprite_destroy(sprite->image);
    free(sprite);
}

NIGHT_API bool night_video_sprite_load(NightVideoSprite* sprite,
                                       const char* asset_path) {
    if (!sprite || !asset_path || !asset_path[0]) return false;
    night_video_release_decoder(sprite);
    sprite->duration = 0.0;
    sprite->time = 0.0;
    sprite->error[0] = '\0';
    sprite->status = NIGHT_VIDEO_SPRITE_EMPTY;
    if (!night_video_write_temporary_asset(sprite, asset_path)) return false;
    if (!night_video_open_reader(sprite)) {
        night_video_release_decoder(sprite);
        return false;
    }
    if (!night_video_decode_audio(sprite)) {
        night_video_release_decoder(sprite);
        return false;
    }
    return true;
}

NIGHT_API bool night_video_sprite_play(NightVideoSprite* sprite, bool loop) {
    if (!sprite || (sprite->status != NIGHT_VIDEO_SPRITE_READY &&
                    sprite->status != NIGHT_VIDEO_SPRITE_PAUSED &&
                    sprite->status != NIGHT_VIDEO_SPRITE_ENDED)) {
        return false;
    }
    if (sprite->status == NIGHT_VIDEO_SPRITE_ENDED &&
        !night_video_seek_reader(sprite, 0.0)) {
        return false;
    }
    if (sprite->audio_sample_bytes &&
        !night_video_audio_start(sprite, sprite->time)) {
        return false;
    }
    sprite->loop = loop;
    sprite->status = NIGHT_VIDEO_SPRITE_PLAYING;
    return true;
}

NIGHT_API void night_video_sprite_pause(NightVideoSprite* sprite) {
    if (sprite && sprite->status == NIGHT_VIDEO_SPRITE_PLAYING) {
        if (sprite->audio_output) {
            MMRESULT result = waveOutPause(sprite->audio_output);
            if (result != MMSYSERR_NOERROR) {
                night_video_set_error(sprite, "could not pause video audio",
                                      HRESULT_FROM_WIN32(result));
                return;
            }
        }
        sprite->status = NIGHT_VIDEO_SPRITE_PAUSED;
    }
}

NIGHT_API void night_video_sprite_resume(NightVideoSprite* sprite) {
    if (sprite && sprite->status == NIGHT_VIDEO_SPRITE_PAUSED) {
        if (sprite->audio_output) {
            MMRESULT result = waveOutRestart(sprite->audio_output);
            if (result != MMSYSERR_NOERROR) {
                night_video_set_error(sprite, "could not resume video audio",
                                      HRESULT_FROM_WIN32(result));
                return;
            }
        }
        sprite->status = NIGHT_VIDEO_SPRITE_PLAYING;
    }
}

NIGHT_API void night_video_sprite_stop(NightVideoSprite* sprite) {
    if (!sprite || !sprite->reader) return;
    night_video_audio_stop(sprite);
    if (night_video_seek_reader(sprite, 0.0)) {
        sprite->status = NIGHT_VIDEO_SPRITE_READY;
    }
}

NIGHT_API bool night_video_sprite_seek(NightVideoSprite* sprite, double seconds) {
    if (!sprite || !sprite->reader || !isfinite(seconds) || seconds < 0.0 ||
        (sprite->duration > 0.0 && seconds > sprite->duration)) {
        return false;
    }
    bool was_playing = sprite->status == NIGHT_VIDEO_SPRITE_PLAYING;
    night_video_audio_stop(sprite);
    if (!night_video_seek_reader(sprite, seconds)) return false;
    if (was_playing && sprite->audio_sample_bytes &&
        !night_video_audio_start(sprite, sprite->time)) {
        return false;
    }
    sprite->status = was_playing
        ? NIGHT_VIDEO_SPRITE_PLAYING : NIGHT_VIDEO_SPRITE_READY;
    return true;
}

NIGHT_API void night_video_sprite_update(NightVideoSprite* sprite,
                                         float delta_time) {
    if (!sprite || sprite->status != NIGHT_VIDEO_SPRITE_PLAYING ||
        !isfinite(delta_time) || delta_time < 0.0f) {
        return;
    }
    double audio_time = night_video_audio_position(sprite);
    if (sprite->status == NIGHT_VIDEO_SPRITE_ERROR) return;
    sprite->time = audio_time >= 0.0
        ? audio_time : sprite->time + delta_time;
    if (sprite->duration > 0.0 && sprite->time >= sprite->duration) {
        if (!sprite->loop) {
            sprite->time = sprite->duration;
            night_video_audio_stop(sprite);
            sprite->status = NIGHT_VIDEO_SPRITE_ENDED;
            return;
        }
        double remainder = fmod(sprite->time, sprite->duration);
        if (!night_video_seek_reader(sprite, remainder)) return;
        if (sprite->audio_sample_bytes &&
            !night_video_audio_start(sprite, remainder)) {
            return;
        }
        sprite->status = NIGHT_VIDEO_SPRITE_PLAYING;
    }

    while (sprite->has_pending_frame &&
           sprite->pending_time <= sprite->time + 0.000001) {
        if (!night_video_apply_pending_frame(sprite)) return;
        if (!night_video_read_frame(sprite)) {
            if (sprite->status == NIGHT_VIDEO_SPRITE_ERROR) return;
            break;
        }
    }
}

NIGHT_API void night_video_sprite_set_position(NightVideoSprite* sprite,
                                               float x, float y) {
    if (!sprite) return;
    night_sprite_set_position(sprite->image, x, y);
}

NIGHT_API bool night_video_sprite_set_size(NightVideoSprite* sprite,
                                           float width, float height) {
    if (!sprite || !isfinite(width) || !isfinite(height) ||
        width <= 0.0f || height <= 0.0f ||
        sprite->frame_width <= 0 || sprite->frame_height <= 0) {
        return false;
    }
    if (!night_sprite_set_scale(sprite->image,
            width / (float)sprite->frame_width,
            height / (float)sprite->frame_height)) {
        return false;
    }
    sprite->width = width;
    sprite->height = height;
    return true;
}

NIGHT_API void night_video_sprite_draw(const NightVideoSprite* sprite) {
    if (sprite && sprite->status != NIGHT_VIDEO_SPRITE_EMPTY &&
        sprite->status != NIGHT_VIDEO_SPRITE_ERROR) {
        night_sprite_draw(sprite->image);
    }
}

NIGHT_API NightVideoSpriteStatus
night_video_sprite_status(const NightVideoSprite* sprite) {
    return sprite ? sprite->status : NIGHT_VIDEO_SPRITE_EMPTY;
}

NIGHT_API double night_video_sprite_time(const NightVideoSprite* sprite) {
    return sprite ? sprite->time : 0.0;
}

NIGHT_API double night_video_sprite_duration(const NightVideoSprite* sprite) {
    return sprite ? sprite->duration : 0.0;
}

NIGHT_API const char* night_video_sprite_error(const NightVideoSprite* sprite) {
    return sprite ? sprite->error : "video sprite is null";
}

#else

struct NightVideoSprite {
    NightVideoSpriteStatus status;
    char error[256];
};

NIGHT_API NightVideoSprite* night_video_sprite_create(void) {
    NightVideoSprite* sprite =
        (NightVideoSprite*)calloc(1, sizeof(NightVideoSprite));
    if (sprite) sprite->status = NIGHT_VIDEO_SPRITE_EMPTY;
    return sprite;
}

NIGHT_API void night_video_sprite_destroy(NightVideoSprite* sprite) {
    free(sprite);
}

NIGHT_API bool night_video_sprite_load(NightVideoSprite* sprite,
                                       const char* asset_path) {
    (void)asset_path;
    if (sprite) {
        snprintf(sprite->error, sizeof(sprite->error),
                 "video playback is only available on Windows");
        sprite->status = NIGHT_VIDEO_SPRITE_ERROR;
    }
    return false;
}

NIGHT_API bool night_video_sprite_play(NightVideoSprite* sprite, bool loop) {
    (void)sprite;
    (void)loop;
    return false;
}

NIGHT_API void night_video_sprite_pause(NightVideoSprite* sprite) { (void)sprite; }
NIGHT_API void night_video_sprite_resume(NightVideoSprite* sprite) { (void)sprite; }
NIGHT_API void night_video_sprite_stop(NightVideoSprite* sprite) { (void)sprite; }
NIGHT_API bool night_video_sprite_seek(NightVideoSprite* sprite, double seconds) {
    (void)sprite;
    (void)seconds;
    return false;
}
NIGHT_API void night_video_sprite_update(NightVideoSprite* sprite, float delta_time) {
    (void)sprite;
    (void)delta_time;
}
NIGHT_API void night_video_sprite_set_position(NightVideoSprite* sprite,
                                               float x, float y) {
    (void)sprite;
    (void)x;
    (void)y;
}
NIGHT_API bool night_video_sprite_set_size(NightVideoSprite* sprite,
                                           float width, float height) {
    (void)sprite;
    (void)width;
    (void)height;
    return false;
}
NIGHT_API void night_video_sprite_draw(const NightVideoSprite* sprite) {
    (void)sprite;
}
NIGHT_API NightVideoSpriteStatus
night_video_sprite_status(const NightVideoSprite* sprite) {
    return sprite ? sprite->status : NIGHT_VIDEO_SPRITE_EMPTY;
}
NIGHT_API double night_video_sprite_time(const NightVideoSprite* sprite) {
    (void)sprite;
    return 0.0;
}
NIGHT_API double night_video_sprite_duration(const NightVideoSprite* sprite) {
    (void)sprite;
    return 0.0;
}
NIGHT_API const char* night_video_sprite_error(const NightVideoSprite* sprite) {
    return sprite ? sprite->error : "video sprite is null";
}

#endif
