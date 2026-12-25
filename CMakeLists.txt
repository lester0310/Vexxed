cmake_minimum_required(VERSION 3.25)
project(vexxed VERSION 0.1.0 LANGUAGES C CXX)

if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/extern/aurora/CMakeLists.txt")
  message(FATAL_ERROR "Aurora is missing. Run: git submodule update --init --recursive")
endif ()

# Aurora: GameCube SDK replacement (graphics, window, input, disc, saves)
set(AURORA_ENABLE_TESTS OFF CACHE BOOL "Enable tests" FORCE)
add_subdirectory(extern/aurora EXCLUDE_FROM_ALL)

add_executable(vexxed src/main.cpp)
target_compile_features(vexxed PRIVATE cxx_std_20)
set_target_properties(vexxed PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(vexxed PRIVATE VEXXED_VERSION="${PROJECT_VERSION}")
target_link_libraries(vexxed PRIVATE aurora::core aurora::gx aurora::main aurora::vi)
if (MSVC)
  target_compile_options(vexxed PRIVATE /W4)
else ()
  target_compile_options(vexxed PRIVATE -Wall -Wextra)
endif ()

# Windows: put Aurora's DLLs next to the program
if (WIN32)
  add_custom_command(TARGET vexxed POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:vexxed> $<TARGET_FILE_DIR:vexxed>
    COMMAND_EXPAND_LISTS)
endif ()
