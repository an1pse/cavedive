cmake_minimum_required(VERSION 3.16)
project(cavedive C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

# SDL is linked into the program, so that the app runs without an SDL library beside it.
set(SDL_SHARED OFF CACHE BOOL "Build SDL as a shared library" FORCE)
set(SDL_STATIC ON CACHE BOOL "Build SDL as a static library" FORCE)
add_subdirectory(vendored/SDL EXCLUDE_FROM_ALL)

add_library(glad STATIC include/glad/src/gl.c)
target_include_directories(glad SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include/glad/include")

# GL-free sources shared by the game and the headless probes.
set(CAVEDIVE_CORE
    src/mem.c
    src/world.c
    src/gen.c
    src/light.c
    src/game.c
    src/dig.c
    src/ladder.c
    src/beacon.c
    src/flood.c
    src/specter.c
    src/specter_shape.c
    src/combat.c
    src/model.c
    src/compass.c
    src/menu.c
    src/settings.c
    src/mixer.c
    src/sound_files.c
    src/sound_events.c
    src/viewmodel.c
    src/save.c
    src/vx_meshing.c
    src/player.c
    src/camera.c)

file(GLOB CAVEDIVE_SOUNDS CONFIGURE_DEPENDS assets/sounds/*.wav)

add_executable(cavedive WIN32 MACOSX_BUNDLE
    src/main.c
    src/app.c
    src/session.c
    src/input.c
    src/capture.c
    src/shaders.c
    src/windowing.c
    src/audio.c
    ${CAVEDIVE_CORE}
    src/edit.c
    src/vx_render.c
    src/atlas.c
    src/light_gl.c
    src/model_gl.c
    src/specter_gl.c
    src/blade_gl.c
    src/post.c
    src/ui.c
    src/hud.c
    src/screen.c
    assets/atlas.png
    assets/sev_blade.png
    ${CAVEDIVE_SOUNDS})
set_source_files_properties(assets/atlas.png assets/sev_blade.png PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
set_source_files_properties(${CAVEDIVE_SOUNDS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/sounds)
target_include_directories(cavedive SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include/")
target_compile_options(cavedive PRIVATE -Wall -Wextra -Wno-missing-braces)
target_link_libraries(cavedive PRIVATE glad SDL3::SDL3)
if(NOT APPLE)
    # No bundle: the pictures sit beside the program.
    add_custom_command(TARGET cavedive POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/atlas.png" "${CMAKE_CURRENT_SOURCE_DIR}/assets/sev_blade.png"
        "$<TARGET_FILE_DIR:cavedive>")
    add_custom_command(TARGET cavedive POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/sounds" "$<TARGET_FILE_DIR:cavedive>/sounds")
endif()

enable_testing()

# cavedive_probe(<name>) builds probes/probe_<name>.c as probe_<name> and registers it with CTest.
# Probes link no SDL or glad: probes/stubs.c supplies the input calls.
function(cavedive_probe name)
    add_executable(probe_${name} probes/probe_${name}.c probes/stubs.c ${CAVEDIVE_CORE})
    target_include_directories(probe_${name} PRIVATE src probes)
    target_include_directories(probe_${name} SYSTEM PRIVATE
        include
        include/glad/include
        vendored/SDL/include)
    target_compile_options(probe_${name} PRIVATE -Wall -Wextra -Wno-missing-braces)
    target_link_libraries(probe_${name} PRIVATE m)
    add_test(NAME ${name} COMMAND probe_${name})
endfunction()

cavedive_probe(blocks)
cavedive_probe(gen)
cavedive_probe(mesh)
cavedive_probe(light)
cavedive_probe(game)
cavedive_probe(dig)
cavedive_probe(ladder)
cavedive_probe(beacon)
cavedive_probe(flood)
cavedive_probe(specter)
cavedive_probe(specter_shape)
cavedive_probe(combat)
cavedive_probe(player)
cavedive_probe(compass)
cavedive_probe(menu)
cavedive_probe(settings)
cavedive_probe(viewmodel)
cavedive_probe(model)
target_compile_definitions(probe_model PRIVATE ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/assets")
cavedive_probe(mixer)
cavedive_probe(sound_events)
if(NOT WIN32) # they use POSIX calls to make writing and allocating fail
    cavedive_probe(mem)
    cavedive_probe(save)
    target_compile_definitions(probe_save PRIVATE FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/probes/fixtures")
endif()
