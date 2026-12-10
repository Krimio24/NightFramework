# NightFramework

NightFramework is a small C/C++ framework with C% and Haxe-to-C++ app builds.
Its C++ helpers are in `<night/night.hpp>`; Haxe bindings are provided directly
by the framework through Reflaxe/C++.

## Current status

- **Windows:** native Win32 window, DirectX 11 swap chain and HLSL shaders, with
  GDI CPU fallback.
- Existing 2D drawing and the compatibility 3D API rasterize on the CPU.
  Windows DX11 additionally exposes `night_app_draw_cube_pbr`, a GPU-rendered
  metallic/roughness cube path with GGX lighting, PCF directional shadows, and
  ACES tone mapping. PBR materials require the native window style; the full
  general-purpose GPU scene renderer and other GPU backends are not yet ported.
- PNG sprites are decoded by Windows Imaging Component and drawn by the CPU
  framebuffer.
- `assets.pak` is a deterministic, uncompressed Night asset archive. The app
  builder creates it from the project's `assets/` directory.
- C++ `Sprite` objects and Haxe `night.Sprite` bindings can load packed PNG
  assets; `AppLayer.add(sprite)` draws them.
- `SystemUI::snackBar` and Haxe `SystemUI.snackBar` draw themed snackbars using
  the Material You, Material Expressive, or LiquidGlass palette.
- Windows uses the native Win32 window. Liquid Glass remains an optional
  themed canvas style inside that native window.
- WebAssembly uses Emscripten, an HTML canvas, CPU framebuffer presentation,
  browser keyboard/pointer/multi-touch input, and the browser Gamepad API.
  Night Audio plays packed OGG files through the browser; device vibration and
  gamepad rumble are used when the browser and hardware expose those APIs.
  WebGL rendering is not implemented yet.
- Android now has a separate Java runtime and native `Activity`/`Canvas` host.
  It builds an APK with the installed Android SDK and Java toolchain without
  using the NDK; Kotlin entry projects are supported when `kotlinc` is installed.
  Its `NightInput` API covers keyboard, mouse, gamepads, multi-touch, and
  Android device/controller vibration.
- Linux has a native X11/Wayland window host and CPU framebuffer presentation.
  Its C/C++ builds use the system CMake/compiler toolchain, and gamepads use
  the kernel joystick interface when `/dev/input/js*` devices are accessible.
- macOS has a native AppKit host and Metal framebuffer presentation; the
  Objective-C and C/C++ targets use the Apple system toolchain. Apple input
  uses GameController; iOS and macOS expose touch contacts.
- iOS has a UIKit/Metal host and a Swift game entry point with an Objective-C
  bridge. Build/signing requires Xcode on macOS; the CLI builds an unsigned app.
- Xbox and Switch backends are not implemented.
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

This builds the static library and the `night_example_c` and
`night_example_cpp` examples. The default backend is DirectX 11; if initializing
it fails, the framework reports the failure and uses its CPU/GDI fallback.

## Create and build an app

The Night CLI reads `app.toml` and routes source code to its compiler: C/C++
are built with Visual Studio MSBuild, `.cp` is transpiled to C++ by the
configured C% `cpct.py`, and
`.hx` is transpiled through Haxe with `reflaxe` and `reflaxe.cpp`. Haxe apps can
use the framework's `night.Night`, `night.Sprite`, `night.AppLayer`, and
`night.SystemUI` bindings. All generated native code is linked to NightFramework.
Python 3.11+, Visual Studio with the C++ workload, and the Windows SDK are
required. No Windows App SDK runtime is needed. C% and Haxe builds additionally
need their respective compiler/backend installed.

Android projects use Java or Kotlin and the Android SDK build tools (`aapt2`,
`d8`, `zipalign`, and `apksigner`) plus a JDK. They do not compile or link the
C framework and do not require the NDK. Create one with
`python D:\NightFramework\tools\night.py new C:\AppAndroid --language java`;
Kotlin projects use `--language kotlin` and require `kotlinc`.
The APK contains `assets.pak`; `NightAssets.read("image.png")` reads a packed
file and `NightCanvas.drawImage("image.png", x, y, width, height)` draws a
packed bitmap from a Java or Kotlin scene.
The Java and Kotlin starter scenes include a vibration example triggered by
touch, the `V` key, or gamepad `B`.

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
target currently supports C and C++ entry sources; C% and Haxe need additional
WebAssembly compiler integration.

The `app.package` value is used as the Android package id. Android debug
builds are signed automatically; release signing is not yet implemented.

For C%, set `toolchains.cpct_python` in `app.toml` (or `CPCT_PYTHON`) to the
path of the C Percentage repository's `cpct.py`. For Haxe, install Haxe and the
`reflaxe` and `reflaxe.cpp` libraries; the Haxe entry module is inferred from
`app.main` and `toolchains.haxe_class_path`.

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
Android's Java runtime can attach the system `HapticGenerator` to a `MediaPlayer`
audio session on Android 12+ (API 31) devices that support it.

The Windows DX11 renderer also offers `night_app_draw_cube_pbr` and
`night::AppLayer::drawCubePBR`. Pass a `NightPBRMaterial` with base color,
metallic, roughness, and ambient-occlusion values. It currently requires
`NIGHT_WINDOW_STYLE_NATIVE`; other backends should use the existing
`night_app_draw_cube` path.

The C input API keeps the existing `night_key_*` and `night_mouse_*` queries
and adds `night_gamepad_*` and `night_touch_*`. Gamepad stick axes are in
`[-1, 1]`; trigger axes are in `[0, 1]`. On Windows, Linux, Apple, and Web,
gamepads are polled from their native/system APIs. Android uses the Java
`night.android.NightInput` API because that runtime does not use the NDK.
`night_vibrate` requests phone/browser vibration and `night_gamepad_rumble`
requests controller feedback; both return `false` when the platform or device
does not support the request. Windows XInput rumble, Web Gamepad haptics, and
iOS device vibration are implemented. The Android Java equivalents are
`NightInput.vibrate(context, durationSeconds, intensity)` and
`NightInput.gamepadRumble(index, lowFrequency, highFrequency, durationSeconds)`.

The `C:\App` sample starts `re.laced.up.ogg` through Night Audio at 50% volume.
Its on-screen controls, `M`/`V` keys, and gamepad `A`/`B` buttons demonstrate
music and haptic feedback; touch uses the same on-screen controls on supported
hosts.

## Haxe

Haxe works through Reflaxe/C++ and has been tested building a Night app. The
generated app uses native Night APIs; it is not just a standalone Haxe console
program. Use `night.Night.init`, the frame loop, `night.Sprite`, and
`night.SystemUI.snackBar` from Haxe scripts. Load a packed sprite with
`sprite.load("image.png")` and position it with `sprite.setPosition(x, y)`.
Windows uses its native window; an optional LiquidGlass canvas can be selected
with `Night.setWindowStyle(Night.WINDOW_LIQUID_GLASS)`.

## C% interoperability

C% (`.cp`) compiles to C++17 through `cpct.py`; the CLI integrates the compiler
and links its output to NightFramework. Set `toolchains.cpct_python` in
`app.toml` or the `CPCT_PYTHON` environment variable to the compiler source.
