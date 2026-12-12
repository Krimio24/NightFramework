#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <stdio.h>

static const char yarara_smoke_test[] =
    "local font_loads, draw_calls, rumble_calls = 0, 0, 0; "
    "local video_play_calls, video_draw_calls, menu_audio_calls = 0, 0, 0; "
    "local gradient_calls, guide_label_draws = 0, 0; "
    "local menu_audio_active = false; "
    "local rumble_low, rumble_high = 0, 0; "
    "local font = { "
    "draw = function(_, _, _, text) "
    "draw_calls = draw_calls + 1; "
    "if text == 'JUGAR CON GUIA: YES' then guide_label_draws = guide_label_draws + 1 end end, "
    "measure = function() return 80 end "
    "}; "
    "local chart = { "
    "count = function() return 0 end, "
    "event = function() return nil end, "
    "play = function() return true end, "
    "update = function() return true end, "
    "stop = function() end "
    "}; "
    "local note_chart = { "
    "count = function() return 1 end, "
    "event = function() return { "
    "time = 0, duration = 0.12, left = 0, right = 0 "
    "} end "
    "}; "
    "local video = { "
    "play = function(_, loop) assert(not loop); video_play_calls = video_play_calls + 1; return true end, "
    "seek = function(_, seconds) assert(seconds == 0); return true end, "
    "update = function() end, "
    "set_position = function() end, "
    "set_size = function(_, width, height) return width > 0 and height > 0 end, "
    "draw = function() video_draw_calls = video_draw_calls + 1 end, "
    "duration = function() return 2 end, "
    "error = function() return '' end, "
    "stop = function() end "
    "}; "
    "night.video = { load = function(path) "
    "assert(path == 'yararara_video.mp4'); return video end }; "
    "night.font = { load = function() font_loads = font_loads + 1; return font end }; "
    "night.haptics = { load = function(path) "
    "if path == 'yarara_notes.json' then return note_chart end; "
    "return chart end }; "
    "night.audio = { "
    "play_wav = function(path, loop) "
    "assert(path == 'yarara_inst.wav' and loop); "
    "menu_audio_calls = menu_audio_calls + 1; menu_audio_active = true; return true end, "
    "stop_wav = function() menu_audio_active = false end "
    "}; "
    "night.gamepad_connected = function(index) return index == 0 end; "
    "night.gamepad_button_pressed = function(index) "
    "if night.gamepad_hit_requested and index == 0 then "
    "night.gamepad_hit_requested = false; return true end; return false end; "
    "night.gamepad_rumble = function(index, low, high) "
    "assert(index == 0); rumble_calls = rumble_calls + 1; "
    "rumble_low, rumble_high = low, high; return true end; "
    "night.vibrate = function() return true end; "
    "night.key_pressed = function(key) "
    "if night.start_requested and key == night.keys.ENTER then "
    "night.start_requested = false; return true end; "
    "return false end; "
    "night.window_width = function() return 1280 end; "
    "night.window_height = function() return 720 end; "
    "night.draw_rect = function() end; "
    "night.draw_gradient_rect = function() gradient_calls = gradient_calls + 1 end; "
    "night.draw_circle = function() end; "
    "night.touch_count = function() return 0 end; "
    "night.mouse_clicked = function() return false end; "
    "assert(type(on_init) == 'function' and type(on_update) == 'function'); "
    "on_init(); "
    "assert(menu_audio_calls == 1 and menu_audio_active); "
    "on_render(); "
    "night.start_requested = true; "
    "on_update(1 / 60); "
    "assert(video_play_calls == 1 and not menu_audio_active); "
    "night.gamepad_hit_requested = true; "
    "on_update(1 / 60); "
    "on_render(); "
    "on_update(2.1); "
    "assert(font_loads == 3 and draw_calls > 0 and gradient_calls > 0 "
    "and guide_label_draws > 0 and video_draw_calls > 0 "
    "and menu_audio_calls == 2 and menu_audio_active and rumble_calls == 1 "
    "and rumble_low > 0 and rumble_high > 0)";

static void set_lua_key(lua_State* state, const char* name, int value) {
    lua_pushinteger(state, value);
    lua_setfield(state, -2, name);
}

int main(int argc, char** argv) {
    lua_State* state = luaL_newstate();
    if (!state) return 1;

    luaL_openlibs(state);
    if (argc == 2) {
        lua_newtable(state);
        lua_newtable(state);
        set_lua_key(state, "W", 'W');
        set_lua_key(state, "A", 'A');
        set_lua_key(state, "S", 'S');
        set_lua_key(state, "D", 'D');
        set_lua_key(state, "SPACE", 32);
        set_lua_key(state, "ESCAPE", 27);
        set_lua_key(state, "ENTER", 13);
        lua_setfield(state, -2, "keys");
        lua_newtable(state);
        set_lua_key(state, "A", 1);
        lua_setfield(state, -2, "gamepad_buttons");
        lua_setglobal(state, "night");
        if (luaL_loadfile(state, argv[1]) != LUA_OK ||
            lua_pcall(state, 0, 0, 0) != LUA_OK) {
            fprintf(stderr, "%s\n", lua_tostring(state, -1));
            lua_close(state);
            return 1;
        }
        if (luaL_dostring(state, yarara_smoke_test) != LUA_OK) {
            fprintf(stderr, "%s\n", lua_tostring(state, -1));
            lua_close(state);
            return 1;
        }
    } else if (argc != 1) {
        lua_close(state);
        return 1;
    }

    int result = luaL_dostring(
        state,
        "local values = { 2, 3, 5 }; "
        "assert(values[1] + values[2] == values[3]); "
        "assert(string.upper('night') == 'NIGHT')"
    );
    lua_close(state);
    return result == LUA_OK ? 0 : 1;
}
