#import <night/night.h>
#import "MainScene.h"

int main(void) {
    NightConfig config = night_default_config();
    config.title = "NightFramework - macOS";
    config.assetsPak = "assets.pak";
    NightGameCallbacks callbacks = {0};
    callbacks.on_render = scene_render;
    return night_run_game(&config, &callbacks);
}
