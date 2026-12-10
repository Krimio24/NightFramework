package {{PACKAGE}}.scenes;

import android.graphics.Color;
import android.view.KeyEvent;
import night.android.NightCanvas;
import night.android.NightGame;
import night.android.NightMusicHaptics;
import night.android.NightInput;

public class MainScene implements NightGame {
    private float rotation;
    private final NightMusicHaptics music = new NightMusicHaptics("re.laced.up.ogg");

    @Override
    public void onStart() {
        music.start();
    }

    @Override
    public void onStop() {
        music.pause();
    }

    @Override
    public void onDestroy() {
        music.stop();
    }

    @Override
    public void onUpdate(float deltaSeconds) {
        rotation += deltaSeconds;
        if (NightInput.keyPressed(KeyEvent.KEYCODE_V) ||
            NightInput.gamepadButtonPressed(0, NightInput.GAMEPAD_B)) {
            music.toggle();
        }
    }

    @Override
    public void onRender(NightCanvas canvas) {
        canvas.clear(Color.rgb(14, 16, 26));
        canvas.drawGrid(10, 0.5f, Color.rgb(70, 78, 96));
        canvas.drawCube(0.0f, 0.6f, 0.0f, rotation, Color.rgb(115, 175, 255));
        canvas.drawRoundRect(20.0f, 32.0f, 360.0f, 186.0f, 24.0f,
                             Color.rgb(55, 48, 78));
        canvas.drawText("NightFramework - Java", 44.0f, 68.0f, 22.0f, Color.WHITE);
        canvas.drawText("Material You / Expressive", 44.0f, 96.0f, 15.0f,
                        Color.rgb(205, 190, 235));
        canvas.drawRoundRect(44.0f, 112.0f, 312.0f, 48.0f, 16.0f,
                             Color.rgb(208, 188, 255));
        canvas.drawText(music.isPlaying() ? "Pause music" : "Play music",
                        146.0f, 143.0f, 16.0f, Color.rgb(28, 24, 38));
        canvas.drawText(music.getStatus(), 28.0f, 190.0f, 12.0f, Color.WHITE);
    }

    @Override
    public void onTouch(int pointerId, float x, float y, boolean down) {
        if (down && NightInput.touchPressed(pointerId) &&
            x >= 44.0f && x <= 356.0f && y >= 112.0f && y <= 160.0f) {
            music.toggle();
        }
    }
}
