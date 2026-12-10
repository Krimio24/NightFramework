final class MainGame: NightIOSGame {
    private let scene = MainScene()

    func update(deltaSeconds: Float) {
        scene.update(deltaSeconds: deltaSeconds)
    }

    func render() {
        scene.render()
    }
}
