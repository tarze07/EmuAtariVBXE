cmake_minimum_required(VERSION 3.20)
project(EmuAtariVBXE VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_TESTING "Build unit tests" ON)
option(ENABLE_DEBUG_UI "Enable Dear ImGui live 6502 + VBXE debugger overlay (F12)" ON)

# Headless Atari XL/XE + VBXE core library (zero SDL/ImGui dependency)
add_library(emu_core STATIC
    src/core/cpu/mos6502.cpp
    src/core/bus/memory_bus.cpp
    src/core/pia/pia.cpp
    src/core/pokey/pokey.cpp
    src/core/gtia/gtia.cpp
    src/core/antic/antic.cpp
    src/core/vbxe/vbxe.cpp
    src/core/media/media.cpp
    src/core/media/cartridge.cpp
    src/core/media/wav_writer.cpp
    src/core/state/save_state.cpp
    src/core/debug/disasm6502.cpp
    src/core/debug/vbxe_inspector.cpp
    src/core/system/atari_system.cpp
)

target_include_directories(emu_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if (MSVC)
    target_compile_options(emu_core PRIVATE /W4)
else()
    target_compile_options(emu_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Desktop SDL2 application
find_package(SDL2 REQUIRED)

add_executable(emu_atari_vbxe
    src/app/main.cpp
    src/app/debug_ui.cpp
)
target_link_libraries(emu_atari_vbxe PRIVATE emu_core SDL2::SDL2)

if (ENABLE_DEBUG_UI)
    include(FetchContent)
    FetchContent_Declare(
        imgui
        URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.5.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(imgui)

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
    target_link_libraries(imgui_sdl2 PUBLIC SDL2::SDL2)

    target_compile_definitions(emu_atari_vbxe PRIVATE ENABLE_DEBUG_UI)
    target_link_libraries(emu_atari_vbxe PRIVATE imgui_sdl2)
endif()

if (MSVC)
    target_compile_options(emu_atari_vbxe PRIVATE /W4)
else()
    target_compile_options(emu_atari_vbxe PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Unit & hardware verification test suite
if (BUILD_TESTING)
    enable_testing()
    find_package(GTest REQUIRED)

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
        target_compile_options(emu_tests PRIVATE /W4)
    else()
        target_compile_options(emu_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    include(GoogleTest)
    gtest_discover_tests(emu_tests)
endif()
