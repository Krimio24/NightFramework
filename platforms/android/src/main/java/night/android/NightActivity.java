package night.android;

import android.app.Activity;
import android.hardware.input.InputManager;
import android.os.Bundle;
import android.util.Log;
import android.view.Choreographer;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.widget.TextView;

public final class NightActivity extends Activity implements
        Choreographer.FrameCallback, InputManager.InputDeviceListener {
    private static final String TAG = "NightFramework";
    private NightGame game;
    private NightView view;
    private long previousFrameNanos;
    private boolean running;
    private InputManager inputManager;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        NightInput.attachContext(this);
        try {
            NightAssets.load(getAssets());
            String className = getPackageManager()
                .getActivityInfo(getComponentName(), 0)
                .metaData.getString("night.game.class");
            if (className == null || className.isEmpty()) {
                throw new IllegalStateException("Missing night.game.class in AndroidManifest.xml");
            }
            game = (NightGame) Class.forName(className).getDeclaredConstructor().newInstance();
            view = new NightView();
            setContentView(view);
            inputManager = (InputManager) getSystemService(INPUT_SERVICE);
            if (inputManager != null) {
                inputManager.registerInputDeviceListener(this, null);
                for (int deviceId : inputManager.getInputDeviceIds()) {
                    NightInput.onGamepadAdded(deviceId);
                }
            }
        } catch (Exception exception) {
            Log.e(TAG, "Could not start the Android game", exception);
            TextView error = new TextView(this);
            error.setText("NightFramework could not start the game:\n" + exception.getMessage());
            error.setTextColor(0xFFFF6666);
            error.setPadding(24, 24, 24, 24);
            setContentView(error);
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (view != null) {
            game.onStart();
            running = true;
            previousFrameNanos = 0L;
            Choreographer.getInstance().postFrameCallback(this);
        }
    }

    @Override
    protected void onPause() {
        running = false;
        Choreographer.getInstance().removeFrameCallback(this);
        if (game != null) game.onStop();
        super.onPause();
    }

    @Override
    public void doFrame(long frameTimeNanos) {
        if (!running || game == null || view == null) {
            return;
        }
        float deltaSeconds = previousFrameNanos == 0L
            ? 0.0f
            : Math.min((frameTimeNanos - previousFrameNanos) * 1.0e-9f, 0.1f);
        previousFrameNanos = frameTimeNanos;
        game.onUpdate(deltaSeconds);
        NightInput.endFrame();
        view.invalidate();
        Choreographer.getInstance().postFrameCallback(this);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (event.getAction() == KeyEvent.ACTION_DOWN ||
            event.getAction() == KeyEvent.ACTION_UP) {
            boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
            NightInput.onKeyEvent(event);
            if (game != null) game.onKey(event.getKeyCode(), down);
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    public void onInputDeviceAdded(int deviceId) {
        NightInput.onGamepadAdded(deviceId);
    }

    @Override
    public void onInputDeviceChanged(int deviceId) {
        NightInput.onGamepadAdded(deviceId);
    }

    @Override
    public void onInputDeviceRemoved(int deviceId) {
        NightInput.onGamepadRemoved(deviceId);
    }

    @Override
    protected void onDestroy() {
        if (game != null) {
            game.onStop();
            game.onDestroy();
        }
        if (inputManager != null) {
            inputManager.unregisterInputDeviceListener(this);
            inputManager = null;
        }
        NightInput.detachContext();
        super.onDestroy();
    }

    private final class NightView extends View {
        NightView() {
            super(NightActivity.this);
            setFocusable(true);
            setFocusableInTouchMode(true);
        }

        @Override
        protected void onDraw(android.graphics.Canvas canvas) {
            super.onDraw(canvas);
            NightCanvas frame = new NightCanvas(canvas, getWidth(), getHeight());
            game.onRender(frame);
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN ||
                action == MotionEvent.ACTION_POINTER_DOWN) {
                int index = event.getActionIndex();
                dispatchTouch(event, index, true);
                return true;
            }
            if (action == MotionEvent.ACTION_MOVE) {
                for (int index = 0; index < event.getPointerCount(); ++index) {
                    dispatchTouch(event, index, true);
                }
                return true;
            }
            if (action == MotionEvent.ACTION_UP ||
                action == MotionEvent.ACTION_POINTER_UP) {
                dispatchTouch(event, event.getActionIndex(), false);
                return true;
            }
            if (action == MotionEvent.ACTION_CANCEL) {
                for (int index = 0; index < event.getPointerCount(); ++index) {
                    dispatchTouch(event, index, false);
                }
                return true;
            }
            return super.onTouchEvent(event);
        }

        @Override
        public boolean onGenericMotionEvent(MotionEvent event) {
            return NightInput.onGenericMotion(event) || super.onGenericMotionEvent(event);
        }

        private void dispatchTouch(MotionEvent event, int index, boolean down) {
            int pointerId = event.getPointerId(index);
            float x = event.getX(index);
            float y = event.getY(index);
            NightInput.onTouch(pointerId, x, y, down);
            if (game != null) game.onTouch(pointerId, x, y, down);
        }
    }
}
