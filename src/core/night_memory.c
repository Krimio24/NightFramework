#include "night/night.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#elif defined(__EMSCRIPTEN__)
#include <emscripten/fetch.h>
#endif

struct NightMemory {
    uint8_t* data;
    size_t size;
    size_t reserved;
    NightMemoryStatus status;
    char error[192];
#if defined(__EMSCRIPTEN__)
    emscripten_fetch_t* fetch;
#endif
};

static size_t g_memory_limit = NIGHT_MEMORY_DEFAULT_LIMIT_BYTES;
static size_t g_memory_usage;
static size_t g_memory_reserved;

static void memory_release_data(NightMemory* memory) {
    if (memory->data) {
        free(memory->data);
        memory->data = NULL;
        g_memory_usage -= memory->size;
        memory->size = 0;
    }
}

static void memory_release_reservation(NightMemory* memory) {
    if (memory->reserved) {
        g_memory_reserved -= memory->reserved;
        memory->reserved = 0;
    }
}

static void memory_fail(NightMemory* memory, const char* message) {
    memory_release_reservation(memory);
    memory->status = NIGHT_MEMORY_FAILED;
    snprintf(memory->error, sizeof(memory->error), "%s", message);
}

static bool memory_reserve(NightMemory* memory, size_t bytes) {
    size_t other_usage = g_memory_usage + g_memory_reserved - memory->reserved;
    if (bytes > g_memory_limit || other_usage > g_memory_limit - bytes) {
        return false;
    }
    g_memory_reserved = other_usage + bytes - g_memory_usage;
    memory->reserved = bytes;
    return true;
}

static void memory_commit(NightMemory* memory, uint8_t* data, size_t size) {
    memory_release_reservation(memory);
    memory->data = data;
    memory->size = size;
    g_memory_usage += size;
    memory->status = NIGHT_MEMORY_READY;
    memory->error[0] = '\0';
}

NIGHT_API NightMemory* night_memory_create(void) {
    return (NightMemory*)calloc(1, sizeof(NightMemory));
}

NIGHT_API void night_memory_destroy(NightMemory* memory) {
    if (!memory) return;
#if defined(__EMSCRIPTEN__)
    if (memory->fetch) {
        fprintf(stderr, "[NightFramework] Wait for the NightMemory request before destroying it.\n");
        return;
    }
#endif
    memory_release_data(memory);
    free(memory);
}

#if defined(_WIN32)
static wchar_t* utf8_to_wide(const char* text) {
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, NULL, 0);
    if (count <= 0) return NULL;
    wchar_t* result = (wchar_t*)malloc((size_t)count * sizeof(wchar_t));
    if (!result || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, result, count)) {
        free(result);
        return NULL;
    }
    return result;
}

static bool memory_download_winhttp(NightMemory* memory, const char* url) {
    wchar_t* wide_url = utf8_to_wide(url);
    if (!wide_url) {
        memory_fail(memory, "URL is not valid UTF-8.");
        return false;
    }

    URL_COMPONENTS parts;
    memset(&parts, 0, sizeof(parts));
    parts.dwStructSize = sizeof(parts);
    parts.dwSchemeLength = (DWORD)-1;
    parts.dwHostNameLength = (DWORD)-1;
    parts.dwUrlPathLength = (DWORD)-1;
    parts.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(wide_url, 0, 0, &parts) ||
        (parts.nScheme != INTERNET_SCHEME_HTTP && parts.nScheme != INTERNET_SCHEME_HTTPS)) {
        free(wide_url);
        memory_fail(memory, "Only valid HTTP and HTTPS URLs are supported.");
        return false;
    }

    HINTERNET session = WinHttpOpen(L"NightFramework/0.1",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET connection = NULL;
    HINTERNET request = NULL;
    uint8_t* buffer = NULL;
    size_t size = 0;
    bool success = false;
    if (!session) goto cleanup;
    WinHttpSetTimeouts(session, 10000, 10000, 15000, 15000);
    connection = WinHttpConnect(session, parts.lpszHostName, parts.nPort, 0);
    if (!connection) goto cleanup;

    size_t path_length = (size_t)parts.dwUrlPathLength + parts.dwExtraInfoLength;
    wchar_t* path = (wchar_t*)malloc((path_length + 1) * sizeof(wchar_t));
    if (!path) goto cleanup;
    if (parts.dwUrlPathLength) {
        memcpy(path, parts.lpszUrlPath,
               (size_t)parts.dwUrlPathLength * sizeof(wchar_t));
    }
    if (parts.dwExtraInfoLength) {
        memcpy(path + parts.dwUrlPathLength, parts.lpszExtraInfo,
               (size_t)parts.dwExtraInfoLength * sizeof(wchar_t));
    }
    path[path_length] = L'\0';
    request = WinHttpOpenRequest(connection, L"GET", path, NULL,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
        parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    free(path);
    if (!request || !WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request, NULL)) goto cleanup;

    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status_code, &status_size, WINHTTP_NO_HEADER_INDEX) ||
        status_code < 200 || status_code >= 300) {
        memory_fail(memory, "The server did not return a successful HTTP status.");
        goto cleanup;
    }

    DWORD content_length = 0;
    DWORD length_size = sizeof(content_length);
    bool has_content_length = WinHttpQueryHeaders(
        request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &content_length, &length_size, WINHTTP_NO_HEADER_INDEX) != 0;
    if (has_content_length && !memory_reserve(memory, (size_t)content_length)) {
        memory_fail(memory, "Download exceeds the configured NightMemory limit.");
        goto cleanup;
    }

    size_t capacity = 0;
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available)) goto cleanup;
        if (!available) break;
        if ((size_t)available > SIZE_MAX - size) {
            memory_fail(memory, "Download exceeds the configured NightMemory limit.");
            goto cleanup;
        }
        size_t needed = size + (size_t)available;
        size_t grown_capacity = capacity > needed ? capacity : needed;
        if ((!has_content_length || grown_capacity > memory->reserved) &&
            !memory_reserve(memory, grown_capacity)) {
            memory_fail(memory, "Download exceeds the configured NightMemory limit.");
            goto cleanup;
        }
        uint8_t* grown = (uint8_t*)realloc(buffer, grown_capacity);
        if (!grown) {
            memory_fail(memory, "Not enough memory for the download.");
            goto cleanup;
        }
        buffer = grown;
        capacity = grown_capacity;
        DWORD received = 0;
        if (!WinHttpReadData(request, buffer + size, available, &received)) goto cleanup;
        if (!received) break;
        size += (size_t)received;
    }
    success = true;

cleanup:
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    free(wide_url);
    if (success) {
        memory_commit(memory, buffer, size);
    } else {
        free(buffer);
        if (memory->status != NIGHT_MEMORY_FAILED) {
            memory_fail(memory, "HTTP download failed.");
        }
    }
    return success;
}
#elif defined(__EMSCRIPTEN__)
static void memory_fetch_success(emscripten_fetch_t* fetch) {
    NightMemory* memory = (NightMemory*)fetch->userData;
    if (!memory) {
        emscripten_fetch_close(fetch);
        return;
    }
    memory->fetch = NULL;
    if ((uint64_t)fetch->numBytes > SIZE_MAX ||
        !memory_reserve(memory, (size_t)fetch->numBytes)) {
        memory_fail(memory, "Download exceeds the configured NightMemory limit.");
    } else {
        uint8_t* data = (uint8_t*)fetch->data;
        size_t size = (size_t)fetch->numBytes;
        fetch->data = NULL;
        memory_commit(memory, data, size);
    }
    emscripten_fetch_close(fetch);
}

static void memory_fetch_error(emscripten_fetch_t* fetch) {
    NightMemory* memory = (NightMemory*)fetch->userData;
    if (memory) {
        memory->fetch = NULL;
        memory_fail(memory, "Browser fetch failed. Check the URL, network, and CORS policy.");
    }
    emscripten_fetch_close(fetch);
}

static void memory_fetch_progress(emscripten_fetch_t* fetch) {
    NightMemory* memory = (NightMemory*)fetch->userData;
    if (memory && !memory_reserve(memory, fetch->numBytes)) {
        memory->fetch = NULL;
        memory_fail(memory, "Download exceeds the configured NightMemory limit.");
        emscripten_fetch_close(fetch);
    }
}
#endif

NIGHT_API bool night_memory_download(NightMemory* memory, const char* url) {
    if (!memory) return false;
    if (!url || !url[0]) {
        if (memory->status != NIGHT_MEMORY_LOADING) memory_fail(memory, "URL is empty.");
        return false;
    }
    if (memory->status == NIGHT_MEMORY_LOADING) return false;
    memory_release_data(memory);
    memory_release_reservation(memory);
    memory->status = NIGHT_MEMORY_LOADING;
    memory->error[0] = '\0';

#if defined(_WIN32)
    return memory_download_winhttp(memory, url);
#elif defined(__EMSCRIPTEN__)
    emscripten_fetch_attr_t attributes;
    emscripten_fetch_attr_init(&attributes);
    strcpy(attributes.requestMethod, "GET");
    attributes.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY;
    attributes.onsuccess = memory_fetch_success;
    attributes.onerror = memory_fetch_error;
    attributes.onprogress = memory_fetch_progress;
    attributes.userData = memory;
    memory->fetch = emscripten_fetch(&attributes, url);
    if (!memory->fetch) {
        memory_fail(memory, "Could not start the browser fetch.");
        return false;
    }
    return true;
#else
    (void)url;
    memory_fail(memory, "Internet downloads are not implemented on this platform.");
    return false;
#endif
}

NIGHT_API NightMemoryStatus night_memory_status(const NightMemory* memory) {
    return memory ? memory->status : NIGHT_MEMORY_FAILED;
}

NIGHT_API const uint8_t* night_memory_data(const NightMemory* memory, size_t* size) {
    if (!size) return NULL;
    *size = 0;
    if (!memory || memory->status != NIGHT_MEMORY_READY) return NULL;
    *size = memory->size;
    return memory->data;
}

NIGHT_API const char* night_memory_error(const NightMemory* memory) {
    return memory ? memory->error : "NightMemory handle is null.";
}

NIGHT_API bool night_memory_set_limit(size_t limit_bytes) {
    if (limit_bytes < g_memory_usage + g_memory_reserved) return false;
    g_memory_limit = limit_bytes;
    return true;
}

NIGHT_API size_t night_memory_get_limit(void) {
    return g_memory_limit;
}

NIGHT_API size_t night_memory_get_usage(void) {
    return g_memory_usage + g_memory_reserved;
}
