cmake_minimum_required(VERSION 3.20)
project(NightFramework VERSION 0.1.0 LANGUAGES C CXX)

option(NIGHT_BUILD_EXAMPLES "Build the C and C++ examples" ON)
include(CTest)

add_library(nightframework STATIC
    src/audio/night_audio.c
    src/core/night_assets.c
    src/core/night_core.c
    src/layers/layer_app.c
    src/layers/layer_systemui.c
    src/layers/layer_ui.c
    src/layers/layer_window.c
    src/render/night_backend_cpu.c
    src/render/night_backend_unavailable.c
    src/render/night_render.c
    src/render/night_sprite.c
)

target_include_directories(nightframework
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_features(nightframework PUBLIC c_std_99)
target_compile_definitions(nightframework PUBLIC NIGHT_STATIC)

if(WIN32)
    target_sources(nightframework PRIVATE
        src/core/night_window_win32.c
        src/render/night_backend_dx11.c
    )
    target_link_libraries(nightframework PUBLIC d3d11 d3dcompiler dxgi dxguid gdi32 ole32 user32 uuid windowscodecs xinput9_1_0)
    if(MSVC)
        target_sources(nightframework PRIVATE src/audio/night_audio_winrt.cpp)
        target_compile_features(nightframework PRIVATE cxx_std_17)
        target_link_libraries(nightframework PUBLIC windowsapp)
    endif()
elseif(APPLE)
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
elseif(UNIX AND NOT APPLE AND NOT EMSCRIPTEN AND NOT ANDROID)
    target_sources(nightframework PRIVATE src/core/night_window_linux.c)
    target_link_libraries(nightframework PUBLIC m)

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

if(NIGHT_BUILD_EXAMPLES)
    add_executable(night_example_c examples/c/main.c)
    target_link_libraries(night_example_c PRIVATE nightframework)

    add_executable(night_example_cpp examples/cpp/main.cpp)
    target_compile_features(night_example_cpp PRIVATE cxx_std_11)
    target_link_libraries(night_example_cpp PRIVATE nightframework)

    if(WIN32)
        foreach(example_target night_example_c night_example_cpp)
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
                    "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders/pbr_vs.hlsl"
                    "$<TARGET_FILE_DIR:${example_target}>/runtime/shaders/pbr_vs.hlsl"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders/pbr_ps.hlsl"
                    "$<TARGET_FILE_DIR:${example_target}>/runtime/shaders/pbr_ps.hlsl"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_CURRENT_SOURCE_DIR}/src/render/shaders/pbr_shadow_vs.hlsl"
                    "$<TARGET_FILE_DIR:${example_target}>/runtime/shaders/pbr_shadow_vs.hlsl"
            )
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
    add_test(NAME night_assets_runtime COMMAND night_assets_runtime_test
        "${CMAKE_CURRENT_BINARY_DIR}/night_assets_runtime_test.pak")

    add_executable(night_window_style_test tests/window_style.c)
    target_include_directories(night_window_style_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(night_window_style_test PRIVATE nightframework)
    add_test(NAME night_window_style COMMAND night_window_style_test)

    add_executable(night_render_layers_test tests/render_layers.c)
    target_include_directories(night_render_layers_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(night_render_layers_test PRIVATE nightframework)
    add_test(NAME night_render_layers COMMAND night_render_layers_test)

    add_executable(night_input_state_test tests/input_state.c)
    target_include_directories(night_input_state_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(night_input_state_test PRIVATE nightframework)
    add_test(NAME night_input_state COMMAND night_input_state_test)
endif()
