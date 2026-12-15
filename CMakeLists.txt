cmake_minimum_required(VERSION 3.16)
project(cavedive C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIGURATION>")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIGURATION>")

add_subdirectory(vendored/SDL EXCLUDE_FROM_ALL)

add_library(glad STATIC include/glad/src/gl.c)
target_include_directories(glad SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include/glad/include")

add_executable(cavedive WIN32 MACOSX_BUNDLE
    src/main.c
    src/camera.c
    src/shaders.c
    src/windowing.c
    src/world.c
    src/vx_meshing.c
    src/edit.c
    src/vx_render.c)
target_include_directories(cavedive SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include/")
target_compile_options(cavedive PRIVATE -Wall -Wextra -Wno-missing-braces)
target_link_libraries(cavedive PRIVATE glad SDL3::SDL3)
