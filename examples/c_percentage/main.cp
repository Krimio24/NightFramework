#include<night.h>

namespace (night.example) {
    static int main() {
        @c {
            NightConfig config = night_default_config();
            config.title = "NightFramework - C% example";

            if (!night_init(&config)) return -1;
            while (night_poll_events()) {
                night_begin_frame();
                night_app_clear(night_rgba(20, 24, 36, 255));
                night_ui_label(20.0f, 20.0f, "NightFramework - C%", 2.0f,
                               night_rgba(255, 255, 255, 255));
                night_end_frame();
            }
            night_shutdown();
            return 0;
        }
    }
}
