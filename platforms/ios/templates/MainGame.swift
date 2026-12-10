final class MainGame: NightIOSGame {
    private let scene = MainScene()

    func start() {
        "re.laced.up.ogg".withCString { path in
            var music = NightAudioMusicDesc()
            music.assetPath = path
            music.volume = 0.5
            music.loop = true
            music.musicHaptics = true
            if !night_audio_music_play_desc(&music) {
                night_systemui_snackbar("Music", "Could not start Music Haptics", 3.0)
            }
        }
    }

    func stop() {
        night_audio_music_stop()
    }

    func update(deltaSeconds: Float) {
        scene.update(deltaSeconds: deltaSeconds)
    }

    func render() {
        scene.render()
    }
}
