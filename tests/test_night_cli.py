import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from tools.night import (
    NightBuildError,
    build_asset_pack,
    build_native_project,
    build_web_project,
    new_project,
    read_manifest,
    stage_lua_scripts,
    transpile_source,
    write_msbuild_project,
)


class NightCliTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary.name)
        (self.root / "src").mkdir()
        (self.root / "scenes").mkdir()
        (self.root / "src" / "main.cpp").write_text("int main() { return 0; }\n")
        (self.root / "scenes" / "MainScene.cpp").write_text("void render_scene() {}\n")
        (self.root / "assets").mkdir()
        (self.root / "assets" / "sprite.png").write_bytes(b"png test data")
        (self.root / "CMakeLists.txt").write_text("project(test)\n")
        (self.root / "app.toml").write_text(
            '[app]\nname = "Test App"\npackage = "com.example.test"\n'
            'main = "src/main.cpp"\n\n[build]\nplatform = "windows"\n'
            'output = ".night"\n\n[framework]\npath = "."\n\n'
            '[assets]\ndirectory = "assets"\npak = "assets.pak"\n'
        )

    def tearDown(self):
        self.temporary.cleanup()

    def test_reads_manifest_and_resolves_main_source(self):
        manifest = read_manifest(self.root)
        self.assertEqual(manifest["name"], "Test App")
        self.assertEqual(manifest["extension"], ".cpp")
        self.assertEqual(manifest["scene_scripts"], [self.root / "scenes" / "MainScene.cpp"])
        self.assertEqual(manifest["assets_dir"], self.root / "assets")

    def test_build_platform_can_be_overridden_without_editing_manifest(self):
        manifest = read_manifest(self.root, "web")
        self.assertEqual(manifest["platform"], "web")
        self.assertEqual(read_manifest(self.root)["platform"], "windows")

    def test_builds_web_package_with_expected_files(self):
        manifest = read_manifest(self.root, "web")
        bridge_sources = []
        commands = []

        def fake_run_command(command, _cwd, _label):
            commands.append(command)
            for argument in command:
                if str(argument).endswith("night_web_bridge.cpp"):
                    bridge_sources.append(Path(argument).read_text())
            output = Path(command[command.index("-o") + 1])
            if output.suffix == ".js":
                output.write_text("// fake emscripten output\n")
                output.with_suffix(".wasm").write_bytes(b"game wasm")
            else:
                output.write_bytes(b"framework wasm")

        with patch("tools.night.find_emscripten", side_effect=lambda _manifest, key, *_: key), \
             patch("tools.night.run_command", side_effect=fake_run_command):
            result = build_web_project(manifest)

        output = self.root / ".night" / "web"
        self.assertEqual(result, output / "App.html")
        self.assertTrue((output / "NightFramework.wasm").is_file())
        self.assertTrue((output / "game.wasm").is_file())
        self.assertTrue((output / "game.js").is_file())
        self.assertIn('src="game.js"', (output / "App.html").read_text())
        self.assertEqual(len(bridge_sources), 1)
        self.assertIn("night_audio_platform_play_ogg", bridge_sources[0])
        self.assertIn("(void)music_haptics;", bridge_sources[0])
        self.assertIn("night_web_gamepad_rumble", bridge_sources[0])
        self.assertIn("navigator.vibrate", bridge_sources[0])
        self.assertIn("resumePendingAudio", bridge_sources[0])
        self.assertIn("night_js_webgl_init_impl", bridge_sources[0])
        self.assertIn('getContext("webgl2"', bridge_sources[0])
        self.assertTrue(any(str(argument).endswith("night_backend_webgl.c")
                            for argument in commands[0]))
        self.assertIn("-sMIN_WEBGL_VERSION=2", commands[0])
        self.assertIn("-sFETCH=1", commands[0])
        self.assertIn("-sMIN_WEBGL_VERSION=2", commands[1])
        audio_play_impl = bridge_sources[0].split(
            "EM_JS(int, night_js_audio_play_impl", 1
        )[1].split("EM_JS(void, night_js_audio_stop_impl", 1)[0]
        self.assertIn("Module.__nightAudioPending = true;", audio_play_impl)
        self.assertNotIn("audio.play()", audio_play_impl)
        self.assertIn(b"NIGHTPAK", (self.root / "assets.pak").read_bytes())

    def test_builds_chromeos_pwa_package(self):
        manifest = read_manifest(self.root, "chromeos")
        build_marker = ["first"]

        def fake_run_command(command, _cwd, _label):
            output = Path(command[command.index("-o") + 1])
            if output.suffix == ".js":
                output.write_text(f"// fake emscripten output {build_marker[0]}\n")
                output.with_suffix(".wasm").write_bytes(b"game wasm")
            else:
                output.write_bytes(b"framework wasm")

        with patch("tools.night.find_emscripten", side_effect=lambda _manifest, key, *_: key), \
             patch("tools.night.run_command", side_effect=fake_run_command):
            result = build_web_project(manifest)

        output = self.root / ".night" / "chromeos"
        self.assertEqual(result, output / "App.html")
        self.assertTrue((output / "game.js").is_file())
        self.assertTrue((output / "game.wasm").is_file())
        self.assertTrue((output / "NightFramework.wasm").is_file())

        app_html = (output / "App.html").read_text()
        self.assertIn('rel="manifest" href="./manifest.webmanifest"', app_html)
        self.assertIn("serviceWorker.register('./service-worker.js')", app_html)
        pwa_manifest = json.loads((output / "manifest.webmanifest").read_text())
        self.assertEqual(pwa_manifest["display"], "standalone")
        self.assertEqual(pwa_manifest["start_url"], "./App.html")
        self.assertEqual(len(pwa_manifest["icons"]), 2)
        self.assertIn('"./NightFramework.wasm"', (output / "service-worker.js").read_text())
        for icon in ("icon-192.png", "icon-512.png"):
            self.assertTrue((output / icon).read_bytes().startswith(b"\x89PNG\r\n\x1a\n"))
        first_cache = next(
            line for line in (output / "service-worker.js").read_text().splitlines()
            if line.startswith("const CACHE_NAME")
        )

        build_marker[0] = "second"
        with patch("tools.night.find_emscripten", side_effect=lambda _manifest, key, *_: key), \
             patch("tools.night.run_command", side_effect=fake_run_command):
            build_web_project(manifest)
        second_cache = next(
            line for line in (output / "service-worker.js").read_text().splitlines()
            if line.startswith("const CACHE_NAME")
        )
        self.assertNotEqual(first_cache, second_cache)

    def test_msbuild_separates_intermediate_link_artifacts(self):
        manifest = read_manifest(self.root)
        project_dir = self.root / ".night" / "msbuild-src"
        generated_root = project_dir / "generated"
        binary_dir = self.root / ".night" / "windows" / "Release"
        generated_root.mkdir(parents=True)

        framework_project, game_project, app_project = write_msbuild_project(
            manifest,
            project_dir,
            [manifest["main"]],
            generated_root,
            [],
            binary_dir,
        )

        game_xml = game_project.read_text()
        framework_xml = framework_project.read_text()
        self.assertIn("<LinkIncremental>false</LinkIncremental>", game_xml)
        self.assertIn("$(IntDir)$(TargetName).pdb", game_xml)
        self.assertIn("obj\\NightGame", game_xml)
        self.assertIn("obj\\NightFramework", framework_xml)
        self.assertIn("obj\\App", app_project.read_text())
        self.assertTrue(app_project.is_file())

    def test_packs_assets_with_relative_names(self):
        packed = build_asset_pack(self.root / "assets")
        self.assertEqual(packed[:16], b"NIGHTPAK\x01\x00\x00\x00\x01\x00\x00\x00")
        self.assertEqual(packed[16:26], b"\x0a\x00\x0d\x00\x00\x00\x00\x00\x00\x00")
        self.assertEqual(packed[26:36], b"sprite.png")
        self.assertEqual(packed[36:], b"png test data")

    def test_rejects_source_path_escape(self):
        config = self.root / "app.toml"
        config.write_text(config.read_text().replace("src/main.cpp", "../outside.cpp"))
        with self.assertRaisesRegex(NightBuildError, "escape"):
            read_manifest(self.root)

    def test_new_project_preserves_existing_files(self):
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "App"
            destination.mkdir()
            placeholder = destination / "App.exe"
            placeholder.write_bytes(b"keep")
            framework = Path(__file__).resolve().parents[1]
            new_project(destination, "App", "cpp", framework)
            self.assertEqual(placeholder.read_bytes(), b"keep")
            self.assertTrue((destination / "app.toml").is_file())
            self.assertTrue((destination / "src" / "main.cpp").is_file())
            self.assertTrue((destination / "scenes" / "MainScene.cpp").is_file())
            self.assertTrue((destination / "assets").is_dir())
            self.assertFalse((destination / "scenes" / "main.toml").exists())

    def test_new_project_refuses_to_overwrite_manifest(self):
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "App"
            destination.mkdir()
            config = destination / "app.toml"
            config.write_text("custom = true\n")
            framework = Path(__file__).resolve().parents[1]
            with self.assertRaisesRegex(NightBuildError, "Refusing to overwrite"):
                new_project(destination, "App", "cpp", framework)
            self.assertEqual(config.read_text(), "custom = true\n")

    def test_removed_haxe_language_is_rejected(self):
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "HaxeApp"
            framework = Path(__file__).resolve().parents[1]
            with self.assertRaisesRegex(NightBuildError, "Choose one of"):
                new_project(destination, "HaxeApp", "hx", framework)

    def test_new_lua_project_bundles_scripts_and_generates_native_entry(self):
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "LuaApp"
            framework = Path(__file__).resolve().parents[1]
            new_project(destination, "LuaApp", "lua", framework)

            manifest = read_manifest(destination)
            self.assertEqual(manifest["platform"], "windows")
            self.assertEqual(manifest["extension"], ".lua")
            self.assertEqual(
                [path.relative_to(destination).as_posix() for path in manifest["scene_scripts"]],
                ["scenes/MainScene.lua"],
            )
            generated_root = destination / ".night" / "generated"
            sources, libraries = transpile_source(manifest, generated_root)
            wrapper = sources[0].read_text()
            self.assertEqual(libraries, [])
            self.assertIn('night_run_lua_game(&config, "src/main.lua")', wrapper)
            self.assertTrue((destination / "src" / "main.lua").is_file())
            scene_source = (destination / "scenes" / "MainScene.lua").read_text()
            self.assertIn('night.model.load("models/cube.obj")', scene_source)
            self.assertIn("night.graphics.model(model, {", scene_source)
            self.assertIn("night.graphics.cube({", scene_source)
            self.assertTrue((destination / "assets" / "models" / "cube.obj").is_file())

            binary_dir = destination / ".night" / "windows" / "Release"
            stage_lua_scripts(manifest, binary_dir)
            self.assertEqual(
                (binary_dir / "src" / "main.lua").read_bytes(),
                (destination / "src" / "main.lua").read_bytes(),
            )
            self.assertEqual(
                (binary_dir / "scenes" / "MainScene.lua").read_bytes(),
                (destination / "scenes" / "MainScene.lua").read_bytes(),
            )

            project_dir = destination / ".night" / "msbuild-src"
            generated_root = project_dir / "generated"
            generated_root.mkdir(parents=True)
            framework_project, _, _ = write_msbuild_project(
                manifest, project_dir, sources, generated_root, [], binary_dir
            )
            framework_xml = framework_project.read_text()
            self.assertIn("night_lua.c", framework_xml)
            self.assertIn("night_model.c", framework_xml)
            self.assertIn("lapi.c", framework_xml)
            self.assertIn("third_party\\lua-5.4.8\\src", framework_xml)

    def test_lua_is_rejected_for_web_target(self):
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "LuaApp"
            framework = Path(__file__).resolve().parents[1]
            new_project(destination, "LuaApp", "lua", framework)
            with self.assertRaisesRegex(NightBuildError, "Windows, Linux, and macOS"):
                read_manifest(destination, "web")

    def test_new_android_project_uses_cpp_and_ndk_entry(self):
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "MobileApp"
            framework = Path(__file__).resolve().parents[1]
            new_project(destination, "MobileApp", "cpp", framework, platform="android")

            manifest = read_manifest(destination)
            self.assertEqual(manifest["platform"], "android")
            self.assertEqual(manifest["extension"], ".cpp")
            self.assertTrue((destination / "src" / "main.cpp").is_file())
            self.assertTrue((destination / "scenes" / "MainScene.cpp").is_file())
            self.assertIn("night_run_game", (destination / "src" / "main.cpp").read_text())

    def test_new_chromeos_project_uses_webassembly_target(self):
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "ChromeGame"
            framework = Path(__file__).resolve().parents[1]
            new_project(destination, "ChromeGame", "cpp", framework, platform="chromeos")

            manifest = read_manifest(destination)
            self.assertEqual(manifest["platform"], "chromeos")
            self.assertEqual(manifest["extension"], ".cpp")
            self.assertTrue((destination / "src" / "main.cpp").is_file())
            self.assertTrue((destination / "scenes" / "MainScene.cpp").is_file())

    def test_new_ios_project_uses_swift_host_and_scene(self):
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "MobileApp"
            framework = Path(__file__).resolve().parents[1]
            new_project(destination, "MobileApp", "swift", framework)

            manifest = read_manifest(destination)
            self.assertEqual(manifest["platform"], "ios")
            self.assertEqual(manifest["extension"], ".swift")
            self.assertTrue((destination / "src" / "MainGame.swift").is_file())
            self.assertTrue((destination / "scenes" / "MainScene.swift").is_file())

    def test_new_macos_project_uses_objective_c_scene(self):
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "DesktopApp"
            framework = Path(__file__).resolve().parents[1]
            new_project(destination, "DesktopApp", "objc", framework)

            manifest = read_manifest(destination)
            self.assertEqual(manifest["platform"], "macos")
            self.assertEqual(manifest["extension"], ".m")
            self.assertTrue((destination / "src" / "main.m").is_file())
            self.assertTrue((destination / "scenes" / "MainScene.m").is_file())

    def test_linux_build_uses_cmake_and_stages_assets(self):
        config = self.root / "app.toml"
        config.write_text(config.read_text().replace('platform = "windows"', 'platform = "linux"'))
        manifest = read_manifest(self.root)

        def fake_run_command(command, _cwd, label):
            if label == "Building linux app":
                executable = self.root / ".night" / "linux" / "Release" / "Test App"
                executable.write_bytes(b"linux executable")

        with patch("tools.night.sys.platform", "linux"), \
             patch("tools.night.find_executable", return_value="cmake"), \
             patch("tools.night.run_command", side_effect=fake_run_command):
            result = build_native_project(manifest)

        self.assertEqual(result, self.root / ".night" / "linux" / "Release" / "Test App")
        self.assertTrue((self.root / ".night" / "linux" / "Release" / "assets.pak").is_file())
        generated_cmake = (
            self.root / ".night" / "generated" / "linux" / "CMakeLists.txt"
        ).read_text()
        self.assertIn("project(NightGeneratedApp LANGUAGES C CXX)", generated_cmake)
        self.assertIn("add_subdirectory", generated_cmake)


if __name__ == "__main__":
    unittest.main()
