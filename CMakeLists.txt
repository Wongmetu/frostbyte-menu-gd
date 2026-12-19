cmake_minimum_required(VERSION 3.21)

set(CMAKE_CXX_STANDARD 20)

set(CMAKE_CXX_STANDARD_REQUIRED ON)

project(FrostbyteMenu VERSION 1.0.0)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)

# The ImGui-for-GD backend is a patched copy kept in lib/imgui-cocos (it adds
# a UI scale, so the menu can be drawn bigger on phones).
list(APPEND SOURCES
    lib/imgui-cocos/src/backend.cpp
    lib/imgui-cocos/src/hooks.cpp
)

add_library(${PROJECT_NAME} SHARED ${SOURCES})

if (NOT DEFINED ENV{GEODE_SDK})

message(FATAL_ERROR "Define GEODE_SDK in your environment.")

endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

setup_geode_mod(${PROJECT_NAME})

# Lite build for slower PCs: no background blur, and no hacks that add work
# every frame. Build it in its own folder:
# cmake -S . -B build-lite -DFROSTBYTE_LITE=ON -DGEODE_DONT_INSTALL_MODS=ON
option(FROSTBYTE_LITE "Build the Lite version" OFF)

if (FROSTBYTE_LITE)
    target_compile_definitions(${PROJECT_NAME} PRIVATE FROSTBYTE_LITE)
endif()

# ImGui, drawn on top of GD (menu sits above everything, so no early hook).
CPMAddPackage("gh:ocornut/imgui#v1.92.4")

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/lib/imgui-cocos/include
    ${imgui_SOURCE_DIR}
)

target_sources(${PROJECT_NAME} PRIVATE
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
)
