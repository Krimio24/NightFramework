package {{PACKAGE}}.scenes;

import android.graphics.Color;
import android.view.KeyEvent;
import night.android.NightCanvas;
import night.android.NightGame;
import night.android.NightInput;

public class MainScene implements NightGame {
    private float rotation;
    private String hapticStatus = "Tap the button or press V / gamepad B";

    @Override
    public void onUpdate(float deltaSeconds) {
        rotation += deltaSeconds;
        if (NightInput.keyPressed(KeyEvent.KEYCODE_V) ||
            NightInput.gamepadButtonPressed(0, NightInput.GAMEPAD_B)) {
            triggerHaptics();
        }
    }

    @Override
    public void onRender(NightCanvas canvas) {
        canvas.clear(Color.rgb(14, 16, 26));
        canvas.drawGrid(10, 0.5f, Color.rgb(70, 78, 96));
        canvas.drawCube(0.0f, 0.6f, 0.0f, rotation, Color.rgb(115, 175, 255));
        canvas.drawText("NightFramework - Java", 20.0f, 36.0f, 22.0f, Color.WHITE);
        canvas.drawRect(20.0f, 56.0f, 340.0f, 124.0f, Color.rgb(42, 105, 190));
        canvas.drawText("Vibrate (tap / V / gamepad B)", 32.0f, 96.0f,
                        16.0f, Color.WHITE);
        canvas.drawText(hapticStatus, 20.0f, 150.0f, 14.0f, Color.WHITE);
    }

    @Override
    public void onTouch(int pointerId, float x, float y, boolean down) {
        if (down && NightInput.touchPressed(pointerId) &&
            x >= 20.0f && x <= 340.0f && y >= 56.0f && y <= 124.0f) {
            triggerHaptics();
        }
    }

    private void triggerHaptics() {
        boolean available = false;
        for (int index = 0; index < 4; ++index) {
            if (NightInput.gamepadConnected(index)) {
                available = NightInput.gamepadRumble(index, 0.8f, 0.5f, 0.18f) || available;
            }
        }
        available = NightInput.vibrate(0.18f, 0.9f) || available;
        hapticStatus = available ? "Haptic feedback sent" : "No haptic device available";
    }
}
