package {{PACKAGE}}.scenes

import android.graphics.Color
import android.view.KeyEvent
import night.android.NightCanvas
import night.android.NightGame
import night.android.NightMusicHaptics
import night.android.NightInput

open class MainScene : NightGame {
    private var rotation = 0.0f
    private val music = NightMusicHaptics("re.laced.up.ogg")

    override fun onStart() {
        music.start()
    }

    override fun onStop() {
        music.pause()
    }

    override fun onDestroy() {
        music.stop()
    }

    override fun onUpdate(deltaSeconds: Float) {
        rotation += deltaSeconds
        if (NightInput.keyPressed(KeyEvent.KEYCODE_V) ||
            NightInput.gamepadButtonPressed(0, NightInput.GAMEPAD_B)) {
            music.toggle()
        }
    }

    override fun onRender(canvas: NightCanvas) {
        canvas.clear(Color.rgb(14, 16, 26))
        canvas.drawGrid(10, 0.5f, Color.rgb(70, 78, 96))
        canvas.drawCube(0.0f, 0.6f, 0.0f, rotation, Color.rgb(115, 175, 255))
        canvas.drawRoundRect(20.0f, 32.0f, 360.0f, 186.0f, 24.0f,
                             Color.rgb(55, 48, 78))
        canvas.drawText("NightFramework - Kotlin", 44.0f, 68.0f, 22.0f, Color.WHITE)
        canvas.drawText("Material You / Expressive", 44.0f, 96.0f, 15.0f,
                        Color.rgb(205, 190, 235))
        canvas.drawRoundRect(44.0f, 112.0f, 312.0f, 48.0f, 16.0f,
                             Color.rgb(208, 188, 255))
        canvas.drawText(if (music.isPlaying) "Pause music" else "Play music",
                        146.0f, 143.0f, 16.0f, Color.rgb(28, 24, 38))
        canvas.drawText(music.status, 28.0f, 190.0f, 12.0f, Color.WHITE)
    }

    override fun onTouch(pointerId: Int, x: Float, y: Float, down: Boolean) {
        if (down && NightInput.touchPressed(pointerId) &&
            x >= 44.0f && x <= 356.0f && y >= 112.0f && y <= 160.0f) {
            music.toggle()
        }
    }
}
