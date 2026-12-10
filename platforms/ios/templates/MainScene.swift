import UIKit

final class MainScene {
    private var rotation: Float = 0.0
    private var status = "Haptics are generated from the song"

    func update(deltaSeconds: Float) {
        rotation += deltaSeconds
    }

    func render() {
        night_app_clear(night_rgba(14, 16, 26, 255))
        night_systemui_set_theme(NIGHT_THEME_LIQUID_GLASS)
        night_app_set_camera(night_vec3(3.0, 2.5, 4.0),
                             night_vec3(0.0, 0.0, 0.0), 60.0)
        night_app_draw_grid(10, 0.5, night_rgba(70, 78, 96, 255))
        night_app_draw_cube(night_vec3(0.0, 0.6, 0.0),
                            night_vec3(0.0, rotation, 0.0),
                            night_vec3(1.0, 1.0, 1.0),
                            night_rgba(115, 175, 255, 255))
        night_ui_panel(NightRect(x: 24, y: 24, w: 420, h: 210),
                       night_rgba(235, 244, 255, 165),
                       night_rgba(255, 255, 255, 235))
        night_ui_label(48, 48, "NightFramework - iOS", 2.0,
                       night_rgba(18, 22, 32, 255))
        night_ui_label(48, 82, "LiquidGlass + Music Haptics", 1.0,
                       night_rgba(45, 55, 72, 255))
        let musicButton = NightRect(x: 48, y: 120, w: 180, h: 48)
        if night_ui_button(musicButton,
                           night_audio_music_is_playing() ? "Pause music" : "Play music",
                           night_rgba(10, 132, 255, 255),
                           night_rgba(255, 255, 255, 255)) {
            if night_audio_music_is_playing() {
                night_audio_music_pause()
                status = "Music paused"
            } else {
                night_audio_music_resume()
                status = "Music and haptics resumed"
            }
        }
        night_ui_label(48, 178, status, 1.0,
                       night_rgba(18, 22, 32, 255))
    }
}
