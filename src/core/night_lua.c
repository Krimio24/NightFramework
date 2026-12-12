#include "night.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#endif

#include "lauxlib.h"
#include "lualib.h"

typedef struct NightLuaGame {
    lua_State* state;
    bool failed;
} NightLuaGame;

typedef struct NightLuaModel {
    NightModel* model;
} NightLuaModel;

typedef struct NightLuaFont {
    NightFont* font;
} NightLuaFont;

typedef struct NightLuaHaptics {
    NightHaptics* haptics;
} NightLuaHaptics;

typedef struct NightLuaVideo {
    NightVideoSprite* video;
} NightLuaVideo;

static float night_lua_number(lua_State* state, int index) {
    lua_Number value = luaL_checknumber(state, index);
    if (!isfinite((double)value) || value > FLT_MAX || value < -FLT_MAX) {
        luaL_argerror(state, index, "number must fit in a finite float");
    }
    return (float)value;
}

static int32_t night_lua_integer(lua_State* state, int index) {
    lua_Integer value = luaL_checkinteger(state, index);
    if (value < INT32_MIN || value > INT32_MAX) {
        luaL_argerror(state, index, "integer is outside the 32-bit range");
    }
    return (int32_t)value;
}

static uint8_t night_lua_color_channel(lua_State* state, int index) {
    lua_Integer value = luaL_checkinteger(state, index);
    if (value < 0 || value > UINT8_MAX) {
        luaL_argerror(state, index, "color channels must be between 0 and 255");
    }
    return (uint8_t)value;
}

static NightColor night_lua_color(lua_State* state, int first_index) {
    NightColor color;
    color.r = night_lua_color_channel(state, first_index);
    color.g = night_lua_color_channel(state, first_index + 1);
    color.b = night_lua_color_channel(state, first_index + 2);
    color.a = night_lua_color_channel(state, first_index + 3);
    return color;
}

static float night_lua_table_number(
    lua_State* state, int table_index, const char* field, int array_index, float fallback
) {
    table_index = lua_absindex(state, table_index);
    lua_getfield(state, table_index, field);
    if (lua_isnil(state, -1)) {
        lua_pop(state, 1);
        lua_rawgeti(state, table_index, array_index);
    }
    if (lua_isnil(state, -1)) {
        lua_pop(state, 1);
        return fallback;
    }
    float value = night_lua_number(state, -1);
    lua_pop(state, 1);
    return value;
}

static uint8_t night_lua_table_color_channel(
    lua_State* state, int table_index, const char* field, int array_index
) {
    table_index = lua_absindex(state, table_index);
    lua_getfield(state, table_index, field);
    if (lua_isnil(state, -1)) {
        lua_pop(state, 1);
        lua_rawgeti(state, table_index, array_index);
    }
    if (lua_isnil(state, -1)) {
        lua_pop(state, 1);
        return UINT8_MAX;
    }
    uint8_t value = night_lua_color_channel(state, -1);
    lua_pop(state, 1);
    return value;
}

static NightVec3 night_lua_table_vec3(
    lua_State* state, int table_index, NightVec3 fallback
) {
    luaL_checktype(state, table_index, LUA_TTABLE);
    return (NightVec3){
        night_lua_table_number(state, table_index, "x", 1, fallback.x),
        night_lua_table_number(state, table_index, "y", 2, fallback.y),
        night_lua_table_number(state, table_index, "z", 3, fallback.z)
    };
}

static void night_lua_table_transform(
    lua_State* state, int table_index, NightVec3* position,
    NightVec3* rotation, NightVec3* scale, NightColor* color
) {
    table_index = lua_absindex(state, table_index);
    luaL_checktype(state, table_index, LUA_TTABLE);
    const char* fields[] = {"position", "rotation", "scale"};
    NightVec3* values[] = {position, rotation, scale};
    const NightVec3 defaults[] = {
        {0.0f, 0.0f, 0.0f},
        {0.0f, 0.0f, 0.0f},
        {1.0f, 1.0f, 1.0f}
    };
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
        lua_getfield(state, table_index, fields[i]);
        if (lua_isnil(state, -1)) {
            *values[i] = defaults[i];
        } else {
            *values[i] = night_lua_table_vec3(state, -1, defaults[i]);
        }
        lua_pop(state, 1);
    }

    lua_getfield(state, table_index, "color");
    if (lua_isnil(state, -1)) {
        *color = night_rgba(255, 255, 255, 255);
    } else {
        luaL_checktype(state, -1, LUA_TTABLE);
        color->r = night_lua_table_color_channel(state, -1, "r", 1);
        color->g = night_lua_table_color_channel(state, -1, "g", 2);
        color->b = night_lua_table_color_channel(state, -1, "b", 3);
        color->a = night_lua_table_color_channel(state, -1, "a", 4);
    }
    lua_pop(state, 1);
}

static int night_lua_clear(lua_State* state) {
    night_app_clear(night_lua_color(state, 1));
    return 0;
}

static int night_lua_set_camera(lua_State* state) {
    NightVec3 eye = {
        night_lua_number(state, 1),
        night_lua_number(state, 2),
        night_lua_number(state, 3)
    };
    NightVec3 target = {
        night_lua_number(state, 4),
        night_lua_number(state, 5),
        night_lua_number(state, 6)
    };
    night_app_set_camera(eye, target, night_lua_number(state, 7));
    return 0;
}

static int night_lua_draw_grid(lua_State* state) {
    int32_t half_extent = night_lua_integer(state, 1);
    float step = night_lua_number(state, 2);
    night_app_draw_grid(half_extent, step, night_lua_color(state, 3));
    return 0;
}

static int night_lua_draw_cube(lua_State* state) {
    if (lua_istable(state, 1)) {
        NightVec3 position;
        NightVec3 rotation;
        NightVec3 scale;
        NightColor color;
        night_lua_table_transform(
            state, 1, &position, &rotation, &scale, &color
        );
        night_app_draw_cube(position, rotation, scale, color);
        return 0;
    }

    NightVec3 position = {
        night_lua_number(state, 1),
        night_lua_number(state, 2),
        night_lua_number(state, 3)
    };
    NightVec3 rotation = {
        night_lua_number(state, 4),
        night_lua_number(state, 5),
        night_lua_number(state, 6)
    };
    NightVec3 scale = {
        night_lua_number(state, 7),
        night_lua_number(state, 8),
        night_lua_number(state, 9)
    };
    night_app_draw_cube(position, rotation, scale, night_lua_color(state, 10));
    return 0;
}

static int night_lua_model_gc(lua_State* state) {
    NightLuaModel* handle = (NightLuaModel*)luaL_checkudata(state, 1, "Night.Model");
    night_model_destroy(handle->model);
    handle->model = NULL;
    return 0;
}

static int night_lua_load_model(lua_State* state) {
    const char* asset_path = luaL_checkstring(state, 1);
    NightLuaModel* handle = (NightLuaModel*)lua_newuserdatauv(
        state, sizeof(*handle), 0
    );
    handle->model = NULL;
    luaL_getmetatable(state, "Night.Model");
    lua_setmetatable(state, -2);
    handle->model = night_model_load_obj(asset_path);
    if (!handle->model) {
        return luaL_error(
            state, "could not load OBJ asset '%s'; check that it is packed in assets.pak "
            "and contains valid vertices and faces", asset_path
        );
    }
    return 1;
}

static int night_lua_draw_model(lua_State* state) {
    NightLuaModel* handle = (NightLuaModel*)luaL_checkudata(state, 1, "Night.Model");
    if (!handle->model) {
        return luaL_error(state, "cannot draw a released OBJ model");
    }
    NightVec3 position;
    NightVec3 rotation;
    NightVec3 scale;
    NightColor color;
    night_lua_table_transform(state, 2, &position, &rotation, &scale, &color);
    night_app_draw_model(handle->model, position, rotation, scale, color);
    return 0;
}

static int night_lua_font_gc(lua_State* state) {
    NightLuaFont* handle = (NightLuaFont*)luaL_checkudata(state, 1, "Night.Font");
    night_font_destroy(handle->font);
    handle->font = NULL;
    return 0;
}

static int night_lua_font_load(lua_State* state) {
    const char* asset_path = luaL_checkstring(state, 1);
    int32_t pixel_height = night_lua_integer(state, 2);
    NightLuaFont* handle = (NightLuaFont*)lua_newuserdatauv(
        state, sizeof(*handle), 0
    );
    handle->font = NULL;
    luaL_getmetatable(state, "Night.Font");
    lua_setmetatable(state, -2);
    handle->font = night_font_load(asset_path, pixel_height);
    if (!handle->font) {
        return luaL_error(
            state, "could not load TrueType font '%s'; check that it is a valid "
            "trusted .ttf asset in assets.pak and that its pixel height is 1..128",
            asset_path
        );
    }
    return 1;
}

static NightFont* night_lua_check_font(lua_State* state, int index) {
    NightLuaFont* handle = (NightLuaFont*)luaL_checkudata(state, index, "Night.Font");
    if (!handle->font) {
        luaL_argerror(state, index, "font has been released");
    }
    return handle->font;
}

static int night_lua_font_draw(lua_State* state) {
    NightFont* font = night_lua_check_font(state, 1);
    night_font_draw(
        font, night_lua_number(state, 2), night_lua_number(state, 3),
        luaL_checkstring(state, 4), night_lua_number(state, 5),
        night_lua_color(state, 6)
    );
    return 0;
}

static int night_lua_font_measure(lua_State* state) {
    NightFont* font = night_lua_check_font(state, 1);
    lua_pushnumber(
        state, night_font_measure(
            font, luaL_checkstring(state, 2), night_lua_number(state, 3)
        )
    );
    return 1;
}

static int night_lua_haptics_gc(lua_State* state) {
    NightLuaHaptics* handle =
        (NightLuaHaptics*)luaL_checkudata(state, 1, "Night.Haptics");
    night_haptics_destroy(handle->haptics);
    handle->haptics = NULL;
    return 0;
}

static int night_lua_haptics_load(lua_State* state) {
    const char* asset_path = luaL_checkstring(state, 1);
    NightLuaHaptics* handle = (NightLuaHaptics*)lua_newuserdatauv(
        state, sizeof(*handle), 0
    );
    handle->haptics = night_haptics_create();
    luaL_getmetatable(state, "Night.Haptics");
    lua_setmetatable(state, -2);
    if (!handle->haptics) {
        return luaL_error(state, "could not allocate a haptics chart");
    }
    if (!night_haptics_load(handle->haptics, asset_path)) {
        return luaL_error(
            state, "could not load haptics chart '%s': %s", asset_path,
            night_haptics_error(handle->haptics)
        );
    }
    return 1;
}

static NightHaptics* night_lua_check_haptics(lua_State* state, int index) {
    NightLuaHaptics* handle =
        (NightLuaHaptics*)luaL_checkudata(state, index, "Night.Haptics");
    if (!handle->haptics) {
        luaL_argerror(state, index, "haptics chart has been released");
    }
    return handle->haptics;
}

static int night_lua_haptics_play(lua_State* state) {
    NightHaptics* haptics = night_lua_check_haptics(state, 1);
    int32_t gamepad_index = lua_isnoneornil(state, 2)
        ? -1 : night_lua_integer(state, 2);
    lua_pushboolean(state, night_haptics_play(haptics, gamepad_index));
    return 1;
}

static int night_lua_haptics_update(lua_State* state) {
    NightHaptics* haptics = night_lua_check_haptics(state, 1);
    lua_pushboolean(
        state, night_haptics_update(haptics, night_lua_number(state, 2))
    );
    return 1;
}

static int night_lua_haptics_stop(lua_State* state) {
    night_haptics_stop(night_lua_check_haptics(state, 1));
    return 0;
}

static int night_lua_haptics_count(lua_State* state) {
    lua_pushinteger(state, (lua_Integer)night_haptics_pulse_count(
        night_lua_check_haptics(state, 1)));
    return 1;
}

static int night_lua_haptics_event(lua_State* state) {
    NightHaptics* haptics = night_lua_check_haptics(state, 1);
    lua_Integer event_index = luaL_checkinteger(state, 2);
    size_t event_count = night_haptics_pulse_count(haptics);
    if (event_index < 1 || (uint64_t)event_index > (uint64_t)event_count) {
        return luaL_argerror(state, 2, "event index is outside the chart");
    }

    double start_seconds = 0.0;
    double duration_seconds = 0.0;
    float left = 0.0f;
    float right = 0.0f;
    if (!night_haptics_get_event(haptics, (size_t)(event_index - 1),
                                 &start_seconds, &duration_seconds,
                                 &left, &right)) {
        return luaL_error(state, "could not read haptics chart event");
    }

    lua_createtable(state, 0, 4);
    lua_pushnumber(state, start_seconds);
    lua_setfield(state, -2, "time");
    lua_pushnumber(state, duration_seconds);
    lua_setfield(state, -2, "duration");
    lua_pushnumber(state, left);
    lua_setfield(state, -2, "left");
    lua_pushnumber(state, right);
    lua_setfield(state, -2, "right");
    return 1;
}

static int night_lua_video_gc(lua_State* state) {
    NightLuaVideo* handle =
        (NightLuaVideo*)luaL_checkudata(state, 1, "Night.Video");
    night_video_sprite_destroy(handle->video);
    handle->video = NULL;
    return 0;
}

static int night_lua_video_load(lua_State* state) {
    const char* asset_path = luaL_checkstring(state, 1);
    NightLuaVideo* handle = (NightLuaVideo*)lua_newuserdatauv(
        state, sizeof(*handle), 0
    );
    handle->video = NULL;
    luaL_getmetatable(state, "Night.Video");
    lua_setmetatable(state, -2);
    handle->video = night_video_sprite_create();
    if (!handle->video) {
        return luaL_error(state, "could not allocate a video sprite");
    }
    if (!night_video_sprite_load(handle->video, asset_path)) {
        return luaL_error(
            state, "could not load video asset '%s': %s", asset_path,
            night_video_sprite_error(handle->video)
        );
    }
    return 1;
}

static NightVideoSprite* night_lua_check_video(lua_State* state, int index) {
    NightLuaVideo* handle =
        (NightLuaVideo*)luaL_checkudata(state, index, "Night.Video");
    if (!handle->video) {
        luaL_argerror(state, index, "video sprite has been released");
    }
    return handle->video;
}

static int night_lua_video_play(lua_State* state) {
    NightVideoSprite* video = night_lua_check_video(state, 1);
    bool loop = lua_toboolean(state, 2) != 0;
    lua_pushboolean(state, night_video_sprite_play(video, loop));
    return 1;
}

static int night_lua_video_pause(lua_State* state) {
    night_video_sprite_pause(night_lua_check_video(state, 1));
    return 0;
}

static int night_lua_video_resume(lua_State* state) {
    night_video_sprite_resume(night_lua_check_video(state, 1));
    return 0;
}

static int night_lua_video_stop(lua_State* state) {
    night_video_sprite_stop(night_lua_check_video(state, 1));
    return 0;
}

static int night_lua_video_seek(lua_State* state) {
    NightVideoSprite* video = night_lua_check_video(state, 1);
    double seconds = luaL_checknumber(state, 2);
    lua_pushboolean(state, night_video_sprite_seek(video, seconds));
    return 1;
}

static int night_lua_video_update(lua_State* state) {
    night_video_sprite_update(
        night_lua_check_video(state, 1), night_lua_number(state, 2));
    return 0;
}

static int night_lua_video_set_position(lua_State* state) {
    night_video_sprite_set_position(
        night_lua_check_video(state, 1), night_lua_number(state, 2),
        night_lua_number(state, 3));
    return 0;
}

static int night_lua_video_set_size(lua_State* state) {
    lua_pushboolean(state, night_video_sprite_set_size(
        night_lua_check_video(state, 1), night_lua_number(state, 2),
        night_lua_number(state, 3)));
    return 1;
}

static int night_lua_video_draw(lua_State* state) {
    night_video_sprite_draw(night_lua_check_video(state, 1));
    return 0;
}

static int night_lua_video_status(lua_State* state) {
    static const char* statuses[] = {
        "empty", "ready", "playing", "paused", "ended", "error"
    };
    NightVideoSpriteStatus status =
        night_video_sprite_status(night_lua_check_video(state, 1));
    if ((unsigned)status >= sizeof(statuses) / sizeof(statuses[0])) {
        return luaL_error(state, "video sprite returned an invalid status");
    }
    lua_pushstring(state, statuses[status]);
    return 1;
}

static int night_lua_video_time(lua_State* state) {
    lua_pushnumber(state,
        night_video_sprite_time(night_lua_check_video(state, 1)));
    return 1;
}

static int night_lua_video_duration(lua_State* state) {
    lua_pushnumber(state,
        night_video_sprite_duration(night_lua_check_video(state, 1)));
    return 1;
}

static int night_lua_video_error(lua_State* state) {
    lua_pushstring(state,
        night_video_sprite_error(night_lua_check_video(state, 1)));
    return 1;
}

static int night_lua_audio_play_wav(lua_State* state) {
    const char* asset_path = luaL_checkstring(state, 1);
    bool loop = lua_toboolean(state, 2) != 0;
    lua_pushboolean(state, night_audio_play_wav(asset_path, loop));
    return 1;
}

static int night_lua_audio_stop_wav(lua_State* state) {
    (void)state;
    night_audio_stop_wav();
    return 0;
}

static int night_lua_audio_wav_duration(lua_State* state) {
    lua_pushnumber(
        state, night_audio_wav_duration(luaL_checkstring(state, 1))
    );
    return 1;
}

static int night_lua_draw_rect(lua_State* state) {
    NightRect rect = {
        night_lua_number(state, 1),
        night_lua_number(state, 2),
        night_lua_number(state, 3),
        night_lua_number(state, 4)
    };
    night_app_draw_rect_2d(rect, night_lua_color(state, 5));
    return 0;
}

static int night_lua_draw_gradient_rect(lua_State* state) {
    NightRect rect = {
        night_lua_number(state, 1),
        night_lua_number(state, 2),
        night_lua_number(state, 3),
        night_lua_number(state, 4)
    };
    night_app_draw_gradient_rect_2d(
        rect, night_lua_color(state, 5), night_lua_color(state, 9),
        night_lua_color(state, 13), night_lua_color(state, 17));
    return 0;
}

static int night_lua_draw_circle(lua_State* state) {
    NightVec2 center = {
        night_lua_number(state, 1),
        night_lua_number(state, 2)
    };
    night_app_draw_circle_2d(
        center, night_lua_number(state, 3), night_lua_color(state, 4)
    );
    return 0;
}

static int night_lua_label(lua_State* state) {
    float x = night_lua_number(state, 1);
    float y = night_lua_number(state, 2);
    const char* text = luaL_checkstring(state, 3);
    float scale = night_lua_number(state, 4);
    night_ui_label(x, y, text, scale, night_lua_color(state, 5));
    return 0;
}

static int night_lua_key_down(lua_State* state) {
    lua_pushboolean(state, night_key_down(night_lua_integer(state, 1)));
    return 1;
}

static int night_lua_key_pressed(lua_State* state) {
    lua_pushboolean(state, night_key_pressed(night_lua_integer(state, 1)));
    return 1;
}

static int night_lua_mouse_clicked(lua_State* state) {
    lua_pushboolean(state, night_mouse_clicked(night_lua_integer(state, 1)));
    return 1;
}

static int night_lua_gamepad_connected(lua_State* state) {
    lua_pushboolean(state, night_gamepad_connected(night_lua_integer(state, 1)));
    return 1;
}

static int night_lua_gamepad_button_pressed(lua_State* state) {
    int32_t gamepad = night_lua_integer(state, 1);
    NightGamepadButton button =
        (NightGamepadButton)night_lua_integer(state, 2);
    lua_pushboolean(state, night_gamepad_button_pressed(gamepad, button));
    return 1;
}

static int night_lua_gamepad_button_down(lua_State* state) {
    int32_t gamepad = night_lua_integer(state, 1);
    NightGamepadButton button =
        (NightGamepadButton)night_lua_integer(state, 2);
    lua_pushboolean(state, night_gamepad_button_down(gamepad, button));
    return 1;
}

static int night_lua_gamepad_rumble(lua_State* state) {
    lua_pushboolean(state, night_gamepad_rumble(
        night_lua_integer(state, 1),
        night_lua_number(state, 2),
        night_lua_number(state, 3),
        night_lua_number(state, 4)
    ));
    return 1;
}

static int night_lua_vibrate(lua_State* state) {
    lua_pushboolean(state, night_vibrate(
        night_lua_number(state, 1),
        night_lua_number(state, 2)
    ));
    return 1;
}

static int night_lua_touch_count(lua_State* state) {
    lua_pushinteger(state, (lua_Integer)night_touch_count());
    return 1;
}

static int night_lua_touch_get(lua_State* state) {
    lua_Integer point_index = luaL_checkinteger(state, 1);
    size_t point_count = night_touch_count();
    if (point_index < 1 || (uint64_t)point_index > (uint64_t)point_count) {
        lua_pushnil(state);
        return 1;
    }

    NightTouchPoint point;
    if (!night_touch_get((size_t)(point_index - 1), &point)) {
        lua_pushnil(state);
        return 1;
    }

    lua_createtable(state, 0, 6);
    lua_pushinteger(state, point.id);
    lua_setfield(state, -2, "id");
    lua_pushnumber(state, point.position.x);
    lua_setfield(state, -2, "x");
    lua_pushnumber(state, point.position.y);
    lua_setfield(state, -2, "y");
    lua_pushboolean(state, point.active);
    lua_setfield(state, -2, "active");
    lua_pushboolean(state, point.pressed);
    lua_setfield(state, -2, "pressed");
    lua_pushboolean(state, point.released);
    lua_setfield(state, -2, "released");
    return 1;
}

static int night_lua_mouse_position(lua_State* state) {
    NightVec2 position = night_mouse_pos();
    lua_pushnumber(state, position.x);
    lua_pushnumber(state, position.y);
    return 2;
}

static int night_lua_time(lua_State* state) {
    (void)state;
    lua_pushnumber(state, night_get_time());
    return 1;
}

static int night_lua_delta_time(lua_State* state) {
    (void)state;
    lua_pushnumber(state, night_get_delta_time());
    return 1;
}

static int night_lua_window_width(lua_State* state) {
    (void)state;
    lua_pushinteger(state, night_get_width());
    return 1;
}

static int night_lua_window_height(lua_State* state) {
    (void)state;
    lua_pushinteger(state, night_get_height());
    return 1;
}

static int night_lua_set_rain_intensity(lua_State* state) {
    bool result = night_set_rain_intensity(night_lua_number(state, 1));
    lua_pushboolean(state, result);
    return 1;
}

static int night_lua_rain_intensity(lua_State* state) {
    (void)state;
    lua_pushnumber(state, night_get_rain_intensity());
    return 1;
}

static int night_lua_request_close(lua_State* state) {
    (void)state;
    night_request_close();
    return 0;
}

static void night_lua_register_function(
    lua_State* state, const char* name, lua_CFunction function
) {
    lua_pushcfunction(state, function);
    lua_setfield(state, -2, name);
}

static void night_lua_register_api(lua_State* state) {
    static const luaL_Reg functions[] = {
        {"clear", night_lua_clear},
        {"set_camera", night_lua_set_camera},
        {"draw_grid", night_lua_draw_grid},
        {"draw_cube", night_lua_draw_cube},
        {"load_model", night_lua_load_model},
        {"draw_model", night_lua_draw_model},
        {"draw_rect", night_lua_draw_rect},
        {"draw_gradient_rect", night_lua_draw_gradient_rect},
        {"draw_circle", night_lua_draw_circle},
        {"label", night_lua_label},
        {"key_down", night_lua_key_down},
        {"key_pressed", night_lua_key_pressed},
        {"mouse_clicked", night_lua_mouse_clicked},
        {"gamepad_connected", night_lua_gamepad_connected},
        {"gamepad_button_pressed", night_lua_gamepad_button_pressed},
        {"gamepad_button_down", night_lua_gamepad_button_down},
        {"gamepad_rumble", night_lua_gamepad_rumble},
        {"vibrate", night_lua_vibrate},
        {"touch_count", night_lua_touch_count},
        {"touch_get", night_lua_touch_get},
        {"mouse_position", night_lua_mouse_position},
        {"time", night_lua_time},
        {"delta_time", night_lua_delta_time},
        {"window_width", night_lua_window_width},
        {"window_height", night_lua_window_height},
        {"set_rain_intensity", night_lua_set_rain_intensity},
        {"rain_intensity", night_lua_rain_intensity},
        {"request_close", night_lua_request_close},
        {NULL, NULL}
    };
    static const luaL_Reg graphics_functions[] = {
        {"clear", night_lua_clear},
        {"camera", night_lua_set_camera},
        {"grid", night_lua_draw_grid},
        {"cube", night_lua_draw_cube},
        {"model", night_lua_draw_model},
        {"rect", night_lua_draw_rect},
        {"gradient_rect", night_lua_draw_gradient_rect},
        {"circle", night_lua_draw_circle},
        {"label", night_lua_label},
        {NULL, NULL}
    };
    luaL_newmetatable(state, "Night.Model");
    lua_pushcfunction(state, night_lua_model_gc);
    lua_setfield(state, -2, "__gc");
    lua_pop(state, 1);
    luaL_newmetatable(state, "Night.Font");
    lua_pushcfunction(state, night_lua_font_gc);
    lua_setfield(state, -2, "__gc");
    lua_newtable(state);
    night_lua_register_function(state, "draw", night_lua_font_draw);
    night_lua_register_function(state, "measure", night_lua_font_measure);
    lua_setfield(state, -2, "__index");
    lua_pop(state, 1);
    luaL_newmetatable(state, "Night.Haptics");
    lua_pushcfunction(state, night_lua_haptics_gc);
    lua_setfield(state, -2, "__gc");
    lua_newtable(state);
    night_lua_register_function(state, "play", night_lua_haptics_play);
    night_lua_register_function(state, "update", night_lua_haptics_update);
    night_lua_register_function(state, "stop", night_lua_haptics_stop);
    night_lua_register_function(state, "count", night_lua_haptics_count);
    night_lua_register_function(state, "event", night_lua_haptics_event);
    lua_setfield(state, -2, "__index");
    lua_pop(state, 1);
    luaL_newmetatable(state, "Night.Video");
    lua_pushcfunction(state, night_lua_video_gc);
    lua_setfield(state, -2, "__gc");
    lua_newtable(state);
    night_lua_register_function(state, "play", night_lua_video_play);
    night_lua_register_function(state, "pause", night_lua_video_pause);
    night_lua_register_function(state, "resume", night_lua_video_resume);
    night_lua_register_function(state, "stop", night_lua_video_stop);
    night_lua_register_function(state, "seek", night_lua_video_seek);
    night_lua_register_function(state, "update", night_lua_video_update);
    night_lua_register_function(state, "set_position", night_lua_video_set_position);
    night_lua_register_function(state, "set_size", night_lua_video_set_size);
    night_lua_register_function(state, "draw", night_lua_video_draw);
    night_lua_register_function(state, "status", night_lua_video_status);
    night_lua_register_function(state, "time", night_lua_video_time);
    night_lua_register_function(state, "duration", night_lua_video_duration);
    night_lua_register_function(state, "error", night_lua_video_error);
    lua_setfield(state, -2, "__index");
    lua_pop(state, 1);
    lua_newtable(state);
    for (const luaL_Reg* function = functions; function->name; ++function) {
        night_lua_register_function(state, function->name, function->func);
    }
    lua_newtable(state);
    night_lua_register_function(state, "load", night_lua_load_model);
    lua_setfield(state, -2, "model");
    lua_newtable(state);
    night_lua_register_function(state, "load", night_lua_font_load);
    night_lua_register_function(state, "draw", night_lua_font_draw);
    night_lua_register_function(state, "measure", night_lua_font_measure);
    lua_setfield(state, -2, "font");
    lua_newtable(state);
    night_lua_register_function(state, "load", night_lua_haptics_load);
    night_lua_register_function(state, "play", night_lua_haptics_play);
    night_lua_register_function(state, "update", night_lua_haptics_update);
    night_lua_register_function(state, "stop", night_lua_haptics_stop);
    night_lua_register_function(state, "count", night_lua_haptics_count);
    night_lua_register_function(state, "event", night_lua_haptics_event);
    lua_setfield(state, -2, "haptics");
    lua_newtable(state);
    night_lua_register_function(state, "load", night_lua_video_load);
    lua_setfield(state, -2, "video");
    lua_newtable(state);
    night_lua_register_function(state, "play_wav", night_lua_audio_play_wav);
    night_lua_register_function(state, "stop_wav", night_lua_audio_stop_wav);
    night_lua_register_function(state, "wav_duration", night_lua_audio_wav_duration);
    lua_setfield(state, -2, "audio");
    lua_newtable(state);
    for (const luaL_Reg* function = graphics_functions;
         function->name; ++function) {
        night_lua_register_function(state, function->name, function->func);
    }
    lua_setfield(state, -2, "graphics");
    lua_newtable(state);
#define NIGHT_LUA_KEY(name, value) \
    lua_pushinteger(state, value); \
    lua_setfield(state, -2, name)
    NIGHT_LUA_KEY("W", NIGHT_KEY_W);
    NIGHT_LUA_KEY("A", NIGHT_KEY_A);
    NIGHT_LUA_KEY("S", NIGHT_KEY_S);
    NIGHT_LUA_KEY("D", NIGHT_KEY_D);
    NIGHT_LUA_KEY("SPACE", NIGHT_KEY_SPACE);
    NIGHT_LUA_KEY("ESCAPE", NIGHT_KEY_ESCAPE);
    NIGHT_LUA_KEY("ENTER", NIGHT_KEY_ENTER);
    NIGHT_LUA_KEY("LEFT", NIGHT_KEY_LEFT);
    NIGHT_LUA_KEY("RIGHT", NIGHT_KEY_RIGHT);
    NIGHT_LUA_KEY("UP", NIGHT_KEY_UP);
    NIGHT_LUA_KEY("DOWN", NIGHT_KEY_DOWN);
#undef NIGHT_LUA_KEY
    lua_setfield(state, -2, "keys");
    lua_newtable(state);
    lua_pushinteger(state, NIGHT_GAMEPAD_BUTTON_A);
    lua_setfield(state, -2, "A");
    lua_pushinteger(state, NIGHT_GAMEPAD_BUTTON_B);
    lua_setfield(state, -2, "B");
    lua_pushinteger(state, NIGHT_GAMEPAD_BUTTON_X);
    lua_setfield(state, -2, "X");
    lua_pushinteger(state, NIGHT_GAMEPAD_BUTTON_Y);
    lua_setfield(state, -2, "Y");
    lua_setfield(state, -2, "gamepad_buttons");
    lua_setglobal(state, "night");
}

static void night_lua_report_message(const char* context, const char* message) {
    fprintf(stderr, "[Night Lua] %s: %s\n", context, message ? message : "unknown error");
#if defined(_WIN32)
    char diagnostic[2048];
    snprintf(
        diagnostic, sizeof(diagnostic), "[Night Lua] %s:\n%s",
        context, message ? message : "unknown error"
    );
    MessageBoxA(NULL, diagnostic, "NightFramework Lua Error", MB_OK | MB_ICONERROR);
#endif
}

static void night_lua_report_error(lua_State* state, const char* context) {
    night_lua_report_message(context, lua_tostring(state, -1));
    lua_pop(state, 1);
}

static int night_lua_call(
    NightLuaGame* game, const char* name, bool pass_delta_time, float delta_time
) {
    lua_State* state = game->state;
    lua_getglobal(state, name);
    if (lua_isnil(state, -1)) {
        lua_pop(state, 1);
        return 0;
    }
    if (!lua_isfunction(state, -1)) {
        char message[256];
        snprintf(message, sizeof(message), "Callback '%s' must be a function.", name);
        night_lua_report_message("Invalid Lua callback", message);
        lua_pop(state, 1);
        game->failed = true;
        night_request_close();
        return -1;
    }
    if (pass_delta_time) {
        lua_pushnumber(state, delta_time);
    }
    if (lua_pcall(state, pass_delta_time ? 1 : 0, 0, 0) != LUA_OK) {
        night_lua_report_error(state, name);
        game->failed = true;
        night_request_close();
        return -1;
    }
    return 0;
}

static void night_lua_on_init(void* user_data) {
    NightLuaGame* game = (NightLuaGame*)user_data;
    night_lua_call(game, "on_init", false, 0.0f);
}

static void night_lua_on_update(float delta_time, void* user_data) {
    NightLuaGame* game = (NightLuaGame*)user_data;
    night_lua_call(game, "on_update", true, delta_time);
}

static void night_lua_on_render(void* user_data) {
    NightLuaGame* game = (NightLuaGame*)user_data;
    night_lua_call(game, "on_render", false, 0.0f);
}

static void night_lua_on_shutdown(void* user_data) {
    NightLuaGame* game = (NightLuaGame*)user_data;
    night_lua_call(game, "on_shutdown", false, 0.0f);
}

NIGHT_API int night_run_lua_game(const NightConfig* config, const char* script_path) {
    if (!config || !script_path || !script_path[0]) {
        fprintf(stderr, "[Night Lua] A game config and script path are required.\n");
        return -1;
    }

    lua_State* state = luaL_newstate();
    if (!state) {
        fprintf(stderr, "[Night Lua] Could not create the Lua 5.4 runtime.\n");
        return -1;
    }
    luaL_openlibs(state);
    night_lua_register_api(state);
    if (luaL_loadfile(state, script_path) != LUA_OK ||
        lua_pcall(state, 0, 0, 0) != LUA_OK) {
        night_lua_report_error(state, script_path);
        lua_close(state);
        return -1;
    }

    NightLuaGame game = {state, false};
    NightGameCallbacks callbacks = {
        night_lua_on_init,
        night_lua_on_update,
        night_lua_on_render,
        night_lua_on_shutdown,
        &game
    };
    int result = night_run_game(config, &callbacks);
    lua_close(state);
    return game.failed ? -1 : result;
}
