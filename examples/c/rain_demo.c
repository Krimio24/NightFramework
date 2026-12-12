#include <night.h>

static void render(void* user_data) {
    (void)user_data;
    night_app_set_camera(night_vec3(3.0f, 2.5f, 4.0f),
                         night_vec3(0.0f, 0.0f, 0.0f), 60.0f);
    night_app_draw_grid(10, 0.5f, night_rgba(70, 78, 96, 255));
    night_app_draw_cube(night_vec3(0.0f, 0.6f, 0.0f),
                        night_vec3(0.0f, night_get_time(), 0.0f),
                        night_vec3(1.0f, 1.0f, 1.0f),
                        night_rgba(115, 175, 255, 255));
    night_ui_label(20.0f, 20.0f, "NightFramework - Rain", 2.0f,
                   night_rgba(255, 255, 255, 255));
}

int main(void) {
    NightConfig config = night_default_config();
    config.title = "NightFramework - Rain example";
    config.rain_intensity = 0.75f;

    NightGameCallbacks callbacks = {0};
    callbacks.on_render = render;
    return night_run_game(&config, &callbacks);
}
