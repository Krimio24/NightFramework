#!/usr/bin/env python3
import argparse
import importlib.util
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import tomllib
import zipfile
from pathlib import Path


FRAMEWORK_ROOT = Path(__file__).resolve().parents[1]
SOURCE_EXTENSIONS = {
    ".c", ".cpp", ".cc", ".cxx", ".cp", ".hx", ".java", ".kt",
    ".m", ".mm", ".swift",
}
PACKAGE_PATTERN = re.compile(r"^[A-Za-z0-9_]+(?:\.[A-Za-z0-9_]+)+$")
APP_NAME_PATTERN = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._ -]{0,63}$")


class NightBuildError(Exception):
    pass


def project_path(root, value, description):
    if not isinstance(value, str) or not value:
        raise NightBuildError(f"{description} must be a non-empty path.")
    candidate = Path(value.replace("\\", os.sep))
    if candidate.is_absolute():
        raise NightBuildError(f"{description} must be relative to the project.")
    resolved_root = root.resolve()
    resolved = (resolved_root / candidate).resolve()
    try:
        resolved.relative_to(resolved_root)
    except ValueError as exc:
        raise NightBuildError(f"{description} cannot escape the project folder.") from exc
    return resolved


def read_manifest(project, platform_override=None):
    root = Path(project).resolve()
    config_path = root / "app.toml"
    try:
        with config_path.open("rb") as config_file:
            data = tomllib.load(config_file)
    except FileNotFoundError as exc:
        raise NightBuildError(f"Missing project configuration: {config_path}") from exc
    except tomllib.TOMLDecodeError as exc:
        raise NightBuildError(f"Invalid TOML in {config_path}: {exc}") from exc

    app = data.get("app", {})
    build = data.get("build", {})
    framework = data.get("framework", {})
    toolchains = data.get("toolchains", {})
    assets = data.get("assets", {})
    for key, value in (("app", app), ("build", build), ("framework", framework),
                       ("toolchains", toolchains), ("assets", assets)):
        if not isinstance(value, dict):
            raise NightBuildError(f"'{key}' must be a TOML table.")

    name = app.get("name")
    if not isinstance(name, str) or not APP_NAME_PATTERN.fullmatch(name):
        raise NightBuildError("'app.name' must be a simple app name (letters, digits, dot, dash or space).")
    package = app.get("package", "com.example.app")
    if not isinstance(package, str) or not PACKAGE_PATTERN.fullmatch(package):
        raise NightBuildError("'app.package' must look like 'com.example.app'.")

    main = project_path(root, app.get("main"), "'app.main'")
    if not main.is_file():
        raise NightBuildError(f"Main source file does not exist: {main}")
    extension = main.suffix.lower()
    if extension not in SOURCE_EXTENSIONS:
        raise NightBuildError(
            f"Unsupported source extension '{extension}'. Use C/C++, C%, Haxe, Java or Kotlin."
        )

    platform = platform_override or build.get("platform", "windows")
    if platform not in {"windows", "web", "android", "ios", "macos", "linux"}:
        raise NightBuildError(
            f"Target '{platform}' is not implemented yet."
        )
    allowed_main_extensions = {
        "windows": {".c", ".cpp", ".cc", ".cxx", ".cp", ".hx"},
        "web": {".c", ".cpp", ".cc", ".cxx"},
        "android": {".java", ".kt"},
        "ios": {".swift"},
        "macos": {".m", ".mm", ".c", ".cpp", ".cc", ".cxx"},
        "linux": {".c", ".cpp", ".cc", ".cxx"},
    }[platform]
    if platform == "android" and extension not in {".java", ".kt"}:
        raise NightBuildError(
            "Android apps must use Java or Kotlin; the Android target does not use the NDK."
        )
    if extension not in allowed_main_extensions:
        allowed = ", ".join(sorted(allowed_main_extensions))
        raise NightBuildError(f"Target '{platform}' requires a main source with extension: {allowed}.")

    extra_sources = app.get("sources", [])
    if not isinstance(extra_sources, list):
        raise NightBuildError("'app.sources' must be an array of project-relative source paths.")
    allowed_extra_extensions = (
        {".java", ".kt"} if platform == "android" else
        {".c", ".cpp", ".cc", ".cxx", ".m", ".mm", ".swift"}
        if platform in {"ios", "macos"} else {".c", ".cpp", ".cc", ".cxx"}
    )
    sources = []
    for item in extra_sources:
        source = project_path(root, item, "An 'app.sources' entry")
        if not source.is_file():
            raise NightBuildError(f"Source file does not exist: {source}")
        if source.suffix.lower() not in allowed_extra_extensions:
            raise NightBuildError(f"Additional source has an unsupported extension: {source}")
        sources.append(source)
    if extension in {".cp", ".hx"} and sources:
        raise NightBuildError("C% and Haxe sources manage their own source files; omit 'app.sources'.")

    configuration = build.get("configuration", "Release")
    if configuration not in {"Debug", "Release", "RelWithDebInfo", "MinSizeRel"}:
        raise NightBuildError("'build.configuration' must be Debug, Release, RelWithDebInfo or MinSizeRel.")
    output = project_path(root, build.get("output", ".night"), "'build.output'")
    assets_dir = project_path(root, assets.get("directory", "assets"), "'assets.directory'")
    pak_path = project_path(root, assets.get("pak", "assets.pak"), "'assets.pak'")
    if assets_dir.exists() and not assets_dir.is_dir():
        raise NightBuildError(f"Assets source is not a directory: {assets_dir}")

    framework_value = framework.get("path") or os.environ.get("NIGHT_FRAMEWORK_ROOT")
    framework_root = Path(framework_value) if framework_value else FRAMEWORK_ROOT
    if not framework_root.is_absolute():
        framework_root = (root / framework_root).resolve()
    if not (framework_root / "CMakeLists.txt").is_file():
        raise NightBuildError(
            f"NightFramework was not found at {framework_root}; set [framework].path in app.toml."
        )

    scene_root = root / "scenes"
    scene_scripts = []
    if scene_root.is_dir():
        for scene_file in sorted(scene_root.rglob("*")):
            if not scene_file.is_file() or scene_file.suffix.lower() not in SOURCE_EXTENSIONS:
                continue
            resolved_scene = scene_file.resolve()
            try:
                resolved_scene.relative_to(root)
            except ValueError as exc:
                raise NightBuildError(f"Scene script cannot escape the project folder: {scene_file}") from exc
            if resolved_scene != main:
                scene_scripts.append(resolved_scene)

    return {
        "root": root,
        "name": name,
        "package": package,
        "main": main,
        "extension": extension,
        "sources": sources,
        "platform": platform,
        "configuration": configuration,
        "output": output,
        "framework_root": framework_root,
        "toolchains": toolchains,
        "scene_scripts": scene_scripts,
        "assets_dir": assets_dir,
        "pak_path": pak_path,
    }


def run_command(command, cwd, label):
    print(f"[Night] {label}")
    result = subprocess.run(command, cwd=str(cwd), check=False)
    if result.returncode != 0:
        raise NightBuildError(f"{label} failed with exit code {result.returncode}.")


def find_executable(configured, project, label):
    if not isinstance(configured, str) or not configured:
        raise NightBuildError(f"Configure the {label} executable in app.toml.")
    candidate = Path(configured)
    if candidate.is_absolute() or "/" in configured or "\\" in configured:
        if not candidate.is_absolute():
            candidate = project / candidate
        if candidate.is_file():
            return str(candidate.resolve())
        raise NightBuildError(f"{label} executable was not found: {candidate}")
    executable = shutil.which(configured)
    if not executable:
        raise NightBuildError(f"'{configured}' was not found on PATH; install {label}.")
    return executable


def load_cpct_module(manifest):
    configured = manifest["toolchains"].get("cpct_python") or os.environ.get("CPCT_PYTHON")
    if not configured:
        configured = shutil.which("cpct.py")
    if not configured:
        raise NightBuildError(
            "C% needs the C Percentage compiler source cpct.py. Set "
            "[toolchains].cpct_python or CPCT_PYTHON to its path."
        )
    cpct_path = Path(configured)
    if not cpct_path.is_absolute():
        cpct_path = (manifest["root"] / cpct_path).resolve()
    if not cpct_path.is_file():
        raise NightBuildError(f"C% compiler source was not found: {cpct_path}")

    spec = importlib.util.spec_from_file_location("night_cpct", cpct_path)
    if spec is None or spec.loader is None:
        raise NightBuildError(f"Could not load C% compiler from {cpct_path}")
    module = importlib.util.module_from_spec(spec)
    try:
        spec.loader.exec_module(module)
    except (ImportError, OSError, SyntaxError) as exc:
        raise NightBuildError(f"Could not import C% compiler {cpct_path}: {exc}") from exc
    if not hasattr(module, "Transpiler") or not hasattr(module, "CPError"):
        raise NightBuildError(f"{cpct_path} does not expose the expected C% transpiler.")
    return module


def transpile_source(manifest, generated_root):
    extension = manifest["extension"]
    generated_root.mkdir(parents=True, exist_ok=True)
    if extension == ".cp":
        module = load_cpct_module(manifest)
        try:
            transpiler = module.Transpiler(str(manifest["main"]))
            generated = transpiler.emit()
        except module.CPError as exc:
            raise NightBuildError(f"C% transpilation failed: {exc}") from exc
        generated_file = generated_root / "main.cpp"
        generated_file.write_text(generated, encoding="utf-8")
        native_scenes = [path for path in manifest["scene_scripts"]
                         if path.suffix.lower() in {".c", ".cpp", ".cc", ".cxx"}]
        return [generated_file, *manifest["sources"], *native_scenes], list(
            getattr(transpiler, "link_libs", [])
        )

    if extension == ".hx":
        toolchains = manifest["toolchains"]
        haxe = find_executable(toolchains.get("haxe", "haxe"), manifest["root"], "Haxe")
        class_path = project_path(
            manifest["root"], toolchains.get("haxe_class_path", "src"), "'toolchains.haxe_class_path'"
        )
        try:
            module_name = manifest["main"].relative_to(class_path).with_suffix("").as_posix().replace("/", ".")
        except ValueError as exc:
            raise NightBuildError("'app.main' must be inside 'toolchains.haxe_class_path'.") from exc
        main_class = toolchains.get("haxe_main") or module_name
        if not isinstance(main_class, str) or not main_class:
            raise NightBuildError("'toolchains.haxe_main' must be a Haxe module name.")
        run_command(
            [
                haxe,
                "-cp", str(class_path),
                "-cp", str(manifest["root"]),
                "-cp", str(manifest["framework_root"] / "bindings" / "haxe"),
                "-main", main_class,
                "-lib", "reflaxe",
                "-lib", "reflaxe.cpp",
                "-D", f"cpp-output={generated_root}",
            ],
            manifest["root"],
            "Transpiling Haxe through Reflaxe/C++",
        )
        generated_files = sorted(generated_root.rglob("*.cpp"))
        if not generated_files:
            raise NightBuildError("Haxe completed but Reflaxe/C++ produced no .cpp files.")
        for generated_file in generated_files:
            generated_source = generated_file.read_text(encoding="utf-8")
            generated_file.write_text(
                '#include "night/night_haxe.hpp"\n' + generated_source,
                encoding="utf-8",
            )
        native_scenes = [path for path in manifest["scene_scripts"]
                         if path.suffix.lower() in {".c", ".cpp", ".cc", ".cxx"}]
        return [*generated_files, *manifest["sources"], *native_scenes], []

    native_scenes = [path for path in manifest["scene_scripts"]
                     if path.suffix.lower() in {".c", ".cpp", ".cc", ".cxx"}]
    return [manifest["main"], *manifest["sources"], *native_scenes], []


def xml_escape(value):
    return (str(value).replace("&", "&amp;").replace("<", "&lt;")
            .replace(">", "&gt;").replace('"', "&quot;"))


def find_msbuild():
    vswhere = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"))
    vswhere /= "Microsoft Visual Studio/Installer/vswhere.exe"
    if not vswhere.is_file():
        raise NightBuildError("Visual Studio Installer (vswhere.exe) is required for Windows builds.")
    result = subprocess.run(
        [str(vswhere), "-latest", "-products", "*", "-property", "installationPath"],
        capture_output=True, text=True, check=False,
    )
    if result.returncode != 0 or not result.stdout.strip():
        raise NightBuildError("Could not locate Visual Studio for the Windows build.")
    msbuild = Path(result.stdout.strip()) / "MSBuild/Current/Bin/MSBuild.exe"
    if not msbuild.is_file():
        raise NightBuildError(f"Visual Studio MSBuild was not found: {msbuild}")
    return msbuild


def find_emscripten(manifest, key, default, label):
    configured = manifest["toolchains"].get(key, default)
    return find_executable(configured, manifest["root"], label)


def write_msbuild_project(manifest, project_dir, sources, generated_root,
                          extra_link_libraries, output_dir):
    framework = manifest["framework_root"]
    framework_sources = [
        "src/audio/night_audio.c",
        "src/audio/night_audio_winrt.cpp",
        "src/core/night_assets.c",
        "src/core/night_core.c",
        "src/layers/layer_app.c",
        "src/layers/layer_systemui.c",
        "src/layers/layer_ui.c",
        "src/layers/layer_window.c",
        "src/render/night_backend_cpu.c",
        "src/render/night_backend_unavailable.c",
        "src/render/night_render.c",
        "src/render/night_sprite.c",
        "src/core/night_window_win32.c",
        "src/render/night_backend_dx11.c",
    ]
    framework_library = project_dir / "obj" / "NightFramework" / "$(Platform)" / "$(Configuration)" / "NightFramework.lib"
    game_entry = project_dir / "game_entry.cpp"
    game_entry.write_text(
        'extern "C" int main(void);\n'
        'extern "C" __declspec(dllexport) int night_game_entry(void) {\n'
        "    return main();\n"
        "}\n",
        encoding="utf-8",
    )
    app_launcher = project_dir / "app_launcher.cpp"
    app_launcher.write_text(
        "#define WIN32_LEAN_AND_MEAN\n"
        "#define _WIN32_WINNT 0x0A00\n"
        "#include <windows.h>\n"
        "#include <wchar.h>\n"
        "using NightGameEntry = int (__cdecl*)(void);\n"
        "int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {\n"
        "    wchar_t path[MAX_PATH];\n"
        "    DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);\n"
        "    if (!length || length >= MAX_PATH) {\n"
        '        MessageBoxW(nullptr, L"Could not locate App.exe.", L"NightFramework", MB_ICONERROR);\n'
        "        return 1;\n"
        "    }\n"
        "    wchar_t* separator = wcsrchr(path, L'\\\\');\n"
        "    if (separator) *separator = L'\\0';\n"
        "    SetCurrentDirectoryW(path);\n"
        "    wchar_t game_path[MAX_PATH];\n"
        '    if (swprintf_s(game_path, MAX_PATH, L"%s\\\\game.dll", path) < 0) {\n'
        '        MessageBoxW(nullptr, L"Could not locate game.dll.", L"NightFramework", MB_ICONERROR);\n'
        "        return 1;\n"
        "    }\n"
        "    wchar_t runtime_path[MAX_PATH];\n"
        '    if (swprintf_s(runtime_path, MAX_PATH, L"%s\\\\runtime", path) < 0) {\n'
        '        MessageBoxW(nullptr, L"Could not locate the runtime folder.", L"NightFramework", MB_ICONERROR);\n'
        "        return 1;\n"
        "    }\n"
        "    DLL_DIRECTORY_COOKIE runtime_cookie = nullptr;\n"
        "    DWORD runtime_attributes = GetFileAttributesW(runtime_path);\n"
        "    if (runtime_attributes != INVALID_FILE_ATTRIBUTES &&\n"
        "        (runtime_attributes & FILE_ATTRIBUTE_DIRECTORY)) {\n"
        "        runtime_cookie = AddDllDirectory(runtime_path);\n"
        "        if (!runtime_cookie) {\n"
        '            MessageBoxW(nullptr, L"Could not register the runtime folder.", L"NightFramework", MB_ICONERROR);\n'
        "            return 1;\n"
        "        }\n"
        "    }\n"
        "    HMODULE game = LoadLibraryExW(game_path, nullptr,\n"
        "        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS |\n"
        "        LOAD_LIBRARY_SEARCH_USER_DIRS);\n"
        "    if (!game) {\n"
        '        MessageBoxW(nullptr, L"Could not load game.dll or NightFramework.dll.", L"NightFramework", MB_ICONERROR);\n'
        "        if (runtime_cookie) RemoveDllDirectory(runtime_cookie);\n"
        "        return 1;\n"
        "    }\n"
        '    auto entry = reinterpret_cast<NightGameEntry>(GetProcAddress(game, "night_game_entry"));\n'
        "    if (!entry) {\n"
        '        MessageBoxW(nullptr, L"game.dll has no night_game_entry export.", L"NightFramework", MB_ICONERROR);\n'
        "        FreeLibrary(game);\n"
        "        if (runtime_cookie) RemoveDllDirectory(runtime_cookie);\n"
        "        return 1;\n"
        "    }\n"
        "    int result = entry();\n"
        "    FreeLibrary(game);\n"
        "    if (runtime_cookie) RemoveDllDirectory(runtime_cookie);\n"
        "    return result;\n"
        "}\n",
        encoding="utf-8",
    )

    framework_libraries = [
        "d3d11.lib", "d3dcompiler.lib", "dxgi.lib", "dxguid.lib", "gdi32.lib",
        "ole32.lib", "user32.lib", "uuid.lib", "windowscodecs.lib",
        "windowsapp.lib", "xinput9_1_0.lib",
    ]
    game_libraries = [str(framework_library)]
    for library in extra_link_libraries:
        if not isinstance(library, str) or not library.startswith("-l") or len(library) <= 2:
            raise NightBuildError(f"Unsupported C% linker option: {library!r}")
        game_libraries.append(library[2:] + ".lib")

    framework_include_dirs = {framework / "include", framework / "src"}
    game_include_dirs = {
        framework / "include",
        manifest["root"],
        manifest["main"].parent,
        manifest["root"] / "scenes",
        generated_root / "include",
    }

    def write_project(filename, project_name, configuration_type, sources,
                      include_dirs, definitions, libraries,
                      import_library=None, subsystem=None, target_name=None):
        project_path = project_dir / filename
        intermediate_dir = (
            project_dir / "obj" / project_name / "$(Platform)" / "$(Configuration)"
        )
        effective_target = target_name or (
            project_name if project_name != "NightGame" else "game"
        )
        if import_library is None:
            import_library = str(intermediate_dir / (effective_target + ".lib"))
        lines = [
            '<?xml version="1.0" encoding="utf-8"?>',
            '<Project DefaultTargets="Build" ToolsVersion="Current" '
            'xmlns="http://schemas.microsoft.com/developer/msbuild/2003">',
            '  <ItemGroup Label="ProjectConfigurations">',
        ]
        for configuration in ("Debug", "Release", "RelWithDebInfo", "MinSizeRel"):
            lines.append(
                f'    <ProjectConfiguration Include="{configuration}|x64">'
                f'<Configuration>{configuration}</Configuration><Platform>x64</Platform>'
                f'</ProjectConfiguration>'
            )
        guid_seed = {
            "NightFramework": "45AB8D95-44C7-41A1-B1A4-3BC428B156AB",
            "NightGame": "45AB8D95-44C7-41A1-B1A4-3BC428B156AC",
            "App": "45AB8D95-44C7-41A1-B1A4-3BC428B156AD",
        }[project_name]
        lines.extend([
            "  </ItemGroup>",
            '  <PropertyGroup Label="Globals">',
            f"    <ProjectGuid>{{{guid_seed}}}</ProjectGuid>",
            "    <Keyword>Win32Proj</Keyword>",
            f"    <RootNamespace>{xml_escape(project_name)}</RootNamespace>",
            "    <WindowsTargetPlatformVersion>10.0.26100.0</WindowsTargetPlatformVersion>",
            "  </PropertyGroup>",
            '  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.Default.props" />',
            '  <PropertyGroup Label="Configuration">',
            f"    <ConfigurationType>{configuration_type}</ConfigurationType>",
            "    <PlatformToolset>v145</PlatformToolset>",
            "    <CharacterSet>Unicode</CharacterSet>",
            "  </PropertyGroup>",
            '  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.props" />',
            "  <PropertyGroup>",
            f"    <OutDir>{xml_escape(output_dir)}\\</OutDir>",
            f"    <IntDir>{xml_escape(intermediate_dir)}\\</IntDir>",
            f"    <TargetName>{xml_escape(effective_target)}</TargetName>",
            "    <LinkIncremental>false</LinkIncremental>",
            "  </PropertyGroup>",
        ])
        definitions_xml = ";".join(xml_escape(value) for value in definitions)
        lines.extend([
            "  <ItemDefinitionGroup>",
            "    <ClCompile>",
            "      <WarningLevel>Level3</WarningLevel>",
            f"      <PreprocessorDefinitions>{definitions_xml};%(PreprocessorDefinitions)</PreprocessorDefinitions>",
            "      <AdditionalIncludeDirectories>"
            + ";".join(xml_escape(path) for path in sorted(include_dirs))
            + ";%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>",
            "    </ClCompile>",
            "    <Link>",
            "      <GenerateDebugInformation>true</GenerateDebugInformation>",
            "      <ProgramDatabaseFile>$(IntDir)$(TargetName).pdb</ProgramDatabaseFile>",
            "      <AdditionalDependencies>"
            + ";".join(xml_escape(library) for library in libraries)
            + ";%(AdditionalDependencies)</AdditionalDependencies>",
        ])
        if subsystem:
            lines.append(f"      <SubSystem>{subsystem}</SubSystem>")
        if import_library:
            lines.append(f"      <ImportLibrary>{xml_escape(import_library)}</ImportLibrary>")
        lines.extend(["    </Link>", "  </ItemDefinitionGroup>", "  <ItemGroup>"])
        for source in sources:
            metadata = (
                "<LanguageStandard>stdcpp17</LanguageStandard>"
                if source.suffix.lower() in {".cpp", ".cc", ".cxx"}
                else ""
            )
            lines.append(
                f'    <ClCompile Include="{xml_escape(source)}">{metadata}</ClCompile>'
            )
        lines.extend([
            "  </ItemGroup>",
            '  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.targets" />',
            "</Project>",
        ])
        project_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
        return project_path

    framework_project = write_project(
        "NightFramework.vcxproj",
        "NightFramework",
        "DynamicLibrary",
        [framework / path for path in framework_sources],
        framework_include_dirs,
        ["NIGHT_EXPORTS"],
        framework_libraries,
        import_library=framework_library,
    )
    game_project = write_project(
        "NightGame.vcxproj",
        "NightGame",
        "DynamicLibrary",
        [*sources, game_entry],
        game_include_dirs,
        [],
        game_libraries,
    )
    app_project = write_project(
        "App.vcxproj",
        "App",
        "Application",
        [app_launcher],
        set(),
        [],
        ["user32.lib"],
        subsystem="Windows",
        target_name=manifest["name"],
    )
    return framework_project, game_project, app_project

def build_asset_pack(assets_dir):
    entries = []
    if assets_dir.is_dir():
        for path in sorted(assets_dir.rglob("*")):
            if path.is_symlink():
                raise NightBuildError(f"Asset packs cannot include symlinks: {path}")
            if not path.is_file():
                continue
            try:
                relative = path.relative_to(assets_dir).as_posix()
            except ValueError as exc:
                raise NightBuildError(f"Asset is outside its source folder: {path}") from exc
            encoded_name = relative.encode("utf-8")
            if not encoded_name or len(encoded_name) > 65535:
                raise NightBuildError(f"Asset path is too long to package: {relative}")
            entries.append((encoded_name, path.read_bytes()))

    if len(entries) > 0xFFFFFFFF:
        raise NightBuildError("Too many files in the asset folder.")
    names = [name.decode("utf-8").casefold() for name, _ in entries]
    if len(set(names)) != len(names):
        raise NightBuildError("Asset paths must be unique without case sensitivity.")

    packed = bytearray(struct.pack("<8sII", b"NIGHTPAK", 1, len(entries)))
    for name, data in entries:
        packed.extend(struct.pack("<HQ", len(name), len(data)))
        packed.extend(name)
        packed.extend(data)
    return bytes(packed)


def android_sdk_root(manifest):
    configured = manifest["toolchains"].get("android_sdk")
    candidates = [configured, os.environ.get("ANDROID_HOME"),
                  os.environ.get("ANDROID_SDK_ROOT")]
    if os.name == "nt":
        local_app_data = os.environ.get("LOCALAPPDATA")
        if local_app_data:
            candidates.append(str(Path(local_app_data) / "Android" / "Sdk"))
    for candidate in candidates:
        if not candidate:
            continue
        path = Path(candidate)
        if not path.is_absolute():
            path = manifest["root"] / path
        if (path / "platforms").is_dir() and (path / "build-tools").is_dir():
            return path.resolve()
    raise NightBuildError(
        "Android SDK was not found. Set ANDROID_HOME or [toolchains].android_sdk."
    )


def version_sort_key(value):
    return tuple(int(part) for part in re.findall(r"\d+", value))


def android_game_class(main):
    source = main.read_text(encoding="utf-8")
    match = re.search(r"^\s*package\s+([A-Za-z0-9_.]+)\s*;?\s*$", source, re.MULTILINE)
    if not match:
        return main.stem
    return match.group(1) + "." + main.stem


def build_android_project(manifest):
    sdk = android_sdk_root(manifest)
    platforms = sorted(
        (path for path in (sdk / "platforms").iterdir()
         if path.is_dir() and (path / "android.jar").is_file()),
        key=lambda path: version_sort_key(path.name),
    )
    build_tools = sorted(
        (path for path in (sdk / "build-tools").iterdir()
         if path.is_dir() and (
             (path / "aapt2.exe").is_file() or (path / "aapt2").is_file()
         )),
        key=lambda path: version_sort_key(path.name),
    )
    if not platforms or not build_tools:
        raise NightBuildError(f"Android SDK is missing platforms or build-tools: {sdk}")

    platform_dir = platforms[-1]
    build_tools_dir = build_tools[-1]
    android_jar = platform_dir / "android.jar"
    aapt2 = build_tools_dir / ("aapt2.exe" if os.name == "nt" else "aapt2")
    zipalign = build_tools_dir / ("zipalign.exe" if os.name == "nt" else "zipalign")
    d8_jar = build_tools_dir / "lib" / "d8.jar"
    apksigner_jar = build_tools_dir / "lib" / "apksigner.jar"
    for required in (aapt2, zipalign, d8_jar, apksigner_jar):
        if not required.is_file():
            raise NightBuildError(f"Android build tool was not found: {required}")

    toolchains = manifest["toolchains"]
    javac = find_executable(toolchains.get("javac", "javac"), manifest["root"], "Java compiler")
    jdk_bin = Path(javac).resolve().parent
    configured_java = toolchains.get("java")
    java = find_executable(
        configured_java or str(jdk_bin / ("java.exe" if os.name == "nt" else "java")),
        manifest["root"], "Java runtime",
    )
    configured_keytool = toolchains.get("keytool")
    keytool = find_executable(
        configured_keytool or str(jdk_bin / ("keytool.exe" if os.name == "nt" else "keytool")),
        manifest["root"], "Java keytool",
    )
    kotlin_sources = [manifest["main"], *manifest["sources"],
                      *(path for path in manifest["scene_scripts"] if path.suffix.lower() == ".kt")]
    java_sources = [manifest["main"], *manifest["sources"],
                    *(path for path in manifest["scene_scripts"] if path.suffix.lower() == ".java")]
    kotlin_sources = [path for path in kotlin_sources if path.suffix.lower() == ".kt"]
    java_sources = [path for path in java_sources if path.suffix.lower() == ".java"]
    kotlinc = None
    if kotlin_sources:
        kotlinc = find_executable(
            toolchains.get("kotlinc", "kotlinc"), manifest["root"], "Kotlin compiler"
        )

    try:
        pak_path_relative = manifest["pak_path"].relative_to(manifest["assets_dir"])
    except ValueError:
        pak_path_relative = None
    if pak_path_relative is not None:
        raise NightBuildError("'assets.pak' must be outside the assets source directory.")
    manifest["pak_path"].parent.mkdir(parents=True, exist_ok=True)
    manifest["pak_path"].write_bytes(build_asset_pack(manifest["assets_dir"]))

    output_dir = manifest["output"] / "android"
    output_dir.mkdir(parents=True, exist_ok=True)
    output_apk = output_dir / (manifest["name"] + ".apk")
    minimum_sdk = 23
    target_sdk = int(version_sort_key(platform_dir.name)[0])
    game_class = android_game_class(manifest["main"])
    with tempfile.TemporaryDirectory(prefix="night-android-", dir=manifest["output"]) as temporary:
        work_dir = Path(temporary)
        manifest_path = work_dir / "AndroidManifest.xml"
        manifest_path.write_text(
            '<?xml version="1.0" encoding="utf-8"?>\n'
            '<manifest xmlns:android="http://schemas.android.com/apk/res/android"\n'
            f'    package="{xml_escape(manifest["package"])}">\n'
            '  <uses-permission android:name="android.permission.VIBRATE" />\n'
            '  <application android:allowBackup="false"\n'
            f'      android:label="{xml_escape(manifest["name"])}"\n'
            '      android:theme="@android:style/Theme.Material.NoActionBar">\n'
            '    <activity android:name="night.android.NightActivity"\n'
            '        android:configChanges="orientation|screenSize|keyboardHidden"\n'
            '        android:exported="true">\n'
            '      <meta-data android:name="night.game.class"\n'
            f'          android:value="{xml_escape(game_class)}" />\n'
            '      <intent-filter>\n'
            '        <action android:name="android.intent.action.MAIN" />\n'
            '        <category android:name="android.intent.category.LAUNCHER" />\n'
            '      </intent-filter>\n'
            '    </activity>\n'
            '  </application>\n'
            '</manifest>\n',
            encoding="utf-8",
        )
        asset_dir = work_dir / "assets"
        asset_dir.mkdir()
        shutil.copy2(manifest["pak_path"], asset_dir / "assets.pak")
        generated_java = work_dir / "generated-java"
        generated_java.mkdir()
        unsigned_apk = work_dir / "unsigned.apk"
        run_command(
            [
                str(aapt2), "link", "-o", str(unsigned_apk),
                "--manifest", str(manifest_path),
                "--java", str(generated_java),
                "--min-sdk-version", str(minimum_sdk),
                "--target-sdk-version", str(target_sdk),
                "-A", str(asset_dir),
                "-I", str(android_jar),
            ],
            manifest["root"],
            "Linking Android manifest and assets",
        )

        classes_dir = work_dir / "classes"
        classes_dir.mkdir()
        framework_sources = sorted(
            (FRAMEWORK_ROOT / "platforms" / "android" / "src" / "main" / "java")
            .rglob("*.java")
        )
        java_sources.extend(generated_java.rglob("*.java"))
        java_sources = sorted(set(framework_sources + java_sources))
        if java_sources:
            run_command(
                [
                    javac, "--release", "8",
                    "-classpath", str(android_jar),
                    "-d", str(classes_dir),
                    *[str(path) for path in java_sources],
                ],
                manifest["root"],
                "Compiling Android Java sources",
            )

        kotlin_jar = None
        if kotlin_sources:
            kotlin_jar = work_dir / "kotlin-runtime.jar"
            classpath = os.pathsep.join((str(android_jar), str(classes_dir)))
            run_command(
                [
                    kotlinc, "-jvm-target", "1.8", "-include-runtime",
                    "-classpath", classpath,
                    "-d", str(kotlin_jar),
                    *[str(path) for path in kotlin_sources],
                ],
                manifest["root"],
                "Compiling Android Kotlin sources",
            )

        classes_jar = work_dir / "classes.jar"
        with zipfile.ZipFile(classes_jar, "w", compression=zipfile.ZIP_DEFLATED) as classes:
            for class_file in sorted(classes_dir.rglob("*.class")):
                classes.write(class_file, class_file.relative_to(classes_dir).as_posix())
        dex_dir = work_dir / "dex"
        dex_dir.mkdir()
        d8_inputs = [str(classes_jar)]
        if kotlin_jar:
            d8_inputs.append(str(kotlin_jar))
        run_command(
            [
                java, "-cp", str(d8_jar), "com.android.tools.r8.D8",
                "--min-api", str(minimum_sdk), "--lib", str(android_jar),
                "--output", str(dex_dir), *d8_inputs,
            ],
            manifest["root"],
            "Dexing Android application",
        )
        dex_file = dex_dir / "classes.dex"
        if not dex_file.is_file():
            raise NightBuildError("Android dexing succeeded but classes.dex was not created.")
        with zipfile.ZipFile(unsigned_apk, "a", compression=zipfile.ZIP_DEFLATED) as apk:
            apk.write(dex_file, "classes.dex")

        aligned_apk = work_dir / "aligned.apk"
        run_command(
            [str(zipalign), "-f", "-p", "4", str(unsigned_apk), str(aligned_apk)],
            manifest["root"],
            "Aligning Android APK",
        )

        keystore = output_dir / "debug.keystore"
        if not keystore.is_file():
            run_command(
                [
                    keytool, "-genkeypair", "-noprompt",
                    "-keystore", str(keystore),
                    "-storepass", "android",
                    "-keypass", "android",
                    "-alias", "androiddebugkey",
                    "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000",
                    "-dname", "CN=Android Debug,O=NightFramework,C=US",
                ],
                manifest["root"],
                "Creating local Android debug key",
            )
        run_command(
            [
                java, "-jar", str(apksigner_jar), "sign",
                "--ks", str(keystore), "--ks-key-alias", "androiddebugkey",
                "--ks-pass", "pass:android", "--key-pass", "pass:android",
                "--out", str(output_apk), str(aligned_apk),
            ],
            manifest["root"],
            "Signing Android APK",
        )
        run_command(
            [java, "-jar", str(apksigner_jar), "verify", str(output_apk)],
            manifest["root"],
            "Verifying Android APK signature",
        )
    if not output_apk.is_file():
        raise NightBuildError(f"Android build did not produce the APK: {output_apk}")
    print(f"[Night] Built Android app in {output_apk}")
    return output_apk


def cmake_quote(value):
    return str(value).replace("\\", "/").replace(";", "\\;").replace('"', '\\"')


def build_native_project(manifest):
    platform = manifest["platform"]
    if platform == "linux" and not sys.platform.startswith("linux"):
        raise NightBuildError("The Linux target must be built on a Linux host.")
    if platform in {"ios", "macos"} and sys.platform != "darwin":
        raise NightBuildError(f"The {platform} target must be built on macOS with Xcode.")
    if platform == "ios" and not shutil.which("xcodebuild"):
        raise NightBuildError("The iOS target requires Xcode and xcodebuild.")

    output_root = manifest["output"]
    artifact_dir = output_root / platform / manifest["configuration"]
    artifact_dir.mkdir(parents=True, exist_ok=True)
    build_dir = output_root / platform / "cmake-build"
    build_dir.mkdir(parents=True, exist_ok=True)

    try:
        manifest["pak_path"].relative_to(manifest["assets_dir"])
    except ValueError:
        pass
    else:
        raise NightBuildError("'assets.pak' must be outside the assets source directory.")
    manifest["pak_path"].parent.mkdir(parents=True, exist_ok=True)
    manifest["pak_path"].write_bytes(build_asset_pack(manifest["assets_dir"]))

    generated_dir = output_root / "generated" / platform
    generated_dir.mkdir(parents=True, exist_ok=True)
    cmake_file = generated_dir / "CMakeLists.txt"
    framework = cmake_quote(manifest["framework_root"])
    project_root = cmake_quote(manifest["root"])
    artifact = cmake_quote(artifact_dir)
    sources = [manifest["main"], *manifest["sources"], *manifest["scene_scripts"]]
    if platform == "ios":
        entrypoint = generated_dir / "NightAppDelegate.swift"
        shutil.copy2(
            manifest["framework_root"] / "platforms" / "ios" / "templates"
            / "NightAppDelegate.swift",
            entrypoint,
        )
        sources.extend((
            manifest["framework_root"] / "platforms" / "ios" / "NightIOSHost.swift",
            entrypoint,
            manifest["pak_path"],
        ))

    source_lines = "\n".join(f'    "{cmake_quote(source)}"' for source in sources)
    languages = "C CXX OBJC Swift" if platform == "ios" else (
        "C CXX OBJC" if platform == "macos" else "C CXX"
    )
    cmake_contents = [
        "cmake_minimum_required(VERSION 3.20)",
        f"project(NightGeneratedApp LANGUAGES {languages})",
        "set(NIGHT_BUILD_EXAMPLES OFF CACHE BOOL \"\" FORCE)",
        "set(BUILD_TESTING OFF CACHE BOOL \"\" FORCE)",
        f'add_subdirectory("{framework}" nightframework-build)',
        f"add_executable(NightApp {'MACOSX_BUNDLE' if platform == 'ios' else ''}",
        source_lines,
        ")",
        f'target_include_directories(NightApp PRIVATE "{project_root}/include" '
        f'"{project_root}/scenes" "{framework}/include")',
        "target_link_libraries(NightApp PRIVATE nightframework)",
        f'set_target_properties(NightApp PROPERTIES OUTPUT_NAME "{cmake_quote(manifest["name"])}" '
        f'RUNTIME_OUTPUT_DIRECTORY "{artifact}" '
        f'RUNTIME_OUTPUT_DIRECTORY_DEBUG "{artifact}" '
        f'RUNTIME_OUTPUT_DIRECTORY_RELEASE "{artifact}" '
        f'RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "{artifact}" '
        f'RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "{artifact}")',
    ]
    if platform == "ios":
        bridge_header = cmake_quote(
            manifest["framework_root"] / "platforms" / "ios"
            / "NightFramework-Bridging-Header.h"
        )
        cmake_contents.extend((
            f'set_source_files_properties("{bridge_header}" PROPERTIES HEADER_FILE_ONLY TRUE)',
            'set_target_properties(NightApp PROPERTIES MACOSX_BUNDLE_GUI_IDENTIFIER '
            f'"{cmake_quote(manifest["package"])}" '
            'MACOSX_BUNDLE_BUNDLE_VERSION "1" '
            'MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0" '
            f'XCODE_ATTRIBUTE_SWIFT_OBJC_BRIDGING_HEADER "{bridge_header}" '
            'XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "15.0" '
            'XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO")',
            f'target_sources(NightApp PRIVATE "{bridge_header}")',
            'set_source_files_properties("' + cmake_quote(manifest["pak_path"])
            + '" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)',
        ))
    cmake_file.write_text("\n".join(cmake_contents) + "\n", encoding="utf-8")

    cmake = find_executable(
        manifest["toolchains"].get("cmake", "cmake"),
        manifest["root"],
        "CMake",
    )
    configure_command = [cmake, "-S", str(generated_dir), "-B", str(build_dir)]
    if platform == "ios":
        configure_command.extend((
            "-G", "Xcode",
            "-DCMAKE_SYSTEM_NAME=iOS",
            "-DCMAKE_OSX_SYSROOT=iphoneos",
            "-DCMAKE_OSX_DEPLOYMENT_TARGET=15.0",
        ))
    else:
        configure_command.append("-DCMAKE_BUILD_TYPE=" + manifest["configuration"])
    run_command(configure_command, manifest["root"], f"Configuring {platform} app")
    run_command(
        [cmake, "--build", str(build_dir), "--config", manifest["configuration"]],
        manifest["root"],
        f"Building {platform} app",
    )

    if platform == "ios":
        executable = artifact_dir / (manifest["name"] + ".app")
    else:
        executable = artifact_dir / manifest["name"]
        shutil.copy2(manifest["pak_path"], artifact_dir / manifest["pak_path"].name)
    if not executable.exists():
        raise NightBuildError(f"Build succeeded but the app output was not found: {executable}")
    print(f"[Night] Built {platform} app in {executable}")
    return executable


def build_project(project, platform_override=None):
    manifest = read_manifest(project, platform_override)
    output_root = manifest["output"]
    output_root.mkdir(parents=True, exist_ok=True)
    if manifest["platform"] == "web":
        return build_web_project(manifest)
    if manifest["platform"] == "android":
        return build_android_project(manifest)
    if manifest["platform"] in {"ios", "macos", "linux"}:
        return build_native_project(manifest)

    msbuild_project = output_root / "msbuild-src"
    msbuild_project.mkdir(parents=True, exist_ok=True)
    obj_dir = msbuild_project / "obj"
    for metadata_name in (
        "project.assets.json",
        "project.nuget.cache",
        "NightFramework.vcxproj.nuget.dgspec.json",
        "NightFramework.vcxproj.nuget.g.props",
        "NightFramework.vcxproj.nuget.g.targets",
        "NightGame.vcxproj.nuget.dgspec.json",
        "NightGame.vcxproj.nuget.g.props",
        "NightGame.vcxproj.nuget.g.targets",
        "App.vcxproj.nuget.dgspec.json",
        "App.vcxproj.nuget.g.props",
        "App.vcxproj.nuget.g.targets",
        "NightApp.vcxproj.nuget.dgspec.json",
        "NightApp.vcxproj.nuget.g.props",
        "NightApp.vcxproj.nuget.g.targets",
    ):
        stale_metadata = obj_dir / metadata_name
        if stale_metadata.is_file():
            stale_metadata.unlink()
    legacy_app_project = msbuild_project / "NightApp.vcxproj"
    if legacy_app_project.is_file():
        legacy_app_project.unlink()
    msbuild = find_msbuild()

    try:
        pak_path_relative = manifest["pak_path"].relative_to(manifest["assets_dir"])
    except ValueError:
        pak_path_relative = None
    if pak_path_relative is not None:
        raise NightBuildError("'assets.pak' must be outside the assets source directory.")
    pak_bytes = build_asset_pack(manifest["assets_dir"])
    manifest["pak_path"].parent.mkdir(parents=True, exist_ok=True)
    manifest["pak_path"].write_bytes(pak_bytes)

    with tempfile.TemporaryDirectory(prefix="night-generated-", dir=output_root) as temporary:
        generated_root = Path(temporary)
        generated_files, extra_link_libraries = transpile_source(manifest, generated_root)
        binary_dir = output_root / "windows" / manifest["configuration"]
        binary_dir.mkdir(parents=True, exist_ok=True)
        for generated_artifact in (
            "App.ilk", "App.pdb", "App.exp", "App.lib",
            "game.ilk", "game.pdb", "game.exp", "game.lib",
            "NightFramework.ilk", "NightFramework.pdb",
            "NightFramework.exp", "NightFramework.lib",
            "NightFramework.pri", "App.pri",
        ):
            stale_artifact = binary_dir / generated_artifact
            if stale_artifact.is_file():
                stale_artifact.unlink()
        stale_runtime = binary_dir / "runtime"
        for generated_dll in (
            "Microsoft.Web.WebView2.Core.dll",
            "Microsoft.WindowsAppRuntime.Bootstrap.dll",
        ):
            stale_artifact = stale_runtime / generated_dll
            if stale_artifact.is_file():
                stale_artifact.unlink()
        framework_project, game_project, app_project = write_msbuild_project(
            manifest, msbuild_project, generated_files, generated_root,
            extra_link_libraries, binary_dir,
        )
        for project_file, label in (
            (framework_project, "Building NightFramework.dll"),
            (game_project, "Building game.dll"),
            (app_project, "Building app launcher"),
        ):
            run_command(
                [str(msbuild), str(project_file), "/m",
                 "/p:Configuration=" + manifest["configuration"], "/p:Platform=x64"],
                manifest["root"],
                label,
            )

    executable = binary_dir / (manifest["name"] + ".exe")
    if not executable.is_file():
        raise NightBuildError(f"Build succeeded but the app executable was not found: {executable}")
    for required in ("NightFramework.dll", "game.dll"):
        artifact = binary_dir / required
        if not artifact.is_file():
            raise NightBuildError(f"Build succeeded but required output was not found: {artifact}")
    shutil.copy2(manifest["pak_path"], binary_dir / manifest["pak_path"].name)
    runtime_dir = binary_dir / "runtime"
    for runtime_dll in binary_dir.glob("*.dll"):
        if runtime_dll.name.casefold() in {"nightframework.dll", "game.dll"}:
            continue
        runtime_dir.mkdir(parents=True, exist_ok=True)
        destination = runtime_dir / runtime_dll.name
        shutil.copy2(runtime_dll, destination)
        runtime_dll.unlink()
    shader_source_dir = manifest["framework_root"] / "src" / "render" / "shaders"
    shader_output_dir = runtime_dir / "shaders"
    shader_output_dir.mkdir(parents=True, exist_ok=True)
    for shader_name in (
        "fullscreen_vs.hlsl", "framebuffer_ps.hlsl",
        "pbr_vs.hlsl", "pbr_ps.hlsl", "pbr_shadow_vs.hlsl",
    ):
        shader_source = shader_source_dir / shader_name
        if not shader_source.is_file():
            raise NightBuildError(f"Required DirectX shader was not found: {shader_source}")
        shutil.copy2(shader_source, shader_output_dir / shader_name)
    print(f"[Night] Built {executable}")
    return executable


def build_web_project(manifest):
    if manifest["extension"] in {".cp", ".hx"}:
        raise NightBuildError(
            "The WebAssembly target currently requires a C or C++ entry source."
        )
    emcc = find_emscripten(manifest, "emcc", "emcc", "Emscripten C compiler")
    empp = find_emscripten(manifest, "empp", "em++", "Emscripten C++ compiler")
    output_dir = manifest["output"] / "web"
    output_dir.mkdir(parents=True, exist_ok=True)
    try:
        manifest["pak_path"].relative_to(manifest["assets_dir"])
    except ValueError:
        pass
    else:
        raise NightBuildError("'assets.pak' must be outside the assets source directory.")
    manifest["pak_path"].parent.mkdir(parents=True, exist_ok=True)
    manifest["pak_path"].write_bytes(build_asset_pack(manifest["assets_dir"]))

    framework_sources = [
        "src/audio/night_audio.c",
        "src/core/night_assets.c",
        "src/core/night_core.c",
        "src/core/night_platform_stubs.c",
        "src/layers/layer_app.c",
        "src/layers/layer_systemui.c",
        "src/layers/layer_ui.c",
        "src/layers/layer_window.c",
        "src/render/night_backend_cpu.c",
        "src/render/night_backend_unavailable.c",
        "src/render/night_render.c",
        "src/render/night_sprite.c",
    ]
    framework = manifest["framework_root"]
    framework_wasm = output_dir / "NightFramework.wasm"
    game_js = output_dir / "game.js"
    game_wasm = output_dir / "game.wasm"

    with tempfile.TemporaryDirectory(prefix="night-web-", dir=manifest["output"]) as temporary:
        generated_root = Path(temporary)
        game_sources, extra_link_libraries = transpile_source(manifest, generated_root)
        if extra_link_libraries:
            raise NightBuildError("C% linker libraries are not available for the WebAssembly target.")
        bridge = generated_root / "night_web_bridge.cpp"
        bridge.write_text(
            r'''#include <emscripten.h>
#include "night_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

EM_JS(int, night_js_canvas_init_impl, (int width, int height), {
    var canvas = Module.canvas || document.getElementById("canvas");
    if (!canvas) return 0;
    canvas.width = width;
    canvas.height = height;
    canvas.tabIndex = 0;
    canvas.style.width = "100%";
    canvas.style.height = "100%";
    canvas.style.touchAction = "none";
    canvas.focus();
    var sendMouse = function(event) {
        var rect = canvas.getBoundingClientRect();
        if (!rect.width || !rect.height) return;
        var x = (event.clientX - rect.left) * canvas.width / rect.width;
        var y = (event.clientY - rect.top) * canvas.height / rect.height;
        Module._night_web_mouse(x, y, event.buttons || 0);
    };
    var sendTouch = function(event, down) {
        var rect = canvas.getBoundingClientRect();
        if (!rect.width || !rect.height) return;
        var x = (event.clientX - rect.left) * canvas.width / rect.width;
        var y = (event.clientY - rect.top) * canvas.height / rect.height;
        Module._night_web_touch(event.pointerId, x, y, down ? 1 : 0);
    };
    var resumePendingAudio = function() {
        var audio = Module.__nightAudio;
        if (!audio || !Module.__nightAudioPending) return;
        try {
            var promise = audio.play();
            if (promise && promise.then) {
                promise.then(function() {
                    if (audio === Module.__nightAudio) Module.__nightAudioPending = false;
                }).catch(function(error) {
                    console.warn("Night Audio is waiting for browser permission:", error);
                });
            }
        } catch (error) {
            console.warn("Night Audio could not resume:", error);
        }
    };
    if (!canvas.__nightEventsBound) {
        canvas.__nightEventsBound = true;
        canvas.addEventListener("keydown", function(event) {
            resumePendingAudio();
            Module._night_web_key(event.keyCode, 1);
            event.preventDefault();
        });
        canvas.addEventListener("keyup", function(event) {
            Module._night_web_key(event.keyCode, 0);
            event.preventDefault();
        });
        canvas.addEventListener("pointermove", function(event) {
            sendMouse(event);
            if (event.pointerType === "touch") sendTouch(event, true);
        });
        canvas.addEventListener("pointerdown", function(event) {
            canvas.setPointerCapture(event.pointerId);
            resumePendingAudio();
            sendMouse(event);
            if (event.pointerType === "touch") sendTouch(event, true);
            event.preventDefault();
        });
        canvas.addEventListener("pointerup", function(event) {
            sendMouse(event);
            if (event.pointerType === "touch") sendTouch(event, false);
            event.preventDefault();
        });
        canvas.addEventListener("pointercancel", function(event) {
            sendMouse(event);
            if (event.pointerType === "touch") sendTouch(event, false);
            event.preventDefault();
        });
        canvas.addEventListener("contextmenu", function(event) {
            event.preventDefault();
        });
    }
    return 1;
});

EM_JS(double, night_js_get_time_ms_impl, (void), {
    return performance.now();
});

EM_JS(void, night_js_gamepad_poll_impl, (void), {
    var pads = navigator.getGamepads ? navigator.getGamepads() : [];
    for (var i = 0; i < 4; ++i) {
        var pad = pads[i];
        if (!pad || !pad.connected) {
            Module._night_web_gamepad(i, 0, 0, 0, 0, 0, 0, 0, 0);
            continue;
        }
        var buttons = 0;
        var map = [1, 2, 4, 8, 16, 32, 0, 0, 64, 128, 256, 512, 1024, 2048, 4096, 8192];
        for (var button = 0; button < map.length; ++button) {
            if (map[button] && pad.buttons[button] && pad.buttons[button].pressed) {
                buttons |= map[button];
            }
        }
        Module._night_web_gamepad(
            i, 1, buttons,
            pad.axes[0] || 0, pad.axes[1] || 0,
            pad.axes[2] || 0, pad.axes[3] || 0,
            pad.buttons[6] ? pad.buttons[6].value : 0,
            pad.buttons[7] ? pad.buttons[7].value : 0);
    }
});

EM_JS(int, night_js_audio_play_impl,
      (const uint8_t* data, size_t size, double volume, int loop), {
    try {
        var probe = document.createElement("audio");
        if (!probe.canPlayType("audio/ogg")) {
            console.error("Night Audio: this browser cannot decode OGG audio.");
            return 0;
        }
        if (Module.__nightAudio) {
            Module.__nightAudio.pause();
            Module.__nightAudio.removeAttribute("src");
            Module.__nightAudio.load();
        }
        if (Module.__nightAudioURL) URL.revokeObjectURL(Module.__nightAudioURL);
        var bytes = HEAPU8.slice(data, data + size);
        var url = URL.createObjectURL(new Blob([bytes], {type: "audio/ogg"}));
        var audio = new Audio(url);
        audio.volume = volume;
        audio.loop = loop !== 0;
        audio.preload = "auto";
        Module.__nightAudio = audio;
        Module.__nightAudioURL = url;
        Module.__nightAudioPending = true;
        audio.addEventListener("playing", function() {
            if (audio === Module.__nightAudio) Module.__nightAudioPending = false;
        });
        audio.addEventListener("error", function() {
            if (audio === Module.__nightAudio) {
                Module.__nightAudioPending = false;
                console.error("Night Audio: the OGG asset could not be decoded.");
            }
        });
        return 1;
    } catch (error) {
        console.error("Night Audio could not prepare OGG playback:", error);
        return 0;
    }
});

EM_JS(void, night_js_audio_stop_impl, (void), {
    var audio = Module.__nightAudio;
    if (audio) {
        audio.pause();
        audio.removeAttribute("src");
        audio.load();
        Module.__nightAudio = null;
    }
    if (Module.__nightAudioURL) URL.revokeObjectURL(Module.__nightAudioURL);
    Module.__nightAudioURL = null;
    Module.__nightAudioPending = false;
});

EM_JS(void, night_js_audio_pause_impl, (void), {
    if (Module.__nightAudio) Module.__nightAudio.pause();
    Module.__nightAudioPending = false;
});

EM_JS(void, night_js_audio_resume_impl, (void), {
    var audio = Module.__nightAudio;
    if (!audio) return;
    Module.__nightAudioPending = true;
    var promise = audio.play();
    if (promise && promise.catch) {
        promise.catch(function(error) {
            console.info("Night Audio is waiting for browser permission:", error);
        });
    }
});

EM_JS(int, night_js_audio_is_playing_impl, (void), {
    var audio = Module.__nightAudio;
    return audio && !audio.paused && !audio.ended ? 1 : 0;
});

EM_JS(void, night_js_audio_set_volume_impl, (double volume), {
    if (Module.__nightAudio) Module.__nightAudio.volume = volume;
});

EM_JS(int, night_js_vibrate_impl, (double duration, double intensity), {
    if (!navigator.vibrate) return 0;
    return navigator.vibrate(Math.max(1, Math.round(duration * 1000))) ? 1 : 0;
});

EM_JS(int, night_js_gamepad_rumble_impl,
      (int index, double low, double high, double duration), {
    var pads = navigator.getGamepads ? navigator.getGamepads() : [];
    var pad = pads[index];
    if (!pad || !pad.connected) return 0;
    var actuator = pad.vibrationActuator ||
        (pad.hapticActuators && pad.hapticActuators.length ? pad.hapticActuators[0] : null);
    if (!actuator) return 0;
    try {
        if (duration === 0 && typeof actuator.reset === "function") {
            actuator.reset();
            return 1;
        }
        var milliseconds = Math.max(1, Math.round(duration * 1000));
        if (typeof actuator.playEffect === "function") {
            var effect = actuator.playEffect("dual-rumble", {
                duration: milliseconds,
                strongMagnitude: low,
                weakMagnitude: high
            });
            if (effect && effect.catch) effect.catch(function(error) {
                console.error("Gamepad rumble failed:", error);
            });
            return 1;
        }
        if (typeof actuator.pulse === "function") {
            var pulse = actuator.pulse(Math.max(low, high), milliseconds);
            if (pulse && pulse.catch) pulse.catch(function(error) {
                console.error("Gamepad haptics failed:", error);
            });
            return 1;
        }
    } catch (error) {
        console.error("Gamepad haptics failed:", error);
    }
    return 0;
});

EM_JS(void, night_js_canvas_present_impl,
      (const uint32_t* pixels, int width, int height), {
    var canvas = Module.canvas;
    var context = canvas && canvas.getContext("2d");
    if (!context || !pixels || width <= 0 || height <= 0) return;
    var bytes = new Uint8ClampedArray(HEAPU8.buffer,
                                     pixels, width * height * 4);
    context.putImageData(new ImageData(bytes, width, height), 0, 0);
});

EMSCRIPTEN_KEEPALIVE int night_js_canvas_init(int width, int height) {
    return night_js_canvas_init_impl(width, height);
}

EMSCRIPTEN_KEEPALIVE double night_js_get_time_ms(void) {
    return night_js_get_time_ms_impl();
}

EMSCRIPTEN_KEEPALIVE void night_js_gamepad_poll(void) {
    night_js_gamepad_poll_impl();
}

EMSCRIPTEN_KEEPALIVE int night_web_vibrate(float duration, float intensity) {
    (void)intensity;
    return night_js_vibrate_impl(duration, intensity);
}

EMSCRIPTEN_KEEPALIVE int night_web_gamepad_rumble(int gamepad, float low,
                                                   float high, float duration) {
    return night_js_gamepad_rumble_impl(gamepad, low, high, duration);
}

EMSCRIPTEN_KEEPALIVE bool night_audio_platform_play_ogg(const uint8_t* data,
                                                         size_t size,
                                                         float volume,
                                                         bool loop,
                                                         bool music_haptics) {
    (void)music_haptics;
    return night_js_audio_play_impl(data, size, volume, loop ? 1 : 0) != 0;
}

EMSCRIPTEN_KEEPALIVE void night_audio_platform_stop(void) {
    night_js_audio_stop_impl();
}

EMSCRIPTEN_KEEPALIVE void night_audio_platform_pause(void) {
    night_js_audio_pause_impl();
}

EMSCRIPTEN_KEEPALIVE void night_audio_platform_resume(void) {
    night_js_audio_resume_impl();
}

EMSCRIPTEN_KEEPALIVE bool night_audio_platform_is_playing(void) {
    return night_js_audio_is_playing_impl() != 0;
}

EMSCRIPTEN_KEEPALIVE void night_audio_platform_set_volume(float volume) {
    night_js_audio_set_volume_impl(volume);
}

EMSCRIPTEN_KEEPALIVE void night_audio_platform_shutdown(void) {
    night_js_audio_stop_impl();
}

EMSCRIPTEN_KEEPALIVE void night_js_canvas_present(const uint32_t* pixels,
                                                   int width, int height) {
    night_js_canvas_present_impl(pixels, width, height);
}

EMSCRIPTEN_KEEPALIVE void night_web_key(int key, int down) {
    night_platform_apply_key(key, down != 0);
}

EMSCRIPTEN_KEEPALIVE void night_web_mouse(int x, int y, int buttons) {
    night_platform_apply_mouse_position(x, y);
    night_platform_apply_mouse_button(0, (buttons & 1) != 0);
    night_platform_apply_mouse_button(1, (buttons & 2) != 0);
    night_platform_apply_mouse_button(2, (buttons & 4) != 0);
}

EMSCRIPTEN_KEEPALIVE void night_web_touch(int id, float x, float y, int down) {
    night_platform_apply_touch(id, x, y, down != 0);
}

EMSCRIPTEN_KEEPALIVE void night_web_gamepad(int gamepad, int connected, int buttons,
                                            float left_x, float left_y,
                                            float right_x, float right_y,
                                            float left_trigger, float right_trigger) {
    float axes[NIGHT_GAMEPAD_AXIS_COUNT] = {
        left_x, left_y, right_x, right_y, left_trigger, right_trigger
    };
    night_platform_apply_gamepad(gamepad, connected != 0, (uint32_t)buttons, axes);
}

#ifdef __cplusplus
}
#endif
''',
            encoding="utf-8",
        )

        run_command(
            [
                emcc, "-O2", "-fPIC", "-sSIDE_MODULE=1",
                "-I", str(framework / "include"),
                "-I", str(framework / "src"),
                *[str(framework / source) for source in framework_sources],
                "-lm",
                "-o", str(framework_wasm),
            ],
            manifest["root"],
            "Building NightFramework.wasm",
        )

        run_command(
            [
                empp, "-O2", "-std=c++17", "-sMAIN_MODULE=1",
                "-sALLOW_MEMORY_GROWTH=1", "-sFORCE_FILESYSTEM=1",
                "-sENVIRONMENT=web", "-sNO_EXIT_RUNTIME=1",
                "-I", str(framework / "include"),
                "-I", str(framework / "src"),
                "-I", str(manifest["root"]),
                "-I", str(manifest["main"].parent),
                "-I", str(manifest["root"] / "scenes"),
                str(framework_wasm),
                *[str(source) for source in game_sources],
                str(bridge),
                "--embed-file", str(manifest["pak_path"]) + "@/assets.pak",
                "-o", str(game_js),
            ],
            manifest["root"],
            "Building game.js and game.wasm",
        )

    html = (
        "<!doctype html>\n"
        '<html lang="en">\n'
        "<head>\n"
        '  <meta charset="utf-8">\n'
        '  <meta name="viewport" content="width=device-width, initial-scale=1">\n'
        f"  <title>{manifest['name']}</title>\n"
        "  <style>\n"
        "    html, body { width: 100%; height: 100%; margin: 0; background: #0c111c; }\n"
        "    body { display: grid; place-items: center; overflow: hidden; }\n"
        "    canvas { width: min(100vw, 177.78vh); height: min(100vh, 56.25vw); outline: none; }\n"
        "  </style>\n"
        "</head>\n"
        "<body>\n"
        '  <canvas id="canvas" aria-label="NightFramework game"></canvas>\n'
        "  <script>\n"
        "    var Module = {\n"
        "      canvas: document.getElementById('canvas'),\n"
        "      print: function(text) { console.log(text); },\n"
        "      printErr: function(text) { console.error(text); },\n"
        "      onAbort: function(reason) { console.error('NightFramework aborted:', reason); }\n"
        "    };\n"
        "  </script>\n"
        '  <script src="game.js"></script>\n'
        "</body>\n"
        "</html>\n"
    )
    (output_dir / "App.html").write_text(html, encoding="utf-8")
    required = (framework_wasm, game_js, game_wasm, output_dir / "App.html")
    missing = [path for path in required if not path.is_file()]
    if missing:
        raise NightBuildError(
            "WebAssembly build did not produce: " + ", ".join(str(path) for path in missing)
        )
    print(f"[Night] Built WebAssembly app in {output_dir}")
    return output_dir / "App.html"


def run_project(project):
    manifest = read_manifest(project)
    executable = build_project(project)
    if manifest["platform"] == "web":
        raise NightBuildError(
            f"Web app built at {executable}; serve its folder over HTTP to run it in a browser."
        )
    if manifest["platform"] == "android":
        raise NightBuildError(
            f"Android app built at {executable}; install it on a device or emulator with adb."
        )
    if manifest["platform"] == "ios":
        raise NightBuildError(
            f"iOS app built at {executable}; deploy it to a device or simulator with Xcode."
        )
    result = subprocess.run([str(executable)], cwd=str(executable.parent), check=False)
    return result.returncode


def new_project(destination, name, language, framework_root, platform=None):
    destination = Path(destination).resolve()
    if language not in {"c", "cpp", "cp", "hx", "java", "kotlin", "objc", "swift"}:
        raise NightBuildError("Choose one of: c, cpp, cp, hx, java, kotlin, objc or swift.")
    name = name or destination.name
    if not APP_NAME_PATTERN.fullmatch(name):
        raise NightBuildError("App name contains unsupported characters.")

    extensions = {
        "c": ".c", "cpp": ".cpp", "cp": ".cp", "hx": ".hx",
        "java": ".java", "kotlin": ".kt",
        "objc": ".m", "swift": ".swift",
    }
    platform = platform or {
        "java": "android", "kotlin": "android", "swift": "ios", "objc": "macos"
    }.get(language, "windows")
    if platform not in {"windows", "web", "android", "ios", "macos", "linux"}:
        raise NightBuildError(f"Unknown target platform: {platform}")
    if platform == "android" and language not in {"java", "kotlin"}:
        raise NightBuildError("Android projects must use Java or Kotlin; the Android target does not use the NDK.")
    if platform == "ios" and language != "swift":
        raise NightBuildError("iOS projects use a Swift entry point and the native Objective-C host.")
    if platform == "web" and language not in {"c", "cpp"}:
        raise NightBuildError("WebAssembly projects currently require a C or C++ entry point.")
    if platform == "linux" and language not in {"c", "cpp"}:
        raise NightBuildError("Linux projects currently require a C or C++ entry point.")
    if platform == "macos" and language not in {"c", "cpp", "objc"}:
        raise NightBuildError("macOS projects currently require C, C++, or Objective-C.")
    if language in {"java", "kotlin"} and platform != "android":
        raise NightBuildError("Java and Kotlin projects currently target Android.")
    if language == "objc" and platform != "macos":
        raise NightBuildError("Objective-C app templates currently target macOS.")
    if language == "swift" and platform != "ios":
        raise NightBuildError("Swift app templates currently target iOS.")
    main_relative = Path("src") / ("main" + extensions[language])
    scene_relative = Path("scenes") / ("MainScene" + extensions[language])
    if language == "hx":
        main_relative = Path("src") / "Main.hx"
        scene_relative = Path("scenes") / "MainScene.hx"
    elif language in {"java", "kotlin"}:
        main_relative = Path("src") / ("MainGame" + extensions[language])
    elif language == "swift":
        main_relative = Path("src") / "MainGame.swift"
    elif language == "objc":
        scene_relative = Path("scenes") / "MainScene.h"
    package = "com.example.app"
    framework = Path(framework_root).resolve()
    manifest = "\n".join(
        [
            "[app]",
            f"name = {json.dumps(name)}",
            f"package = {json.dumps(package)}",
            f"main = {json.dumps(main_relative.as_posix())}",
            "",
            "[build]",
            f'platform = "{platform}"',
            'configuration = "Release"',
            'output = ".night"',
            "",
            "[framework]",
            f"path = {json.dumps(framework.as_posix())}",
            "",
            "[assets]",
            'directory = "assets"',
            'pak = "assets.pak"',
            "",
            "[toolchains]",
            'cpct_python = ""',
            'haxe = "haxe"',
            'haxe_class_path = "src"',
            'haxe_main = "Main"',
            "",
        ]
    )

    if language == "java":
        source = (framework / "platforms" / "android" / "templates" / "MainGame.java")
        source = source.read_text(encoding="utf-8").replace("{{PACKAGE}}", package)
        scene_source = (
            framework / "platforms" / "android" / "templates" / "MainScene.java"
        ).read_text(encoding="utf-8").replace("{{PACKAGE}}", package)
    elif language == "kotlin":
        source = (framework / "platforms" / "android" / "templates" / "MainGame.kt")
        source = source.read_text(encoding="utf-8").replace("{{PACKAGE}}", package)
        scene_source = (
            framework / "platforms" / "android" / "templates" / "MainScene.kt"
        ).read_text(encoding="utf-8").replace("{{PACKAGE}}", package)
    elif language == "swift":
        source = (framework / "platforms" / "ios" / "templates" / "MainGame.swift")
        source = source.read_text(encoding="utf-8")
        scene_source = (
            framework / "platforms" / "ios" / "templates" / "MainScene.swift"
        ).read_text(encoding="utf-8")
    elif language == "objc":
        source = (framework / "platforms" / "macos" / "templates" / "main.m")
        source = source.read_text(encoding="utf-8")
        scene_source = (
            framework / "platforms" / "macos" / "templates" / "MainScene.h"
        ).read_text(encoding="utf-8")
        scene_impl_relative = Path("scenes") / "MainScene.m"
        scene_impl = (
            framework / "platforms" / "macos" / "templates" / "MainScene.m"
        ).read_text(encoding="utf-8")
    elif language == "c":
        source = """#include <night.h>
#include "MainScene.h"

int main(void) {
    NightConfig config = night_default_config();
    config.title = "NightFramework App";
    config.assetsPak = "assets.pak";
    NightGameCallbacks callbacks = {0};
    callbacks.on_init = scene_init;
    callbacks.on_render = scene_render;
    return night_run_game(&config, &callbacks);
}
"""
    elif language == "cpp":
        source = """#include <night/night.hpp>
#include "MainScene.h"

int main() {
    NightConfig config = night_default_config();
    config.title = "NightFramework App";
    config.assetsPak = "assets.pak";
    NightGameCallbacks callbacks = {};
    callbacks.on_init = scene_init;
    callbacks.on_render = scene_render;
    return night_run_game(&config, &callbacks);
}
"""
    elif language == "cp":
        source = """#include<night.h>

namespace (app.main) {
    static int main() {
        @c {
            NightConfig config = night_default_config();
            config.title = "NightFramework App";
            config.assetsPak = "assets.pak";
            if (!night_init(&config)) return -1;
        }
        while (night_poll_events()) {
            @c { night_begin_frame(); }
            scene_render();
            @c { night_end_frame(); }
        }
        @c { night_shutdown(); }
        return 0;
    }
}
"""
    else:
        source = """package;

import night.Night;
import night.SystemUI;
import scenes.MainScene;

class Main {
    static function main():Void {
        if (!Night.init("NightFramework App", "assets.pak")) return;
        SystemUI.setTheme(Night.MATERIAL_EXPRESSIVE);
        var scene = new MainScene();
        while (Night.pollEvents()) {
            Night.beginFrame();
            scene.render();
            Night.endFrame();
        }
        Night.shutdown();
    }
}
"""

    if language == "c":
        scene_source = """#ifndef NIGHT_APP_MAIN_SCENE_H
#define NIGHT_APP_MAIN_SCENE_H
void scene_init(void* user_data);
void scene_render(void* user_data);
#endif
"""
        scene_relative = Path("scenes") / "MainScene.h"
        scene_impl_relative = Path("scenes") / "MainScene.c"
        scene_impl = """#include <night.h>
#include "MainScene.h"

static NightSprite* wallpaper;

void scene_init(void* user_data) {
    (void)user_data;
    wallpaper = night_sprite_create();
    if (!wallpaper || !night_sprite_load(wallpaper, "bg.png", NIGHT_IMAGE_PNG)) {
        night_systemui_snackbar("Assets", "Add bg.png to the assets folder", 4.0f);
    }
}

void scene_render(void* user_data) {
    (void)user_data;
    night_app_clear(night_rgba(20, 24, 36, 255));
    if (wallpaper) night_sprite_draw(wallpaper);
    night_ui_label(24.0f, 24.0f, "Hello from NightFramework (C)", 2.0f,
                   night_rgba(255, 255, 255, 255));
}
"""
        source = source.replace('"MainScene.h"', '"../scenes/MainScene.h"')
    elif language == "cpp":
        scene_source = """#pragma once
void scene_init(void* user_data);
void scene_render(void* user_data);
"""
        scene_relative = Path("scenes") / "MainScene.h"
        scene_impl_relative = Path("scenes") / "MainScene.cpp"
        scene_impl = """#include <night/night.hpp>

static night::Sprite windowsWallpaper;
static bool wallpaperLoaded = false;

void scene_init(void*) {
    wallpaperLoaded = windowsWallpaper.graphics.load("bg.png", night::PNG);
    if (!wallpaperLoaded) {
        night::SystemUI::snackBar("Assets", "Add bg.png to the assets folder", 4.0f);
    }
}

void scene_render(void*) {
    night::AppLayer::clear(night_rgba(20, 24, 36, 255));
    if (wallpaperLoaded) {
        night::AppLayer::add(windowsWallpaper);
    } else {
        night::UILayer::label(24.0f, 24.0f, "Hello from NightFramework (C++)", 2.0f,
                              night_rgba(255, 255, 255, 255));
    }
}
"""
    elif language in {"java", "kotlin"}:
        scene_relative = Path("scenes") / ("MainScene" + extensions[language])
    elif language == "swift":
        scene_relative = Path("scenes") / "MainScene.swift"
    elif language == "hx":
        scene_source = """package scenes;

import cxx.SharedPtr;
import night.AppLayer;
import night.Sprite;
import night.SystemUI;

class MainScene {
    var wallpaper:SharedPtr<Sprite>;
    var loaded:Bool = false;

    public function new() {
        wallpaper = new Sprite();
        loaded = wallpaper.load("bg.png");
        if (!loaded) {
            SystemUI.snackBar("Assets", "Add bg.png to the assets folder", 4.0);
        }
    }

    public function render():Void {
        AppLayer.clear(20, 24, 36, 255);
        if (loaded) AppLayer.add(wallpaper);
    }
}
"""
        scene_relative = Path("scenes") / "MainScene.hx"
    elif language == "cp":
        scene_source = """void scene_render() {
    @c {
        night_app_clear(night_rgba(20, 24, 36, 255));
        night_ui_label(24.0f, 24.0f, "NightFramework (C%)", 2.0f,
                       night_rgba(255, 255, 255, 255));
    }
}
"""
        scene_impl_relative = scene_relative
        scene_impl = scene_source

    files = {
        Path("app.toml"): manifest,
        main_relative: source,
        scene_relative: scene_source,
        Path("night.cmd"): (
            "@echo off\r\n"
            "setlocal\r\n"
            'cd /d "%~dp0"\r\n'
            f'python "{(framework / "tools" / "night.py").as_posix()}" %*\r\n'
        ),
    }
    if language in {"c", "cpp"}:
        files[scene_impl_relative] = scene_impl
    elif language == "objc":
        files[scene_impl_relative] = scene_impl
    elif language in {"java", "kotlin"}:
        files[scene_relative] = scene_source
    elif language == "cp":
        files[main_relative] = source.replace(
            "#include<night.h>", "#include<night.h>\n#include<../scenes/MainScene>"
        )
    if language == "c":
        files[scene_impl_relative] = scene_impl
    if language == "cp":
        files[scene_impl_relative] = scene_impl

    collisions = [destination / relative for relative in files if (destination / relative).exists()]
    if collisions:
        joined = "\n".join(str(path) for path in collisions)
        raise NightBuildError(f"Refusing to overwrite existing project files:\n{joined}")
    destination.mkdir(parents=True, exist_ok=True)
    for relative, content in files.items():
        target = destination / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(content, encoding="utf-8", newline="")
    (destination / "assets").mkdir(parents=True, exist_ok=True)
    print(f"[Night] Created {name} in {destination}")
    print(f"[Night] Main source: {main_relative.as_posix()} ({language})")


def doctor():
    print(f"Python {sys.version.split()[0]} (TOML support: {'yes' if sys.version_info >= (3, 11) else 'no'})")
    for tool in ("cmake", "haxe", "cpct.py"):
        print(f"{tool}: {shutil.which(tool) or 'not found'}")
    try:
        print(f"MSBuild: {find_msbuild()}")
    except NightBuildError:
        print("MSBuild: not found")
    print(f"NightFramework: {FRAMEWORK_ROOT}")


def main(argv=None):
    parser = argparse.ArgumentParser(prog="night", description="NightFramework app builder")
    commands = parser.add_subparsers(dest="command", required=True)

    create = commands.add_parser("new", help="create an app project")
    create.add_argument("destination", nargs="?", type=Path, default=Path(r"C:\App"))
    create.add_argument("--name")
    create.add_argument(
        "--language",
        choices=("c", "cpp", "cp", "hx", "java", "kotlin", "objc", "swift"),
        default="cpp",
    )
    create.add_argument(
        "--platform",
        choices=("windows", "web", "android", "ios", "macos", "linux"),
    )
    create.add_argument("--framework", type=Path, default=FRAMEWORK_ROOT)

    build = commands.add_parser("build", help="build app.toml")
    build.add_argument("project", nargs="?", type=Path, default=Path.cwd())
    build.add_argument(
        "--platform",
        choices=("windows", "web", "android", "ios", "macos", "linux"),
        help="override app.toml's build.platform for this build",
    )

    run = commands.add_parser("run", help="build and run app.toml")
    run.add_argument("project", nargs="?", type=Path, default=Path.cwd())

    commands.add_parser("doctor", help="show available build tools")
    args = parser.parse_args(argv)
    try:
        if args.command == "new":
            new_project(
                args.destination, args.name, args.language, args.framework, args.platform
            )
            return 0
        if args.command == "build":
            build_project(args.project, args.platform)
            return 0
        if args.command == "run":
            return run_project(args.project)
        doctor()
        return 0
    except NightBuildError as exc:
        print(f"[Night] error: {exc}", file=sys.stderr)
        return 1
    except OSError as exc:
        print(f"[Night] error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
