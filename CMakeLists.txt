cmake_minimum_required(VERSION 3.20)
project(EmuAtariVBXE VERSION 0.8.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)
include(FetchContent)

option(BUILD_TESTING "Build unit tests" ON)
option(ENABLE_DEBUG_UI "Enable Dear ImGui live 6502 + VBXE debugger overlay (F12)" ON)
option(FETCH_SDL2 "Force building static SDL2 via FetchContent" OFF)
set(IMGUI_SOURCE_DIR "" CACHE PATH "Optional pre-downloaded Dear ImGui source directory")

# Headless Atari XL/XE + VBXE core library (zero SDL/ImGui dependency)
add_library(emu_core STATIC
    src/core/cpu/mos6502.cpp
    src/core/bus/memory_bus.cpp
    src/core/pia/pia.cpp
    src/core/pokey/pokey.cpp
    src/core/gtia/gtia.cpp
    src/core/antic/antic.cpp
    src/core/vbxe/vbxe.cpp
    src/core/audio/covox.cpp
    src/core/rtc/rtime8.cpp
    src/core/media/media.cpp
    src/core/media/cartridge.cpp
    src/core/media/wav_writer.cpp
    src/core/sio/sio_bus.cpp
    src/core/state/save_state.cpp
    src/core/debug/disasm6502.cpp
    src/core/debug/vbxe_inspector.cpp
    src/core/system/config_ini.cpp
    src/core/system/atari_system.cpp
)

target_include_directories(emu_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if (WIN32)
    target_compile_definitions(emu_core PUBLIC _CRT_SECURE_NO_WARNINGS NOMINMAX)
endif()

if (MSVC)
    target_compile_options(emu_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(emu_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# SDL2 discovery (uses system SDL2 on Linux/macOS, falls back to static FetchContent SDL2 on Windows)
set(EMU_SDL2_TARGET "")
if (NOT FETCH_SDL2)
    find_package(SDL2 QUIET)
    if (TARGET SDL2::SDL2)
        set(EMU_SDL2_TARGET SDL2::SDL2)
    elseif (TARGET SDL2::SDL2-static)
        set(EMU_SDL2_TARGET SDL2::SDL2-static)
    endif()
endif()

if (NOT EMU_SDL2_TARGET)
    message(STATUS "Fetching SDL2 2.30.10 via FetchContent (static build)")
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_UNINSTALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        SDL2
        URL https://github.com/libsdl-org/SDL/releases/download/release-2.30.10/SDL2-2.30.10.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(SDL2)
    set(EMU_SDL2_TARGET SDL2::SDL2-static)
endif()

# Desktop SDL2 application
set(APP_SOURCES
    src/app/main.cpp
    src/app/debug_ui.cpp
)
if (WIN32)
    list(APPEND APP_SOURCES packaging/emu-atari-vbxe.rc)
endif()

add_executable(emu_atari_vbxe ${APP_SOURCES})
target_link_libraries(emu_atari_vbxe PRIVATE emu_core ${EMU_SDL2_TARGET})

if (WIN32)
    target_compile_definitions(emu_atari_vbxe PRIVATE SDL_MAIN_HANDLED)
    if (MINGW)
        target_link_options(emu_atari_vbxe PRIVATE -static)
    endif()
endif()

if (ENABLE_DEBUG_UI)
    if (IMGUI_SOURCE_DIR AND EXISTS "${IMGUI_SOURCE_DIR}/imgui.cpp")
        set(imgui_SOURCE_DIR "${IMGUI_SOURCE_DIR}")
    else()
        FetchContent_Declare(
            imgui
            URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.5.tar.gz
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
        FetchContent_MakeAvailable(imgui)
    endif()

    add_library(imgui_sdl2 STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer2.cpp
    )
    target_include_directories(imgui_sdl2 PUBLIC
        ${imgui_SOURCE_DIR}
        ${imgui_SOURCE_DIR}/backends
    )
    target_link_libraries(imgui_sdl2 PUBLIC ${EMU_SDL2_TARGET})
    if (WIN32)
        target_compile_definitions(imgui_sdl2 PUBLIC SDL_MAIN_HANDLED _CRT_SECURE_NO_WARNINGS)
    endif()

    target_compile_definitions(emu_atari_vbxe PRIVATE ENABLE_DEBUG_UI)
    target_link_libraries(emu_atari_vbxe PRIVATE imgui_sdl2)
endif()

if (MSVC)
    target_compile_options(emu_atari_vbxe PRIVATE /W4 /utf-8)
else()
    target_compile_options(emu_atari_vbxe PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Unit & hardware verification test suite
if (BUILD_TESTING)
    enable_testing()
    find_package(GTest QUIET)
    if (NOT GTest_FOUND)
        message(STATUS "Fetching GoogleTest v1.14.0 via FetchContent")
        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(
            googletest
            URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.tar.gz
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
        FetchContent_MakeAvailable(googletest)
    endif()

    add_executable(emu_tests
        tests/test_cpu.cpp
        tests/test_atari.cpp
        tests/test_vbxe.cpp
    )
    target_link_libraries(emu_tests PRIVATE emu_core GTest::gtest_main)
    target_compile_definitions(emu_tests PRIVATE
        EMU_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data"
    )
    if (MSVC)
        target_compile_options(emu_tests PRIVATE /W4 /utf-8)
    else()
        target_compile_options(emu_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    include(GoogleTest)
    gtest_discover_tests(emu_tests)
endif()

# ==================== Install & Packaging (Debian .deb / Windows .zip) ====================
set(CPACK_PACKAGE_NAME "emu-atari-vbxe")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VENDOR "EmuAtariVBXE")
set(CPACK_PACKAGE_CONTACT "tarze07 <tarze07@users.noreply.github.com>")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/tarze07/EmuAtariVBXE")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Atari XL/XE + VBXE (FX 1.24 / FX 1.26) Emulator")
set(CPACK_PACKAGE_DESCRIPTION
"Native C++20/SDL2 emulator of the Atari XL/XE 8-bit computer with full
VideoBoard XE (VBXE FX 1.24 / FX 1.26) hardware support: 512 KB VRAM,
MEMAC A/B, RAMBO A-core, 4x256 21-bit palettes, XDL (Text 80-col, LR,
SR, HR), Attribute Map, GTIA priority/collision mixer, 21-byte BCB
Blitter, Stereo POKEY, .XEX/.ATR/.CAR/.ROM loaders, cycle-exact save
states (.avxs), WAV recording, and a live Dear ImGui debugger (F12).")

if (WIN32)
    install(TARGETS emu_atari_vbxe RUNTIME DESTINATION .)
    install(FILES packaging/Run_Debug.bat README.md DESTINATION .)
    set(CPACK_GENERATOR "ZIP")
    set(CPACK_SYSTEM_NAME "win64")
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
else()
    install(TARGETS emu_atari_vbxe RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES packaging/emu-atari-vbxe.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
    )
    install(FILES packaging/emu-atari-vbxe.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
    )
    install(FILES README.md
        DESTINATION ${CMAKE_INSTALL_DOCDIR}
    )

    set(CPACK_GENERATOR "DEB")
    set(CPACK_DEBIAN_PACKAGE_NAME "emu-atari-vbxe")
    set(CPACK_DEBIAN_PACKAGE_SECTION "otherosfs")
    set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
    set(CPACK_DEBIAN_FILE_NAME "DEB-DEFAULT")
    set(CPACK_STRIP_FILES ON)

    if (NOT CPACK_DEBIAN_PACKAGE_ARCHITECTURE)
        if (CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
            set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "arm64")
        elseif (CMAKE_SYSTEM_PROCESSOR MATCHES "^arm")
            set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "armhf")
        elseif (CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
            set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
        endif()
    endif()

    if (CMAKE_CROSSCOMPILING)
        set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS OFF)
        set(CPACK_DEBIAN_PACKAGE_DEPENDS "libsdl2-2.0-0 (>= 2.0.14), libc6 (>= 2.36), libstdc++6 (>= 12), libgcc-s1 (>= 3.0)")
    else()
        set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    endif()
endif()

include(CPack)
