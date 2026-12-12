#include "night_android_internal.h"
#include <android/asset_manager.h>
#include <android/log.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <unistd.h>

int main(void);

static bool stage_asset_pack(struct android_app* app) {
    AAsset* asset = AAssetManager_open(app->activity->assetManager, "assets.pak",
                                       AASSET_MODE_STREAMING);
    if (!asset) {
        __android_log_print(ANDROID_LOG_ERROR, "NightFramework",
                            "APK is missing assets.pak");
        return false;
    }

    char path[PATH_MAX];
    int path_length = snprintf(path, sizeof(path), "%s/assets.pak",
                               app->activity->internalDataPath);
    int output = path_length > 0 && (size_t)path_length < sizeof(path)
        ? open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600)
        : -1;
    if (output < 0) {
        AAsset_close(asset);
        __android_log_print(ANDROID_LOG_ERROR, "NightFramework",
                            "Could not create the private asset archive");
        return false;
    }

    char buffer[16384];
    bool success = true;
    int bytes_read;
    while ((bytes_read = AAsset_read(asset, buffer, sizeof(buffer))) > 0) {
        ssize_t offset = 0;
        while (offset < bytes_read) {
            ssize_t bytes_written = write(output, buffer + offset,
                                          (size_t)(bytes_read - offset));
            if (bytes_written <= 0) {
                success = false;
                break;
            }
            offset += bytes_written;
        }
        if (!success) break;
    }
    if (bytes_read < 0) success = false;
    AAsset_close(asset);
    if (close(output) != 0) success = false;
    if (success && chdir(app->activity->internalDataPath) != 0) success = false;
    if (!success) {
        __android_log_print(ANDROID_LOG_ERROR, "NightFramework",
                            "Could not stage assets.pak in app storage");
    }
    return success;
}

extern "C" void android_main(struct android_app* app) {
    night_android_set_app(app);

    while (!app->destroyRequested && !app->window) {
        int events = 0;
        struct android_poll_source* source = nullptr;
        ALooper_pollOnce(-1, nullptr, &events, reinterpret_cast<void**>(&source));
        if (source) {
            source->process(app, source);
        }
    }

    if (!app->destroyRequested && app->window && stage_asset_pack(app)) {
        main();
    }

    night_android_set_app(nullptr);
}
