#ifndef NIGHT_HAXE_HPP
#define NIGHT_HAXE_HPP

#include "night.hpp"
#include <string>

namespace night_haxe {

inline std::string& app_title() {
    static std::string value;
    return value;
}

inline std::string& asset_pack_path() {
    static std::string value;
    return value;
}

inline bool init(const std::string& title, const std::string& assets_pak, int window_style) {
    app_title() = title;
    asset_pack_path() = assets_pak;
    NightConfig config = night_default_config();
    config.title = app_title().c_str();
    config.assetsPak = asset_pack_path().empty() ? NULL : asset_pack_path().c_str();
    config.window_style = (NightWindowStyle)window_style;
    return night_init(&config);
}

inline bool set_window_style(int style) {
    return night_window_set_style((NightWindowStyle)style);
}

inline int get_window_style() {
    return (int)night_window_get_style();
}

inline bool poll_events() {
    return night_poll_events();
}

inline void begin_frame() {
    night_begin_frame();
}

inline void end_frame() {
    night_end_frame();
}

inline void shutdown() {
    night_shutdown();
    asset_pack_path().clear();
    app_title().clear();
}

inline void clear(int red, int green, int blue, int alpha) {
    night_app_clear(night_rgba((uint8_t)red, (uint8_t)green, (uint8_t)blue, (uint8_t)alpha));
}

inline void set_theme(int theme) {
    if (theme >= NIGHT_THEME_MATERIAL_YOU && theme <= NIGHT_THEME_CUSTOM) {
        night_systemui_set_theme((NightSystemUITheme)theme);
    }
}

inline void snackbar(const std::string& title, const std::string& message, float duration) {
    night_systemui_snackbar(title.c_str(), message.c_str(), duration);
}

}

#endif
