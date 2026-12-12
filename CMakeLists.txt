cmake_minimum_required(VERSION 3.20)
project(NightFramework VERSION 0.1.0 LANGUAGES C CXX)

option(NIGHT_BUILD_EXAMPLES "Build the C and C++ examples" ON)
set(NIGHT_WEBVIEW2_ROOT "" CACHE PATH "WebView2 SDK native package directory")
include(CTest)

set(NIGHT_LUA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lua-5.4.8/src")
set(NIGHT_LUA_SOURCES
    ${NIGHT_LUA_DIR}/lapi.c
    ${NIGHT_LUA_DIR}/lcode.c
    ${NIGHT_LUA_DIR}/lctype.c
    ${NIGHT_LUA_DIR}/ldebug.c
    ${NIGHT_LUA_DIR}/ldo.c
    ${NIGHT_LUA_DIR}/ldump.c
    ${NIGHT_LUA_DIR}/lfunc.c
    ${NIGHT_LUA_DIR}/lgc.c
    ${NIGHT_LUA_DIR}/llex.c
    ${NIGHT_LUA_DIR}/lmem.c
    ${NIGHT_LUA_DIR}/lobject.c
    ${NIGHT_LUA_DIR}/lopcodes.c
    ${NIGHT_LUA_DIR}/lparser.c
    ${NIGHT_LUA_DIR}/lstate.c
    ${NIGHT_LUA_DIR}/lstring.c
    ${NIGHT_LUA_DIR}/ltable.c
    ${NIGHT_LUA_DIR}/ltm.c
    ${NIGHT_LUA_DIR}/lundump.c
    ${NIGHT_LUA_DIR}/lvm.c
    ${NIGHT_LUA_DIR}/lzio.c
    ${NIGHT_LUA_DIR}/lauxlib.c
    ${NIGHT_LUA_DIR}/lbaselib.c
    ${NIGHT_LUA_DIR}/lcorolib.c
    ${NIGHT_LUA_DIR}/ldblib.c
    ${NIGHT_LUA_DIR}/liolib.c
    ${NIGHT_LUA_DIR}/lmathlib.c
    ${NIGHT_LUA_DIR}/loadlib.c
    ${NIGHT_LUA_DIR}/loslib.c
    ${NIGHT_LUA_DIR}/lstrlib.c
    ${NIGHT_LUA_DIR}/ltablib.c
    ${NIGHT_LUA_DIR}/lutf8lib.c
    ${NIGHT_LUA_DIR}/linit.c
)

add_library(nightframework STATIC
    src/audio/night_audio.c
    src/core/night_assets.c
    src/core/night_core.c
    src/core/night_haptics.c
    src/core/night_lua.c
    src/core/night_memory.c
    src/core/night_model.c
    src/layers/layer_app.c
    src/layers/layer_systemui.c
    src/layers/layer_ui.c
    src/layers/layer_window.c
    src/render/night_backend_cpu.c
    src/render/night_backend_unavailable.c
    src/render/night_dxr_shadows_stub.c
    src/render/night_font.c
    src/render/night_render.c
    src/render/night_sprite.c
    src/render/night_texture_atlas.c
    src/render/night_video_sprite.c
    ${NIGHT_LUA_SOURCES}
)

target_include_directories(nightframework
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
            ${CMAKE_CURRENT_SOURCE_DIR}/third_party
            ${NIGHT_LUA_DIR}
)
target_compile_features(nightframework PUBLIC c_std_99)
target_compile_definitions(nightframework PUBLIC NIGHT_STATIC)

if(WIN32)
    target_compile_features(nightframework PRIVATE cxx_std_17)
    target_sources(nightframework PRIVATE
        src/core/night_window_win32.c
        src/render/night_backend_dx11.c
        src/render/night_dxr_shadows.cpp
    )
    target_link_libraries(nightframework PUBLIC d3d11 d3d12 d3dcompiler dxgi dxguid gdi32 mfplat mfreadwrite mfuuid ole32 user32 uuid windowscodecs winhttp winmm xinput9_1_0)
    if(MSVC)
        target_sources(nightframework PRIVATE src/audio/night_audio_winrt.cpp)
        target_compile_features(nightframework PRIVATE cxx_std_17)
        target_link_libraries(nightframework PUBLIC windowsapp)
    endif()
elseif(APPLE)
    target_compile_definitions(nightframework PRIVATE LUA_USE_MACOSX)
    enable_language(OBJC)
    target_sources(nightframework PRIVATE
        src/audio/night_audio_apple.m
        src/core/night_window_apple.m
        src/render/night_backend_metal.m
    )
    set_source_files_properties(
        src/audio/night_audio_apple.m
        src/core/night_window_apple.m
        src/render/night_backend_metal.m
        PROPERTIES COMPILE_FLAGS "-fobjc-arc"
    )
    find_library(NIGHT_METAL_FRAMEWORK Metal REQUIRED)
    find_library(NIGHT_QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)
    find_library(NIGHT_GAMECONTROLLER_FRAMEWORK GameController REQUIRED)
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        target_sources(nightframework PRIVATE third_party/stb_vorbis.c)
        target_include_directories(nightframework PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
        find_library(NIGHT_UIKIT_FRAMEWORK UIKit REQUIRED)
        find_library(NIGHT_AUDIOTOOLBOX_FRAMEWORK AudioToolbox REQUIRED)
        find_library(NIGHT_AVFAUDIO_FRAMEWORK AVFAudio REQUIRED)
        find_library(NIGHT_COREHAPTICS_FRAMEWORK CoreHaptics REQUIRED)
        target_link_libraries(nightframework PUBLIC
            ${NIGHT_METAL_FRAMEWORK}
            ${NIGHT_QUARTZCORE_FRAMEWORK}
            ${NIGHT_GAMECONTROLLER_FRAMEWORK}
            ${NIGHT_UIKIT_FRAMEWORK}
            ${NIGHT_AUDIOTOOLBOX_FRAMEWORK}
            ${NIGHT_AVFAUDIO_FRAMEWORK}
            ${NIGHT_COREHAPTICS_FRAMEWORK}
        )
    else()
        find_library(NIGHT_COCOA_FRAMEWORK Cocoa REQUIRED)
        target_link_libraries(nightframework PUBLIC
            ${NIGHT_METAL_FRAMEWORK}
            ${NIGHT_QUARTZCORE_FRAMEWORK}
            ${NIGHT_GAMECONTROLLER_FRAMEWORK}
            ${NIGHT_COCOA_FRAMEWORK}
        )
    endif()
elseif(ANDROID)
    target_sources(nightframework PRIVATE src/core/night_window_android.c)
    target_link_libraries(nightframework PUBLIC android log)
elseif(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
    target_compile_definitions(nightframework PRIVATE LUA_USE_LINUX)
    target_sources(nightframework PRIVATE src/core/night_window_linux.c)
    target_link_libraries(nightframework PUBLIC m ${CMAKE_DL_LIBS})

    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(NIGHT_X11 QUIET IMPORTED_TARGET x11)
        if(NIGHT_X11_FOUND)
            target_compile_definitions(nightframework PRIVATE NIGHT_HAS_X11=1)
            target_link_libraries(nightframework PRIVATE PkgConfig::NIGHT_X11)
        endif()

        pkg_check_modules(NIGHT_WAYLAND_CLIENT QUIET IMPORTED_TARGET wayland-client)
        pkg_check_modules(NIGHT_WAYLAND_PROTOCOLS QUIET wayland-protocols)
        if(NIGHT_WAYLAND_CLIENT_FOUND AND NIGHT_WAYLAND_PROTOCOLS_FOUND)
            find_program(NIGHT_WAYLAND_SCANNER wayland-scanner)
            pkg_get_variable(NIGHT_WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
            set(NIGHT_XDG_SHELL_XML
                "${NIGHT_WAYLAND_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml")
            if(NIGHT_WAYLAND_SCANNER AND EXISTS "${NIGHT_XDG_SHELL_XML}")
                set(NIGHT_WAYLAND_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
                set(NIGHT_XDG_SHELL_HEADER
                    "${NIGHT_WAYLAND_GENERATED_DIR}/xdg-shell-client-protocol.h")
                set(NIGHT_XDG_SHELL_SOURCE
                    "${NIGHT_WAYLAND_GENERATED_DIR}/xdg-shell-protocol.c")
                add_custom_command(
                    OUTPUT "${NIGHT_XDG_SHELL_HEADER}" "${NIGHT_XDG_SHELL_SOURCE}"
                    COMMAND ${CMAKE_COMMAND} -E make_directory "${NIGHT_WAYLAND_GENERATED_DIR}"
                    COMMAND "${NIGHT_WAYLAND_SCANNER}" client-header
                        "${NIGHT_XDG_SHELL_XML}" "${NIGHT_XDG_SHELL_HEADER}"
                    COMMAND "${NIGHT_WAYLAND_SCANNER}" private-code
                        "${NIGHT_XDG_SHELL_XML}" "${NIGHT_XDG_SHELL_SOURCE}"
                    DEPENDS "${NIGHT_XDG_SHELL_XML}"
                    VERBATIM
                )
                target_sources(nightframework PRIVATE
                    "${NIGHT_XDG_SHELL_SOURCE}"
                    "${NIGHT_XDG_SHELL_HEADER}"
                )
                target_include_directories(nightframework PRIVATE
                    "${NIGHT_WAYLAND_GENERATED_DIR}")
                target_compile_definitions(nightframework PRIVATE NIGHT_HAS_WAYLAND=1)
                target_link_libraries(nightframework PRIVATE PkgConfig::NIGHT_WAYLAND_CLIENT)
            endif()
        endif()
    endif()
else()
    target_sources(nightframework PRIVATE
        src/core/night_platform_stubs.c
    )
    target_link_libraries(nightframework PUBLIC m)
endif()

if(WIN32)
    find_program(NIGHT_DXC_EXECUTABLE NAMES dxc.exe dxc)
    if(NOT NIGHT_DXC_EXECUTABLE)
        file(GLOB NIGHT_DXC_CANDIDATES
            "C:/Program Files (x86)/Windows Kits/10/bin/*/x64/dxc.exe")
        list(SORT NIGHT_DXC_CANDIDATES)
        if(NIGHT_DXC_CANDIDATES)
            list(GET NIGHT_DXC_CANDIDATES -1 NIGHT_DXC_EXECUTABLE)
        endif()
    endif()
    if(NIGHT_DXC_EXECUTABLE)
        set(NIGHT_DXR_SHADER "${CMAKE_CURRENT_BINARY_DIR}/runtime/shaders/rt_shadows.dxil")
        add_custom_command(
            OUTPUT "${NIGHT_DXR_SHADER}"
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "${CMAKE_CURRENT_BINARY_DIR}/runtime/shaders"
            COMMAND "${NIGHT_DXC_EXECUTABLE}" -T lib_6_3
                -exports "RayGen;Miss;ClosestHit" -Fo "${NIGHT_DXR_SHADER}"
                "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders/rt_shadows.hlsl"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders/rt_shadows.hlsl"
            VERBATIM
        )
        add_custom_target(night_dxr_shaders DEPENDS "${NIGHT_DXR_SHADER}")
        add_dependencies(nightframework night_dxr_shaders)
    else()
        message(STATUS "DXC not found; DXR shadows will use the rasterized fallback.")
    endif()
endif()

if(NIGHT_BUILD_EXAMPLES)
    add_executable(night_example_c examples/c/main.c)
    target_link_libraries(night_example_c PRIVATE nightframework)

    add_executable(night_example_cpp examples/cpp/main.cpp)
    target_compile_features(night_example_cpp PRIVATE cxx_std_11)
    target_link_libraries(night_example_cpp PRIVATE nightframework)

    add_executable(night_sparrow_atlas_example examples/c/sparrow_atlas.c)
    target_link_libraries(night_sparrow_atlas_example PRIVATE nightframework)

    add_executable(night_animate_atlas_example examples/c/animate_atlas.c)
    target_link_libraries(night_animate_atlas_example PRIVATE nightframework)

    add_executable(night_rain_example examples/c/rain_demo.c)
    target_link_libraries(night_rain_example PRIVATE nightframework)

    if(WIN32)
        add_executable(night_forest_game examples/forest/main.c)
        target_link_libraries(night_forest_game PRIVATE nightframework)

        set(NIGHT_WINDOWS_EXAMPLES night_forest_game)
        if(NOT NIGHT_WEBVIEW2_ROOT)
            if(DEFINED ENV{NUGET_PACKAGES})
                set(NIGHT_WEBVIEW2_NUGET_ROOT "$ENV{NUGET_PACKAGES}")
            elseif(DEFINED ENV{USERPROFILE})
                set(NIGHT_WEBVIEW2_NUGET_ROOT "$ENV{USERPROFILE}/.nuget/packages")
            endif()
            if(NIGHT_WEBVIEW2_NUGET_ROOT)
                file(GLOB NIGHT_WEBVIEW2_PACKAGE_DIRS
                    LIST_DIRECTORIES true
                    "${NIGHT_WEBVIEW2_NUGET_ROOT}/microsoft.web.webview2/*/build/native")
                list(SORT NIGHT_WEBVIEW2_PACKAGE_DIRS)
                list(LENGTH NIGHT_WEBVIEW2_PACKAGE_DIRS NIGHT_WEBVIEW2_PACKAGE_COUNT)
                if(NIGHT_WEBVIEW2_PACKAGE_COUNT GREATER 0)
                    math(EXPR NIGHT_WEBVIEW2_LAST_PACKAGE "${NIGHT_WEBVIEW2_PACKAGE_COUNT} - 1")
                    list(GET NIGHT_WEBVIEW2_PACKAGE_DIRS ${NIGHT_WEBVIEW2_LAST_PACKAGE}
                        NIGHT_WEBVIEW2_ROOT)
                endif()
            endif()
        endif()
        if(NIGHT_WEBVIEW2_ROOT)
            if(CMAKE_GENERATOR_PLATFORM MATCHES "ARM64")
                set(NIGHT_WEBVIEW2_ARCH arm64)
            elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
                set(NIGHT_WEBVIEW2_ARCH x64)
            else()
                set(NIGHT_WEBVIEW2_ARCH x86)
            endif()
            set(NIGHT_WEBVIEW2_INCLUDE_DIR "${NIGHT_WEBVIEW2_ROOT}/include")
            set(NIGHT_WEBVIEW2_LOADER_DLL
                "${NIGHT_WEBVIEW2_ROOT}/${NIGHT_WEBVIEW2_ARCH}/WebView2Loader.dll")
            if(EXISTS "${NIGHT_WEBVIEW2_INCLUDE_DIR}/WebView2.h" AND
               EXISTS "${NIGHT_WEBVIEW2_LOADER_DLL}")
                add_executable(night_webview_sprite_example
                    examples/c/webview_sprite.cpp)
                target_include_directories(night_webview_sprite_example PRIVATE
                    "${CMAKE_CURRENT_SOURCE_DIR}/src"
                    "${NIGHT_WEBVIEW2_INCLUDE_DIR}")
                target_compile_features(night_webview_sprite_example PRIVATE cxx_std_17)
                target_link_libraries(night_webview_sprite_example PRIVATE
                    nightframework windowscodecs ole32)
                add_custom_command(TARGET night_webview_sprite_example POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${NIGHT_WEBVIEW2_LOADER_DLL}"
                        "$<TARGET_FILE_DIR:night_webview_sprite_example>/WebView2Loader.dll")
                list(APPEND NIGHT_WINDOWS_EXAMPLES night_webview_sprite_example)
            else()
                message(STATUS "WebView2 SDK files not found under NIGHT_WEBVIEW2_ROOT; skipping the WebView sprite example.")
            endif()
        else()
            message(STATUS "WebView2 SDK not found; set NIGHT_WEBVIEW2_ROOT to build the WebView sprite example.")
        endif()

        foreach(example_target night_example_c night_example_cpp
                night_sparrow_atlas_example night_animate_atlas_example
                night_rain_example ${NIGHT_WINDOWS_EXAMPLES})
            add_custom_command(TARGET ${example_target} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory
                    "$<TARGET_FILE_DIR:${example_target}>/runtime/shaders"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders/fullscreen_vs.hlsl"
                    "$<TARGET_FILE_DIR:${example_target}>/runtime/shaders/fullscreen_vs.hlsl"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders/framebuffer_ps.hlsl"
                    "$<TARGET_FILE_DIR:${example_target}>/runtime/shaders/framebuffer_ps.hlsl"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders/fxaa_ps.hlsl"
                    "$<TARGET_FILE_DIR:${example_target}>/runtime/shaders/fxaa_ps.hlsl"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders/rain_ps.hlsl"
                    "$<TARGET_FILE_DIR:${example_target}>/runtime/shaders/rain_ps.hlsl"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders/pbr_vs.hlsl"
                    "$<TARGET_FILE_DIR:${example_target}>/runtime/shaders/pbr_vs.hlsl"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders/pbr_ps.hlsl"
                    "$<TARGET_FILE_DIR:${example_target}>/runtime/shaders/pbr_ps.hlsl"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders/pbr_shadow_vs.hlsl"
                    "$<TARGET_FILE_DIR:${example_target}>/runtime/shaders/pbr_shadow_vs.hlsl"
            )
            if(TARGET night_dxr_shaders)
                add_dependencies(${example_target} night_dxr_shaders)
                add_custom_command(TARGET ${example_target} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${NIGHT_DXR_SHADER}"
                        "$<TARGET_FILE_DIR:${example_target}>/runtime/shaders/rt_shadows.dxil"
                )
            endif()
        endforeach()
    endif()
endif()

if(BUILD_TESTING)
    add_executable(night_backend_support_test tests/backend_support.c)
    target_link_libraries(night_backend_support_test PRIVATE nightframework)
    add_test(NAME night_backend_support COMMAND night_backend_support_test)

    add_executable(night_assets_runtime_test tests/assets_runtime.c)
    target_include_directories(night_assets_runtime_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(night_assets_runtime_test PRIVATE nightframework)
    set(NIGHT_ASSETS_RUNTIME_ARGS
        "${CMAKE_CURRENT_BINARY_DIR}/night_assets_runtime_test.pak")
    if(WIN32 AND EXISTS "$ENV{WINDIR}/Fonts/arial.ttf")
        list(APPEND NIGHT_ASSETS_RUNTIME_ARGS "$ENV{WINDIR}/Fonts/arial.ttf")
    endif()
    add_test(NAME night_assets_runtime COMMAND night_assets_runtime_test
        ${NIGHT_ASSETS_RUNTIME_ARGS})

    add_executable(night_window_style_test tests/window_style.c)
    target_include_directories(night_window_style_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(night_window_style_test PRIVATE nightframework)
    add_test(NAME night_window_style COMMAND night_window_style_test)

    add_executable(night_render_layers_test tests/render_layers.c)
    target_include_directories(night_render_layers_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(night_render_layers_test PRIVATE nightframework)
    add_test(NAME night_render_layers COMMAND night_render_layers_test)

    add_executable(night_lua_runtime_test tests/lua_runtime.c)
    target_include_directories(night_lua_runtime_test PRIVATE ${NIGHT_LUA_DIR})
    target_link_libraries(night_lua_runtime_test PRIVATE nightframework)
    add_test(NAME night_lua_runtime COMMAND night_lua_runtime_test)

    add_executable(night_obj_model_test tests/obj_model.c)
    target_include_directories(night_obj_model_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(night_obj_model_test PRIVATE nightframework)
    add_test(NAME night_obj_model COMMAND night_obj_model_test)

    add_executable(night_input_state_test tests/input_state.c)
    target_include_directories(night_input_state_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(night_input_state_test PRIVATE nightframework)
    add_test(NAME night_input_state COMMAND night_input_state_test)

endif()
