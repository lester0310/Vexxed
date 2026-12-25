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
add_library(vexxed_archive STATIC src/files/texture.cpp src/files/tree_archive.cpp)
vexxed_target(vexxed_archive)
add_library(vexxed_disc STATIC src/files/game_disc.cpp)
vexxed_target(vexxed_disc)
target_link_libraries(vexxed_disc PUBLIC vexxed_archive PRIVATE aurora::dvd)

# The game
add_executable(vexxed src/main.cpp src/video/picture.cpp src/video/screenshot.cpp)
vexxed_target(vexxed)
target_compile_definitions(vexxed PRIVATE VEXXED_VERSION="${PROJECT_VERSION}")
target_link_libraries(vexxed PRIVATE vexxed_disc aurora::core aurora::gx aurora::main aurora::vi)

# Lists, checks and extracts the files of a disc image
add_executable(vexxed-files src/tools/files_main.cpp)
vexxed_target(vexxed-files)
target_link_libraries(vexxed-files PRIVATE vexxed_disc)

enable_testing()
add_executable(tree_archive_test tests/tree_archive_test.cpp)
vexxed_target(tree_archive_test)
target_link_libraries(tree_archive_test PRIVATE vexxed_archive)
add_test(NAME tree_archive COMMAND tree_archive_test)
add_executable(texture_test tests/texture_test.cpp)
vexxed_target(texture_test)
target_link_libraries(texture_test PRIVATE vexxed_archive)
add_test(NAME texture COMMAND texture_test)

# Windows: put Aurora's DLLs next to the programs
if (WIN32)
  foreach (program vexxed vexxed-files)
    add_custom_command(TARGET ${program} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:${program}> $<TARGET_FILE_DIR:${program}>
      COMMAND_EXPAND_LISTS)
  endforeach ()
endif ()
