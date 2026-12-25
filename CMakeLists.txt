cmake_minimum_required(VERSION 3.25)
project(vexxed VERSION 0.1.0 LANGUAGES C CXX)

if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/extern/aurora/CMakeLists.txt")
  message(FATAL_ERROR "Aurora is missing. Run: git submodule update --init --recursive")
endif ()

# Aurora: GameCube SDK replacement (graphics, window, input, disc, saves)
set(AURORA_ENABLE_TESTS OFF CACHE BOOL "Enable tests" FORCE)
add_subdirectory(extern/aurora EXCLUDE_FROM_ALL)

# Aurora's core uses these two parts but does not declare it, so programs that use only
# the core or the disc code would not link
target_link_libraries(aurora_core INTERFACE aurora_gx aurora_vi)

function(vexxed_target name)
  target_compile_features(${name} PRIVATE cxx_std_20)
  set_target_properties(${name} PROPERTIES CXX_EXTENSIONS OFF)
  target_include_directories(${name} PUBLIC src)
  if (MSVC)
    target_compile_options(${name} PRIVATE /W4)
  else ()
    target_compile_options(${name} PRIVATE -Wall -Wextra)
  endif ()
endfunction()

# Reading the game's files
add_library(vexxed_archive STATIC
  src/animation/pose.cpp src/collision/solid_model.cpp src/collision/solid_world.cpp
  src/files/animation.cpp src/files/character.cpp src/files/collision.cpp src/files/compiled_text.cpp src/files/film.cpp src/files/font.cpp src/files/game_files.cpp src/files/game_text.cpp src/files/level.cpp src/files/materials.cpp src/files/model.cpp src/files/part_file.cpp
  src/files/texture.cpp src/files/tree_archive.cpp
  src/player/play.cpp src/player/vexx.cpp src/player/vexx_animator.cpp src/player/vexx_settings.cpp
  src/video/flying_camera.cpp src/video/follow_camera.cpp)
vexxed_target(vexxed_archive)
add_library(vexxed_disc STATIC src/files/game_disc.cpp)
vexxed_target(vexxed_disc)
target_link_libraries(vexxed_disc PUBLIC vexxed_archive PRIVATE aurora::dvd)

# The game
add_executable(vexxed src/main.cpp src/input/camera_input.cpp src/video/camera.cpp src/video/character.cpp src/video/material.cpp src/video/model.cpp
  src/video/picture.cpp src/video/screenshot.cpp src/video/text.cpp)
vexxed_target(vexxed)
target_compile_definitions(vexxed PRIVATE VEXXED_VERSION="${PROJECT_VERSION}")
target_link_libraries(vexxed PRIVATE vexxed_disc aurora::core aurora::gx aurora::main aurora::mtx aurora::pad aurora::vi)

# Lists, checks and extracts the files of a disc image
add_executable(vexxed-files src/tools/files_main.cpp)
vexxed_target(vexxed-files)
target_link_libraries(vexxed-files PRIVATE vexxed_disc)

enable_testing()
foreach (test tree_archive texture film font game_text model character animation level flying_camera collision movement)
  add_executable(${test}_test tests/${test}_test.cpp)
  vexxed_target(${test}_test)
  target_link_libraries(${test}_test PRIVATE vexxed_archive)
  add_test(NAME ${test} COMMAND ${test}_test)
endforeach ()

# Windows: put Aurora's DLLs next to the programs
if (WIN32)
  foreach (program vexxed vexxed-files)
    add_custom_command(TARGET ${program} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:${program}> $<TARGET_FILE_DIR:${program}>
      COMMAND_EXPAND_LISTS)
  endforeach ()
endif ()
