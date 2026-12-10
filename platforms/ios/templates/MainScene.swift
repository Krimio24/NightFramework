import UIKit

final class MainScene {
    private var rotation: Float = 0.0

    func update(deltaSeconds: Float) {
        rotation += deltaSeconds
    }

    func render() {
        night_app_clear(night_rgba(14, 16, 26, 255))
        night_app_set_camera(night_vec3(3.0, 2.5, 4.0),
                             night_vec3(0.0, 0.0, 0.0), 60.0)
        night_app_draw_grid(10, 0.5, night_rgba(70, 78, 96, 255))
        night_app_draw_cube(night_vec3(0.0, 0.6, 0.0),
                            night_vec3(0.0, rotation, 0.0),
                            night_vec3(1.0, 1.0, 1.0),
                            night_rgba(115, 175, 255, 255))
    }
}
