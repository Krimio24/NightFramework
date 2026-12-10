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

        def fake_run_command(command, _cwd, _label):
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
        audio_play_impl = bridge_sources[0].split(
            "EM_JS(int, night_js_audio_play_impl", 1
        )[1].split("EM_JS(void, night_js_audio_stop_impl", 1)[0]
        self.assertIn("Module.__nightAudioPending = true;", audio_play_impl)
        self.assertNotIn("audio.play()", audio_play_impl)
        self.assertIn(b"NIGHTPAK", (self.root / "assets.pak").read_bytes())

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

    def test_new_android_project_uses_java_and_native_android_template(self):
        with tempfile.TemporaryDirectory() as temporary:
            destination = Path(temporary) / "MobileApp"
            framework = Path(__file__).resolve().parents[1]
            new_project(destination, "MobileApp", "java", framework)

            manifest = read_manifest(destination)
            self.assertEqual(manifest["platform"], "android")
            self.assertEqual(manifest["extension"], ".java")
            self.assertTrue((destination / "src" / "MainGame.java").is_file())
            self.assertTrue((destination / "scenes" / "MainScene.java").is_file())
            scene_source = (destination / "scenes" / "MainScene.java").read_text()
            self.assertIn("NightGame", scene_source)
            self.assertIn("NightMusicHaptics", scene_source)
            self.assertIn("music.start()", scene_source)
            self.assertNotIn("NightInput.vibrate", scene_source)
            haptics_source = (
                framework / "platforms" / "android" / "src" / "main" /
                "java" / "night" / "android" / "NightMusicHaptics.java"
            ).read_text()
            self.assertIn("HapticGenerator", haptics_source)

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
