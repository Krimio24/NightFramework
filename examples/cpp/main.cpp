#include <night/night.hpp>

static night::Sprite windowsWallpaper;
static bool wallpaperLoaded = false;

static void on_init(void*) {
    wallpaperLoaded = windowsWallpaper.graphics.load("bg.png", night::PNG);
    if (!wallpaperLoaded) {
        night::SystemUI::snackBar("Assets", "Add bg.png to assets/", 4.0f);
    }
}

static void render(void*) {
    night::AppLayer::clear(night_rgba(20, 24, 36, 255));
    if (wallpaperLoaded) {
        night::AppLayer::add(windowsWallpaper);
    } else {
        night::UILayer::label(24.0f, 24.0f, "NightFramework - C++", 2.0f,
                              night_rgba(255, 255, 255, 255));
    }
}

int main() {
    NightConfig config = night_default_config();
    config.title = "NightFramework - C++ example";
    config.assetsPak = "assets.pak";

    NightGameCallbacks callbacks = {};
    callbacks.on_init = on_init;
    callbacks.on_render = render;
    return night_run_game(&config, &callbacks);
}
