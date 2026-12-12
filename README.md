# NightFramework

NightFramework is a small C/C++ framework with C%, Lua 5.4, and Android NDK
app builds. Its C++ helpers are in `<night/night.hpp>`.

## Current status

- **Windows:** native Win32 window, DirectX 11 swap chain and HLSL shaders, with
  GDI CPU fallback.
- FXAA is enabled by default on the software, Web, Metal, and DirectX 11
  presentation paths; applications can disable it with
  `config.antialiasing = NIGHT_ANTIALIASING_NONE` or `night_set_antialiasing()`.
- The rain post-process can be enabled on all presentation paths with
  `config.rain_intensity` or `night_set_rain_intensity()`. Its intensity ranges
  from 0 (off) to 1; DirectX 11 applies it after the PBR and UI passes.
- DirectX 11 can use DXR ray-traced shadows for PBR geometry on compatible
  hardware. Other GPUs and platforms retain the rasterized shadow-map path;
  `config.enable_ray_traced_shadows` or `night_set_ray_traced_shadows()` controls
  the optional DXR path.
- Existing 2D drawing and the compatibility 3D API rasterize on the CPU.
  Windows DX11 additionally exposes GPU-rendered PBR drawing for cubes and
  triangle-list `NightModel` meshes, with GGX lighting, PCF directional shadows,
  distance fog, and ACES tone mapping. PBR materials require the native window
  style; the full general-purpose GPU scene renderer and other GPU backends are
  not yet ported.
- PNG sprites are decoded by Windows Imaging Component and drawn by the CPU
  framebuffer.
- Packed TrueType fonts can be rasterized and drawn in the UI or from Lua;
  Night uses the bundled `stb_truetype` v1.26 implementation and keeps the
  built-in bitmap font as the default.
- Sparrow XML atlases and layered Animate Texture Atlases can drive timed,
  transformed sprite animations. HTTP(S) downloads can be held in `NightMemory`
  on Windows and WebAssembly; its aggregate memory budget defaults to 256 MiB.
- `assets.pak` is a deterministic, uncompressed Night asset archive. The app
  builder creates it from the project's `assets/` directory.
- C++ `Sprite` objects can load packed PNG assets, play Sparrow/Animate atlas
  animations, and scale sprites; `AppLayer.add(sprite)` draws them.
- `SystemUI::snackBar` draws themed snackbars using
  the Material You, Material Expressive, or LiquidGlass palette.
- Windows uses the native Win32 window. Liquid Glass remains an optional
  themed canvas style inside that native window.
- WebAssembly uses Emscripten, an HTML canvas, a WebGL 2 texture presentation
  backend (with the CPU rasterizer),
  browser keyboard/pointer/multi-touch input, and the browser Gamepad API.
  Night Audio plays packed OGG files through the browser; device vibration and
  gamepad rumble are used when the browser and hardware expose those APIs.
- Android apps use `NativeActivity`, the NDK, and the same C/C++ engine sources;
  APK builds package the native shared library and assets without Java/Kotlin
  game templates.
- Linux has a native X11/Wayland window host and CPU framebuffer presentation.
  Its C/C++ builds use the system CMake/compiler toolchain, and gamepads use
  the kernel joystick interface when `/dev/input/js*` devices are accessible.
- macOS has a native AppKit host and Metal framebuffer presentation; the
  Objective-C and C/C++ targets use the Apple system toolchain. Apple input
  uses GameController; iOS and macOS expose touch contacts.
- iOS has a UIKit/Metal host and a Swift game entry point with an Objective-C
  bridge. Build/signing requires Xcode on macOS; the CLI builds an unsigned app.
- Xbox and Switch native backends are not implemented. Xbox requires its
  platform SDK/host integration; Switch testing requires an authorized SDK and
  target hardware. Neither console toolchain is available in this repository
  environment.
- Night Audio provides its software event mixer plus Windows and browser OGG
  playback. iOS decodes bundled OGG with stb_vorbis and can generate optional
  Core Haptics cues from the track's amplitude envelope. Native music playback
  for Android, macOS, and Linux is still pending.

## Build on Windows

For the standalone framework library and its examples, install CMake and Visual
Studio with the C/C++ workload and Windows SDK, then run from the project
directory:

```powershell
cmake -S . -B build
cmake --build build --config Release
```

This builds the static library, the C and C++ examples,
`night_sparrow_atlas_example`, `night_animate_atlas_example`, and
`night_rain_example`. On Windows, it also builds `night_forest_game`, an
original 3D forest exploration sample with keyboard/gamepad movement, a
crosshair, procedural audio, and controller rumble on tree collisions. The
atlas examples expect local assets in `assets.pak`;
see their sections below. The
default backend is DirectX 11; if initializing
it fails, the framework reports the failure and uses its CPU/GDI fallback.
`night_rain_example` runs the C example with the rain effect enabled.
When the WebView2 native SDK is available, Windows also builds
`night_webview_sprite_example`. It loads Google in an embedded WebView and
periodically captures the page into a `NightSprite` shown beside it. The
WebView2 Runtime must be installed; CMake detects the SDK in the NuGet cache or
accepts its native package path through `-DNIGHT_WEBVIEW2_ROOT=...`.

`night_sprite_set_pixels()` updates a sprite from copied row-major RGBA8 pixels,
which is useful for generated images and rendered-frame captures.

## Create and build an app

The Night CLI reads `app.toml` and routes source code to its compiler: C/C++
are built with Visual Studio MSBuild, `.cp` is transpiled to C++ by the
configured C% `cpct.py`, and `.lua` apps run on the bundled Lua 5.4.8 runtime,
with no system Lua installation required. Lua is supported on Windows, Linux,
and macOS. All generated native code is linked to NightFramework.
Python 3.11+, Visual Studio with the C++ workload, and the Windows SDK are
required. No Windows App SDK runtime is needed. C% builds need their compiler
backend installed. Lua app builds compile the
vendored runtime into NightFramework; its license is in
`third_party/lua-5.4.8/doc/readme.html`.

Android projects use a C/C++ `NativeActivity` host, `android_native_app_glue`,
and the Android NDK. Configure `ANDROID_HOME` and `ANDROID_NDK_HOME`, then create
one with `python D:\NightFramework\tools\night.py new C:\AppAndroid --language cpp --platform android`.
The APK packages the native shared library, asset archive, input handling, and
NativeActivity manifest; no Java/Kotlin game source is generated.

HarmonyOS 5–7 native application hosting is not implemented yet; it is a
separate target from Android and does not use Android compatibility mode.

Linux, macOS, and iOS builds use CMake and the platform's system toolchain.
Linux requires a Linux host with a C/C++ compiler; X11 and Wayland development
packages are detected when available. macOS and iOS require macOS; iOS also
requires Xcode. These targets cannot be cross-built from Windows by this CLI.
Create platform-specific starter projects with `--platform linux`,
`--platform macos`, or `--platform ios`; use `--language objc` for the macOS
Objective-C template and `--language swift` for the iOS Swift template.

Create the default project at `C:\App`, then build or run it:

```powershell
python D:\NightFramework\tools\night.py new C:\App --language cpp
python D:\NightFramework\tools\night.py build C:\App
python D:\NightFramework\tools\night.py run C:\App
```

Create a Lua starter app with
`python D:\NightFramework\tools\night.py new C:\LuaApp --language lua`.
The generated `src/main.lua` loads `scenes/MainScene.lua`, and both files are
staged alongside the built app. Define optional `on_init()`, `on_update(dt)`,
`on_render()`, and `on_shutdown()` functions in Lua; errors are reported and
request the app to close. The `night` table exposes drawing, input, window,
time, rain-intensity, and close-request helpers. For example:

```lua
function on_render()
    night.clear(20, 24, 36, 255)
    if night.key_pressed(night.keys.SPACE) then
        night.set_rain_intensity(0.5)
    end
end
```

The full drawing helpers include `night.set_camera`, `night.draw_grid`,
`night.draw_cube`, `night.draw_rect`, `night.draw_gradient_rect`,
`night.draw_circle`, and `night.label`.
`night.draw_gradient_rect(x, y, w, h, topLeft, topRight, bottomLeft,
bottomRight)` takes four RGBA colors as four channel arguments each; the
namespaced form is `night.graphics.gradient_rect(...)`. The C++ wrapper exposes
`AppLayer::drawGradientRect2D`.
`night.draw_cube` keeps its positional arguments and also accepts a transform
table. Their namespaced forms are under `night.graphics`, for example
`night.graphics.cube({...})`. OBJ files in `assets/` are loaded from
`assets.pak` with `night.model.load("models/cube.obj")`, then drawn with
`night.graphics.model`:

```lua
local model

function on_init()
    model = night.model.load("models/cube.obj")
end

function on_render()
    night.graphics.model(model, {
        position = {x = 0, y = 0, z = 0},
        rotation = {x = 0, y = 0, z = 0},
        scale = {x = 1, y = 1, z = 1},
        color = {r = 255, g = 255, b = 255, a = 255}
    })
end
```

Put trusted TrueType `.ttf` files in `assets/`; the app builder packs them into
`assets.pak`. Load one from Lua with its raster height in pixels, then draw it
with `font:draw(x, y, text, scale, r, g, b, a)`. `font:measure(text, scale)`
returns the rendered width. UTF-8 ASCII and Latin-1 characters are supported;
other codepoints present in the font are rasterized and cached on demand (up to
1024 additional glyphs per font); missing glyphs use `?`.

```lua
local title_font

function on_init()
    title_font = night.font.load("fonts/title.ttf", 32)
end

function on_render()
    night.clear(20, 24, 36, 255)
    title_font:draw(24, 24, "YARARA", 1.0, 245, 240, 220, 255)
end
```

The C API exposes `night_font_load`, `night_font_draw`, `night_font_measure`,
and `night_font_destroy`; `night::Font` provides a C++ wrapper. Font height is
limited to 128 pixels and draw scale to 32. The bundled rasterizer is intended
for trusted project assets, not arbitrary downloaded font files. Its v1.26
source and MIT/public-domain license are in `third_party/stb_truetype.h`.

Lua can play packed PCM/float WAV files on Windows with
`night.audio.play_wav(path, loop)`; `night.audio.wav_duration(path)` returns
their duration, and `night.audio.stop_wav()` stops playback. Haptic charts can
be loaded with `night.haptics.load(path)` and driven through
`chart:play(gamepadIndex)`, `chart:update(dt)`, and `chart:stop()`.

On Windows, packed video assets can be loaded with `night.video.load(path)`.
Use `video:play(loop)`, `video:update(dt)`, `video:set_position(x, y)`,
`video:set_size(width, height)`, and `video:draw()`; `video:duration()`,
`video:time()`, and `video:status()` report playback state. The Media Foundation
backend renders the video and decodes its embedded audio track for playback
through the Windows audio device. Audio is decoded to PCM when the video is
loaded, and playback timing follows the audio clock.

The Lua starter project includes `assets/models/cube.obj` and demonstrates
both model loading and table-based transforms. OBJ geometry and polygon faces
are supported; rotations are in radians, and materials and texture maps are
not currently applied.

The generator does not overwrite existing files. Configure the framework path,
app name, mobile package id, and source entry in `C:\App\app.toml`. Scene code
lives under `scenes/` in the same language as the app and is compiled as source;
scene definitions are not TOML. Put images and other runtime files under
`assets/`; the builder packs them into `assets.pak` and copies it beside the
executable.

Windows builds are placed in `.night/windows/Release/` (or the selected
configuration). The package root contains `App.exe`, `NightFramework.dll`,
`game.dll`, and `assets.pak`; build symbols and import libraries stay under
`.night/msbuild-src/obj/`. DirectX shaders are copied to `runtime/shaders/`.
Linux and macOS executables and their `assets.pak` are placed under
`.night/<platform>/<configuration>/`. iOS builds produce an unsigned `.app`
bundle under `.night/ios/<configuration>/`; signing and device deployment remain
an Xcode step.

For WebAssembly, install the Emscripten SDK (`emcc` and `em++` must be on
`PATH`) and build with `night.py build C:\App --platform web` (or set
`build.platform = "web"` in `app.toml`). C and C++ entry sources
produce `.night/web/` with `NightFramework.wasm`, `game.wasm`, `game.js`, and
`App.html`; the asset archive is embedded into the generated game module.
Serve that folder over HTTP (for example, `python -m http.server 8000
--directory .night/web`) and open `http://localhost:8000/App.html`. The browser
target currently supports C and C++ entry sources; C% needs additional
WebAssembly compiler integration.

For ChromeOS, create a ChromeOS PWA from a C or C++ project with
`python D:\NightFramework\tools\night.py new C:\AppChromeOS --language cpp --platform chromeos`,
then build it with `python D:\NightFramework\tools\night.py build C:\AppChromeOS`.
The output is `.night/chromeos/`, containing the WebAssembly app, a web app
manifest, offline service worker, and generated install icons. Serve this folder
over HTTPS (localhost is allowed for development), open `App.html` in Chrome on
the Chromebook, then choose **Install app** from Chrome. This creates a
WebAssembly-backed PWA, not an APK or Chrome Web Store package; ChromeOS does not
need a separate native compiler or SDK for this target.

The `app.package` value is used as the Android package id and, with the app
name, distinguishes ChromeOS PWA identities. Android debug builds are signed
automatically; release signing is not yet implemented.

For C%, set `toolchains.cpct_python` in `app.toml` (or `CPCT_PYTHON`) to the
path of the C Percentage repository's `cpct.py`.

## Minimal C++ sprite app

```cpp
#include <night/night.hpp>

static night::Sprite wallpaper;

static void on_init(void*) {
    wallpaper.graphics.load("bg.png", night::PNG);
}

static void on_render(void*) {
    night::AppLayer::add(wallpaper);
}

int main() {
    NightConfig config = night_default_config();
    config.title = "My App";
    config.assetsPak = "assets.pak";
    NightGameCallbacks callbacks = {};
    callbacks.on_init = on_init;
    callbacks.on_render = on_render;
    return night_run_game(&config, &callbacks);
}
```

Put `bg.png` under `assets/`; the app builder packs it. The project template
under `scenes/` also shows how to report a missing image with a snackbar.

## Use from C or C++

Link the CMake target `nightframework` and include `<night.h>` in C or
`<night/night.hpp>` in C++. `night_run_game` drives the event/update/render loop.
The C ABI is kept unmangled for C++ callers. Change the canvas style at runtime
with `night_window_set_style(NIGHT_WINDOW_STYLE_LIQUID_GLASS)` or
`night::Framework::setWindowStyle(...)`.

The C `NightMemory` API downloads an HTTP(S) response into an owned memory
buffer on Windows and WebAssembly. Web downloads are asynchronous: poll
`night_memory_status()` until it is `NIGHT_MEMORY_READY` or
`NIGHT_MEMORY_FAILED`, then retrieve the response using `night_memory_data()`.
Browser servers must allow the request through CORS. The global aggregate
budget defaults to 256 MiB, counts completed data and active downloads, and can
be lowered with `night_memory_set_limit()`; the previous limit is retained if
the requested limit is below current usage. Destroy the `NightMemory` handle
after a Web request completes.
To try Sparrow animation with a locally licensed atlas, put
`logo-bumpin.png` and `logo-bumpin.xml` in the app's `assets/` directory, pack
them into `assets.pak`, then build/run `examples/c/sparrow_atlas.c`. Its sample
plays the `"logo bumpin"` frames at 24 FPS; it does not redistribute the
user-provided FNF files.

To try complete Animate clips, pack the three Boyfriend files at the paths
`boyfriend/spritemap1.png`, `boyfriend/spritemap1.json`, and
`boyfriend/Animation.json`, then run `night_animate_atlas_example`. Use Left
and Right to cycle through Idle, Left/Right/Up/Down (and miss) plus Hey, Cheer,
and Scared. The exported layers and nested symbols are composed using the
atlas regions and affine transforms. The example does not redistribute the
user-provided FNF files.

For Windows, iOS, or Web startup music, place the OGG under `assets/` and set
`config.startupMusic = "re.laced.up.ogg"` and
`config.startupMusicVolume = 0.5f`. Night Audio opens the packed asset before
the game callbacks run and stops playback during `night_shutdown`. The same
controls are available at runtime through `night_audio_music_play` or
`night::Audio::playMusic`. On Web, playback waits for the first canvas click or
key press instead of attempting autoplay, which browsers may reject.
To enable iOS-only envelope-based haptics for a song, set
`config.startupMusicHaptics = true` or pass a `NightAudioMusicDesc` with
`musicHaptics = true` to `night::Audio::playMusic`. This uses Core Haptics to
approximate musical accents from the OGG amplitude envelope; it is not Apple's
system Music Haptics catalog/API and requires a device that supports Core Haptics.
The Windows DX11 renderer offers `night_app_draw_cube_pbr` and
`night_app_draw_model_pbr`. `night_model_create` copies a triangle-list mesh;
OBJ-loaded models can be drawn using the same PBR call. Pass a
`NightPBRMaterial` with base color, metallic, roughness, and ambient-occlusion
values. `night_app_set_fog` enables distance fog for PBR geometry. These
features currently require `NIGHT_WINDOW_STYLE_NATIVE`; other backends should
use the existing CPU drawing path. The `night_forest_game` Windows example
uses procedural terrain, a winding trail, varied trees, rocks, foliage, PBR
lighting, camera-fitted 2048px shadows, triplanar procedural materials with
normal detail, dense grass, fog, and FXAA. The scene uses original procedural
meshes because the repository contains no forest asset pack; it is not a
substitute for authored AAA assets. The forest game does not enable the rain
post-process.

The C input API keeps the existing `night_key_*` and `night_mouse_*` queries
and adds `night_gamepad_*` and `night_touch_*`. Gamepad stick axes are in
`[-1, 1]`; trigger axes are in `[0, 1]`. On Windows, Linux, Apple, and Web,
gamepads are polled from their native/system APIs. Android uses NDK touch/key
input and NativeActivity vibration; gamepad rumble is not yet available there.
`night_vibrate` requests phone/browser vibration and `night_gamepad_rumble`
requests controller feedback; both return `false` when the platform or device
does not support the request. Windows XInput rumble, Web Gamepad haptics, and
Android/iOS device vibration are implemented.

Input haptic patterns can be stored as `.haptics` assets using the JSON chart
format produced by the Haptic Chart Editor: `version: 1`, `name`, `bpm`,
`beatsPerBar`, and an `events` array with `atMs`, `durationMs`, `left`, and
`right` values. `night_haptics_load` also accepts `.json` files exported by the
provided Haptic Chart Editor. Event starts must be ordered; overlapping pulses are mixed by
using the strongest value per motor. Durations are at most 10 seconds, charts
at most 24 hours/256 events, and motor values range from 0 to 1. The
standalone `examples/tools/haptics_editor.html` can load a local video as a
visual guide, mark pulses at its current time, play synchronized preview, and
export a `.haptics` file. Pack the exported chart into the app's assets, then
load it with `night_haptics_load`. Pass a gamepad index to control its motors,
or `-1` to use device vibration. Call `night_haptics_update` once per frame
while the pattern is playing, and destroy the handle when finished. Phone
vibration combines the two motor values using the stronger intensity;
unsupported hardware is reported as an error.

```c
NightHaptics* chart = night_haptics_create();
if (chart && night_haptics_load(chart, "yarara.haptics")) {
    night_haptics_play(chart, 0); /* -1 uses device vibration instead */
}

/* In the game's update callback: */
night_haptics_update(chart, delta_time);
```

The `C:\App` sample starts `re.laced.up.ogg` through Night Audio at 50% volume.
Its on-screen controls, `M`/`V` keys, and gamepad `A`/`B` buttons demonstrate
music and haptic feedback; touch uses the same on-screen controls on supported
hosts.

## C% interoperability

C% (`.cp`) compiles to C++17 through `cpct.py`; the CLI integrates the compiler
and links its output to NightFramework. Set `toolchains.cpct_python` in
`app.toml` or the `CPCT_PYTHON` environment variable to the compiler source.
