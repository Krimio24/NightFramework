package night.android;

import android.content.Context;
import android.os.Build;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;

public final class NightInput {
    public static final int GAMEPAD_A = 1 << 0;
    public static final int GAMEPAD_B = 1 << 1;
    public static final int GAMEPAD_X = 1 << 2;
    public static final int GAMEPAD_Y = 1 << 3;
    public static final int GAMEPAD_LEFT_SHOULDER = 1 << 4;
    public static final int GAMEPAD_RIGHT_SHOULDER = 1 << 5;
    public static final int GAMEPAD_BACK = 1 << 6;
    public static final int GAMEPAD_START = 1 << 7;
    public static final int GAMEPAD_LEFT_STICK = 1 << 8;
    public static final int GAMEPAD_RIGHT_STICK = 1 << 9;
    public static final int GAMEPAD_DPAD_UP = 1 << 10;
    public static final int GAMEPAD_DPAD_DOWN = 1 << 11;
    public static final int GAMEPAD_DPAD_LEFT = 1 << 12;
    public static final int GAMEPAD_DPAD_RIGHT = 1 << 13;

    public static final class Touch {
        public final int id;
        public final float x;
        public final float y;
        public final boolean pressed;
        public final boolean released;

        private Touch(TouchState state) {
            id = state.id;
            x = state.x;
            y = state.y;
            pressed = state.pressed;
            released = state.released;
        }
    }

    private static final class TouchState {
        int id;
        float x;
        float y;
        boolean active;
        boolean pressed;
        boolean released;
    }

    private static final class GamepadState {
        int deviceId = -1;
        int buttons;
        int pressed;
        float[] axes = new float[6];
    }

    private static final boolean[] keys = new boolean[512];
    private static final boolean[] keyPressed = new boolean[512];
    private static final boolean[] keyReleased = new boolean[512];
    private static final TouchState[] touches = new TouchState[10];
    private static final GamepadState[] gamepads = new GamepadState[4];
    private static float mouseX;
    private static float mouseY;
    private static boolean mouseDown;
    private static boolean mouseClicked;
    private static int primaryTouchId = -1;
    private static Context applicationContext;

    static {
        for (int i = 0; i < touches.length; ++i) touches[i] = new TouchState();
        for (int i = 0; i < gamepads.length; ++i) gamepads[i] = new GamepadState();
    }

    private NightInput() {
    }

    static synchronized void attachContext(Context context) {
        applicationContext = context == null ? null : context.getApplicationContext();
    }

    static synchronized void detachContext() {
        applicationContext = null;
    }

    public static synchronized boolean keyDown(int keyCode) {
        return keyCode >= 0 && keyCode < keys.length && keys[keyCode];
    }

    public static synchronized boolean keyPressed(int keyCode) {
        return keyCode >= 0 && keyCode < keys.length && keyPressed[keyCode];
    }

    public static synchronized boolean keyReleased(int keyCode) {
        return keyCode >= 0 && keyCode < keys.length && keyReleased[keyCode];
    }

    public static synchronized float mouseX() {
        return mouseX;
    }

    public static synchronized float mouseY() {
        return mouseY;
    }

    public static synchronized boolean mouseDown() {
        return mouseDown;
    }

    public static synchronized boolean mouseClicked() {
        return mouseClicked;
    }

    public static synchronized int touchCount() {
        int count = 0;
        for (TouchState touch : touches) if (touch.active) ++count;
        return count;
    }

    public static synchronized Touch touch(int index) {
        if (index < 0) return null;
        for (TouchState touch : touches) {
            if (!touch.active) continue;
            if (index-- == 0) return new Touch(touch);
        }
        return null;
    }

    public static synchronized boolean touchDown(int id) {
        TouchState touch = findTouch(id);
        return touch != null && touch.active;
    }

    public static synchronized boolean touchPressed(int id) {
        for (TouchState touch : touches) {
            if (touch.id == id && touch.pressed) return true;
        }
        return false;
    }

    public static synchronized boolean touchReleased(int id) {
        for (TouchState touch : touches) {
            if (touch.id == id && touch.released) return true;
        }
        return false;
    }

    public static synchronized boolean gamepadConnected(int index) {
        return index >= 0 && index < gamepads.length && gamepads[index].deviceId >= 0;
    }

    public static synchronized boolean gamepadButtonDown(int index, int button) {
        return gamepadConnected(index) && (gamepads[index].buttons & button) != 0;
    }

    public static synchronized boolean gamepadButtonPressed(int index, int button) {
        return gamepadConnected(index) && (gamepads[index].pressed & button) != 0;
    }

    public static synchronized float gamepadAxis(int index, int axis) {
        if (!gamepadConnected(index) || axis < 0 || axis >= gamepads[index].axes.length) {
            return 0.0f;
        }
        return gamepads[index].axes[axis];
    }

    public static synchronized boolean vibrate(Context context, float durationSeconds,
                                               float intensity) {
        if (context == null || !validHaptic(durationSeconds, intensity)) return false;
        Vibrator vibrator = (Vibrator) context.getSystemService(Context.VIBRATOR_SERVICE);
        if (vibrator == null || !vibrator.hasVibrator()) return false;
        vibrateDevice(vibrator, durationSeconds, intensity);
        return true;
    }

    public static synchronized boolean vibrate(float durationSeconds, float intensity) {
        return vibrate(applicationContext, durationSeconds, intensity);
    }

    public static synchronized boolean gamepadRumble(int index, float lowFrequency,
                                                     float highFrequency,
                                                     float durationSeconds) {
        if (!gamepadConnected(index) || !validRumble(
                lowFrequency, highFrequency, durationSeconds)) return false;
        InputDevice device = InputDevice.getDevice(gamepads[index].deviceId);
        if (device == null) return false;
        Vibrator vibrator = device.getVibrator();
        if (vibrator == null || !vibrator.hasVibrator()) return false;
        if (durationSeconds == 0.0f) {
            vibrator.cancel();
        } else {
            vibrateDevice(vibrator, durationSeconds,
                          Math.max(lowFrequency, highFrequency));
        }
        return true;
    }

    static synchronized void onKeyEvent(KeyEvent event) {
        int action = event.getAction();
        boolean down = action == KeyEvent.ACTION_DOWN;
        boolean fromGamepad = KeyEvent.isGamepadButton(event.getKeyCode()) ||
            (event.getSource() & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD;
        if (fromGamepad && isGamepadButton(event.getKeyCode())) {
            int gamepad = gamepadIndex(event.getDeviceId(), down);
            if (gamepad >= 0) {
                updateGamepadButton(gamepad, event.getKeyCode(), down);
                return;
            }
        }
        int keyCode = event.getKeyCode();
        if (keyCode < 0 || keyCode >= keys.length) return;
        if (down && !keys[keyCode]) keyPressed[keyCode] = true;
        if (!down && keys[keyCode]) keyReleased[keyCode] = true;
        keys[keyCode] = down;
    }

    static synchronized void onTouch(int id, float x, float y, boolean down) {
        TouchState touch = findTouch(id);
        if (touch == null && down) {
            for (TouchState candidate : touches) {
                if (!candidate.active) {
                    touch = candidate;
                    touch.id = id;
                    break;
                }
            }
        }
        if (touch == null) return;
        touch.x = x;
        touch.y = y;
        if (down && !touch.active) touch.pressed = true;
        if (!down && touch.active) touch.released = true;
        touch.active = down;

        if (down && primaryTouchId < 0) primaryTouchId = id;
        if (id == primaryTouchId) {
            mouseX = x;
            mouseY = y;
            if (down && !mouseDown) mouseClicked = true;
            mouseDown = down;
            if (!down) primaryTouchId = -1;
        }
    }

    static synchronized boolean onGenericMotion(MotionEvent event) {
        int source = event.getSource();
        if ((source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK &&
            event.getAction() == MotionEvent.ACTION_MOVE) {
            int index = gamepadIndex(event.getDeviceId(), true);
            if (index >= 0) {
                GamepadState gamepad = gamepads[index];
                gamepad.axes[0] = event.getAxisValue(MotionEvent.AXIS_X);
                gamepad.axes[1] = event.getAxisValue(MotionEvent.AXIS_Y);
                gamepad.axes[2] = event.getAxisValue(MotionEvent.AXIS_RX);
                gamepad.axes[3] = event.getAxisValue(MotionEvent.AXIS_RY);
                gamepad.axes[4] = clamp01(event.getAxisValue(MotionEvent.AXIS_LTRIGGER));
                gamepad.axes[5] = clamp01(event.getAxisValue(MotionEvent.AXIS_RTRIGGER));
                return true;
            }
        }
        if ((source & InputDevice.SOURCE_MOUSE) == InputDevice.SOURCE_MOUSE) {
            mouseX = event.getX();
            mouseY = event.getY();
            if (event.getAction() == MotionEvent.ACTION_BUTTON_PRESS) {
                mouseClicked = true;
                mouseDown = true;
            } else if (event.getAction() == MotionEvent.ACTION_BUTTON_RELEASE) {
                mouseDown = false;
            }
            return true;
        }
        return false;
    }

    static synchronized void onGamepadRemoved(int deviceId) {
        for (GamepadState gamepad : gamepads) {
            if (gamepad.deviceId == deviceId) {
                gamepad.deviceId = -1;
                gamepad.buttons = 0;
                gamepad.pressed = 0;
                gamepad.axes = new float[6];
            }
        }
    }

    static synchronized void onGamepadAdded(int deviceId) {
        InputDevice device = InputDevice.getDevice(deviceId);
        if (device == null) return;
        int sources = device.getSources();
        if ((sources & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD ||
            (sources & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK) {
            gamepadIndex(deviceId, true);
        }
    }

    static synchronized void endFrame() {
        for (int i = 0; i < keyPressed.length; ++i) {
            keyPressed[i] = false;
            keyReleased[i] = false;
        }
        for (TouchState touch : touches) {
            touch.pressed = false;
            touch.released = false;
        }
        for (GamepadState gamepad : gamepads) gamepad.pressed = 0;
        mouseClicked = false;
    }

    private static TouchState findTouch(int id) {
        for (TouchState touch : touches) if (touch.active && touch.id == id) return touch;
        return null;
    }

    private static int gamepadIndex(int deviceId, boolean create) {
        for (int i = 0; i < gamepads.length; ++i) {
            if (gamepads[i].deviceId == deviceId) return i;
        }
        if (!create) return -1;
        for (int i = 0; i < gamepads.length; ++i) {
            if (gamepads[i].deviceId < 0) {
                gamepads[i].deviceId = deviceId;
                return i;
            }
        }
        return -1;
    }

    private static boolean isGamepadButton(int keyCode) {
        return (keyCode >= KeyEvent.KEYCODE_BUTTON_A &&
                keyCode <= KeyEvent.KEYCODE_BUTTON_MODE) ||
               (keyCode >= KeyEvent.KEYCODE_DPAD_UP &&
                keyCode <= KeyEvent.KEYCODE_DPAD_RIGHT);
    }

    private static void updateGamepadButton(int index, int keyCode, boolean down) {
        int mask;
        switch (keyCode) {
            case KeyEvent.KEYCODE_BUTTON_A: mask = GAMEPAD_A; break;
            case KeyEvent.KEYCODE_BUTTON_B: mask = GAMEPAD_B; break;
            case KeyEvent.KEYCODE_BUTTON_X: mask = GAMEPAD_X; break;
            case KeyEvent.KEYCODE_BUTTON_Y: mask = GAMEPAD_Y; break;
            case KeyEvent.KEYCODE_BUTTON_L1: mask = GAMEPAD_LEFT_SHOULDER; break;
            case KeyEvent.KEYCODE_BUTTON_R1: mask = GAMEPAD_RIGHT_SHOULDER; break;
            case KeyEvent.KEYCODE_BUTTON_SELECT: mask = GAMEPAD_BACK; break;
            case KeyEvent.KEYCODE_BUTTON_START: mask = GAMEPAD_START; break;
            case KeyEvent.KEYCODE_BUTTON_THUMBL: mask = GAMEPAD_LEFT_STICK; break;
            case KeyEvent.KEYCODE_BUTTON_THUMBR: mask = GAMEPAD_RIGHT_STICK; break;
            case KeyEvent.KEYCODE_DPAD_UP: mask = GAMEPAD_DPAD_UP; break;
            case KeyEvent.KEYCODE_DPAD_DOWN: mask = GAMEPAD_DPAD_DOWN; break;
            case KeyEvent.KEYCODE_DPAD_LEFT: mask = GAMEPAD_DPAD_LEFT; break;
            case KeyEvent.KEYCODE_DPAD_RIGHT: mask = GAMEPAD_DPAD_RIGHT; break;
            default: return;
        }
        GamepadState gamepad = gamepads[index];
        if (down && (gamepad.buttons & mask) == 0) gamepad.pressed |= mask;
        if (down) gamepad.buttons |= mask;
        else gamepad.buttons &= ~mask;
    }

    private static float clamp01(float value) {
        return Math.max(0.0f, Math.min(1.0f, value));
    }

    private static boolean validHaptic(float durationSeconds, float intensity) {
        return !Float.isNaN(durationSeconds) && !Float.isInfinite(durationSeconds) &&
               !Float.isNaN(intensity) && !Float.isInfinite(intensity) &&
               durationSeconds > 0.0f && durationSeconds <= 10.0f &&
               intensity > 0.0f && intensity <= 1.0f;
    }

    private static boolean validRumble(float lowFrequency, float highFrequency,
                                       float durationSeconds) {
        return !Float.isNaN(lowFrequency) && !Float.isInfinite(lowFrequency) &&
               !Float.isNaN(highFrequency) && !Float.isInfinite(highFrequency) &&
               !Float.isNaN(durationSeconds) && !Float.isInfinite(durationSeconds) &&
               lowFrequency >= 0.0f && lowFrequency <= 1.0f &&
               highFrequency >= 0.0f && highFrequency <= 1.0f &&
               durationSeconds >= 0.0f && durationSeconds <= 10.0f &&
               (durationSeconds > 0.0f ||
                (lowFrequency == 0.0f && highFrequency == 0.0f));
    }

    private static void vibrateDevice(Vibrator vibrator, float durationSeconds,
                                      float intensity) {
        long durationMilliseconds = Math.max(1L, Math.round(durationSeconds * 1000.0f));
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            int amplitude = Math.max(1, Math.min(255, Math.round(intensity * 255.0f)));
            vibrator.vibrate(VibrationEffect.createOneShot(durationMilliseconds, amplitude));
        } else {
            vibrator.vibrate(durationMilliseconds);
        }
    }
}
