#include <night.h>
#include <stdio.h>

static NightSprite* logo;

static void on_init(void* user_data) {
    (void)user_data;
    logo = night_sprite_create();
    if (!logo || !night_sprite_load_sparrow(
            logo, "logo-bumpin.png", "logo-bumpin.xml", "logo bumpin", 24.0f, true)) {
        fprintf(stderr, "Could not load logo-bumpin.png and its Sparrow atlas.\n");
        night_request_close();
        return;
    }
    night_sprite_set_position(logo, 160.0f, 90.0f);
}

static void on_update(float delta_time, void* user_data) {
    (void)user_data;
    night_sprite_update(logo, delta_time);
}

static void on_render(void* user_data) {
    (void)user_data;
    night_sprite_draw(logo);
}

static void on_shutdown(void* user_data) {
    (void)user_data;
    night_sprite_destroy(logo);
    logo = NULL;
}

int main(void) {
    NightConfig config = night_default_config();
    config.title = "Sparrow Atlas Animation";
    config.assetsPak = "assets.pak";
    NightGameCallbacks callbacks = {0};
    callbacks.on_init = on_init;
    callbacks.on_update = on_update;
    callbacks.on_render = on_render;
    callbacks.on_shutdown = on_shutdown;
    return night_run_game(&config, &callbacks);
}
