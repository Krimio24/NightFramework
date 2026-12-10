package night.android;

public interface NightGame {
    void onUpdate(float deltaSeconds);
    void onRender(NightCanvas canvas);

    default void onStart() {
    }

    default void onStop() {
    }

    default void onDestroy() {
    }

    default void onTouch(float x, float y, boolean down) {
    }

    default void onTouch(int pointerId, float x, float y, boolean down) {
        onTouch(x, y, down);
    }

    default void onKey(int keyCode, boolean down) {
    }
}
