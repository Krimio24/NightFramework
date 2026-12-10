package {{PACKAGE}}

import {{PACKAGE}}.scenes.MainScene

class MainGame : MainScene() {
}
    private var rotation = 0.0f

    override fun onUpdate(deltaSeconds: Float) {
        rotation += deltaSeconds
    }

    override fun onRender(canvas: NightCanvas) {
        canvas.clear(Color.rgb(14, 16, 26))
        canvas.drawGrid(10, 0.5f, Color.rgb(70, 78, 96))
        canvas.drawCube(0.0f, 0.6f, 0.0f, rotation, Color.rgb(115, 175, 255))
        canvas.drawText("NightFramework - Kotlin", 20.0f, 36.0f, 22.0f, Color.WHITE)
    }
}
