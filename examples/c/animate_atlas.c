#include <night.h>
#include <stdio.h>

static const char* animations[] = {
    "Idle", "Left", "Left Miss", "Right", "Right Miss", "Up",
    "Up Miss", "Down", "Down Miss", "Hey", "Cheer", "Scared"
};
static const size_t animation_count = sizeof(animations) / sizeof(animations[0]);
static NightSprite* boyfriend;
static size_t current_animation;

static void on_init(void* user_data) {
    (void)user_data;
    boyfriend = night_sprite_create();
    if (!boyfriend || !night_sprite_load_animate_atlas(
            boyfriend, "boyfriend/spritemap1.png", "boyfriend/spritemap1.json",
            "boyfriend/Animation.json", animations[current_animation], true)) {
        fprintf(stderr, "Could not load the Boyfriend Texture Atlas and Animate JSON.\n");
        night_request_close();
        return;
    }
    if (!night_sprite_set_scale(boyfriend, 2.0f / 3.0f, 2.0f / 3.0f)) {
        fprintf(stderr, "Could not scale the Animate composition for the demo window.\n");
        night_request_close();
        return;
    }
    night_sprite_set_position(boyfriend, 0.0f, 0.0f);
}

static void on_update(float delta_time, void* user_data) {
    (void)user_data;
    size_t next_animation = current_animation;
    if (night_key_pressed(NIGHT_KEY_LEFT)) {
        next_animation = (current_animation + animation_count - 1) % animation_count;
    } else if (night_key_pressed(NIGHT_KEY_RIGHT)) {
        next_animation = (current_animation + 1) % animation_count;
    }
    if (next_animation != current_animation) {
        if (!night_sprite_play_animation(boyfriend, animations[next_animation], true)) {
            fprintf(stderr, "Could not play animation: %s\n", animations[next_animation]);
            night_request_close();
            return;
        }
        current_animation = next_animation;
    }
    night_sprite_update(boyfriend, delta_time);
}

static void on_render(void* user_data) {
    (void)user_data;
    night_app_clear(night_rgba(24, 27, 38, 255));
    night_sprite_draw(boyfriend);
    night_ui_label(16.0f, 16.0f, "Left/Right: change animation", 1.0f,
                   night_rgba(245, 245, 250, 255));
    night_ui_label(16.0f, 38.0f, animations[current_animation], 1.0f,
                   night_rgba(130, 205, 255, 255));
}

static void on_shutdown(void* user_data) {
    (void)user_data;
    night_sprite_destroy(boyfriend);
    boyfriend = NULL;
}

int main(void) {
    NightConfig config = night_default_config();
    config.title = "Animate Texture Atlas";
    config.width = 1280;
    config.height = 720;
    config.assetsPak = "assets.pak";
    NightGameCallbacks callbacks = {0};
    callbacks.on_init = on_init;
    callbacks.on_update = on_update;
    callbacks.on_render = on_render;
    callbacks.on_shutdown = on_shutdown;
    return night_run_game(&config, &callbacks);
}
