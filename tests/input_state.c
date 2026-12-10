#include "night_internal.h"
#include <math.h>

int main(void) {
    if (night_vibrate(0.0f, 1.0f) ||
        night_vibrate(0.1f, 2.0f) ||
        night_gamepad_rumble(-1, 1.0f, 1.0f, 0.1f)) {
        return 6;
    }

    float axes[NIGHT_GAMEPAD_AXIS_COUNT] = {0.25f, -0.5f, 0.0f, 0.0f, 1.5f, -1.5f};
    night_platform_apply_gamepad(0, true, NIGHT_GAMEPAD_BUTTON_A, axes);
    if (!night_gamepad_connected(0) ||
        !night_gamepad_button_down(0, NIGHT_GAMEPAD_BUTTON_A) ||
        !night_gamepad_button_pressed(0, NIGHT_GAMEPAD_BUTTON_A) ||
        fabsf(night_gamepad_axis(0, NIGHT_GAMEPAD_AXIS_LEFT_X) - 0.25f) > 0.001f ||
        night_gamepad_axis(0, NIGHT_GAMEPAD_AXIS_LEFT_TRIGGER) != 1.0f ||
        night_gamepad_axis(0, NIGHT_GAMEPAD_AXIS_RIGHT_TRIGGER) != 0.0f) {
        return 1;
    }

    g_night.gamepads[0].buttons_previous = g_night.gamepads[0].buttons;
    if (night_gamepad_button_pressed(0, NIGHT_GAMEPAD_BUTTON_A)) return 2;
    night_platform_apply_gamepad(0, false, 0, NULL);
    if (night_gamepad_connected(0) ||
        night_gamepad_button_down(0, NIGHT_GAMEPAD_BUTTON_A)) {
        return 3;
    }

    night_platform_apply_touch(42, 12.0f, 34.0f, true);
    NightTouchPoint point;
    if (night_touch_count() != 1 || !night_touch_down(42) ||
        !night_touch_pressed(42) || !night_touch_get(0, &point) ||
        point.id != 42 || point.position.x != 12.0f || point.position.y != 34.0f) {
        return 4;
    }
    night_platform_apply_touch(42, 14.0f, 36.0f, false);
    if (night_touch_count() != 0 || night_touch_down(42) ||
        !night_touch_released(42)) {
        return 5;
    }
    return 0;
}
