#define _SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include "night_internal.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Core.h>
#include <winrt/Windows.Media.Playback.h>
#include <winrt/Windows.Storage.Streams.h>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>

namespace {

using winrt::Windows::Media::Core::MediaSource;
using winrt::Windows::Media::Playback::MediaPlayer;
using winrt::Windows::Storage::Streams::DataWriter;
using winrt::Windows::Storage::Streams::InMemoryRandomAccessStream;

MediaPlayer g_player{nullptr};
InMemoryRandomAccessStream g_stream{nullptr};
bool g_apartment_initialized = false;
bool g_playing = false;

void report_error(const char* operation, const char* message) {
    fprintf(stderr, "[NightFramework] OGG %s failed: %s\n", operation, message);
}

}

extern "C" bool night_audio_platform_play_ogg(const uint8_t* data, size_t size,
                                               float volume, bool loop,
                                               bool music_haptics) {
    (void)music_haptics;
    if (!data || size == 0 || size > (std::numeric_limits<uint32_t>::max)()) {
        report_error("playback", "invalid OGG data size.");
        return false;
    }

    try {
        if (!g_apartment_initialized) {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            g_apartment_initialized = true;
        }
        if (g_player) {
            g_player.Pause();
            g_player.Source(nullptr);
        }

        g_stream = InMemoryRandomAccessStream();
        DataWriter writer(g_stream);
        writer.WriteBytes(winrt::array_view<const uint8_t>(data, data + size));
        if (writer.StoreAsync().get() != size) {
            throw std::runtime_error("could not copy the OGG asset into the playback stream.");
        }
        writer.DetachStream();
        g_stream.Seek(0);

        g_player = MediaPlayer();
        g_player.Volume(volume);
        g_player.IsLoopingEnabled(loop);
        g_player.Source(MediaSource::CreateFromStream(g_stream, L"audio/ogg"));
        g_player.Play();
        g_playing = true;
        return true;
    } catch (const winrt::hresult_error& error) {
        const std::string message = winrt::to_string(error.message());
        report_error("playback", message.c_str());
    } catch (const std::exception& error) {
        report_error("playback", error.what());
    }
    g_playing = false;
    return false;
}

extern "C" void night_audio_platform_stop(void) {
    try {
        if (g_player) {
            g_player.Pause();
            g_player.Source(nullptr);
            g_player = nullptr;
        }
        g_stream = nullptr;
    } catch (const winrt::hresult_error& error) {
        const std::string message = winrt::to_string(error.message());
        report_error("stop", message.c_str());
    }
    g_playing = false;
}

extern "C" void night_audio_platform_pause(void) {
    try {
        if (g_player) g_player.Pause();
    } catch (const winrt::hresult_error& error) {
        const std::string message = winrt::to_string(error.message());
        report_error("pause", message.c_str());
    }
    g_playing = false;
}

extern "C" void night_audio_platform_resume(void) {
    try {
        if (g_player) {
            g_player.Play();
            g_playing = true;
        }
    } catch (const winrt::hresult_error& error) {
        const std::string message = winrt::to_string(error.message());
        report_error("resume", message.c_str());
        g_playing = false;
    }
}

extern "C" bool night_audio_platform_is_playing(void) {
    return g_playing;
}

extern "C" void night_audio_platform_set_volume(float volume) {
    try {
        if (g_player) g_player.Volume(volume);
    } catch (const winrt::hresult_error& error) {
        const std::string message = winrt::to_string(error.message());
        report_error("volume update", message.c_str());
    }
}

extern "C" void night_audio_platform_shutdown(void) {
    night_audio_platform_stop();
    if (g_apartment_initialized) {
        winrt::uninit_apartment();
        g_apartment_initialized = false;
    }
}
