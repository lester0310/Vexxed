cmake_minimum_required(VERSION 3.25)
project(vexxed VERSION 0.1.1 LANGUAGES C CXX)

set(VEXXED_AURORA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/aurora" CACHE PATH "Folder of Aurora")
if (NOT EXISTS "${VEXXED_AURORA_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "Aurora is missing. Run: git submodule update --init --recursive")
endif ()

# Android: android/app/build.gradle runs this file. The app is libvexxed.so, which SDL's Java code loads.
if (ANDROID)
  set(AURORA_SDL3_PROVIDER vendor CACHE STRING "" FORCE) # its Java sources must match
  set(AURORA_SDL3_LINKAGE static CACHE STRING "" FORCE) # Aurora uses functions that a libSDL3.so hides
  set(AURORA_NOD_LINKAGE static CACHE STRING "" FORCE)
  set(CMAKE_DISABLE_FIND_PACKAGE_PkgConfig ON) # it finds the libraries of this computer, such as SQLite, and not those for Android
endif ()

# Aurora: GameCube SDK replacement (graphics, window, input, disc, saves)
set(AURORA_ENABLE_TESTS OFF CACHE BOOL "Enable tests" FORCE)
add_subdirectory("${VEXXED_AURORA_DIR}" extern/aurora EXCLUDE_FROM_ALL)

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

# Reading the game's files (uses nothing from the layers above)
add_library(vexxed_files STATIC
  src/files/animation.cpp src/files/bit_curve.cpp src/files/character.cpp src/files/collision.cpp src/files/compiled_text.cpp src/files/corrections_french.cpp src/files/corrections_german.cpp src/files/corrections_italian.cpp src/files/corrections_spanish.cpp src/files/custom_worlds.cpp src/files/disc_folders.cpp src/files/expression.cpp src/files/expression_names.cpp src/files/film.cpp src/files/font.cpp src/files/game_files.cpp src/files/game_text.cpp src/files/level.cpp src/files/level_changes.cpp src/files/level_music.cpp src/files/links.cpp src/files/materials.cpp src/files/model.cpp src/files/model_cut.cpp src/files/mods.cpp src/files/other_consoles.cpp src/files/other_consoles_ps2.cpp src/files/other_consoles_text.cpp src/files/other_consoles_xbox.cpp src/files/other_sounds.cpp src/files/part_file.cpp src/files/particles.cpp src/files/paths.cpp src/files/performance.cpp
  src/files/saved_values.cpp src/files/sound.cpp src/files/text_corrections.cpp src/files/text_document.cpp src/files/texture.cpp src/files/trails.cpp src/files/tree_archive.cpp src/files/way_points.cpp)
vexxed_target(vexxed_files)
target_link_libraries(vexxed_files PUBLIC nlohmann_json::nlohmann_json)

# The game's rules and subsystems
add_library(vexxed_archive STATIC
  src/animation/face.cpp src/animation/pose.cpp src/animation/transitions.cpp src/audio/level_sounds.cpp src/audio/mixer.cpp src/audio/sound_player.cpp src/audio/sound_queue.cpp src/collision/solid_model.cpp src/collision/solid_world.cpp src/collision/water.cpp
  src/creatures/creature.cpp src/creatures/creature_settings.cpp src/creatures/creatures.cpp src/creatures/creature_kinds.cpp src/creatures/creature_brutes.cpp src/creatures/creature_ghosts.cpp src/creatures/creature_holders.cpp src/creatures/creature_diggers.cpp src/creatures/creature_bugs.cpp src/creatures/creature_swimmers.cpp src/creatures/creature_dog.cpp src/creatures/creature_route.cpp src/creatures/creature_sumo.cpp src/creatures/creature_first_sumo.cpp src/creatures/creature_mummy.cpp src/creatures/creature_yabu.cpp src/creatures/creature_monster.cpp src/creatures/creature_last_yabu.cpp src/creatures/creature_prototypes.cpp
  src/creatures/flying_things.cpp
  src/game/machine_rods.cpp src/game/blow_targets.cpp src/game/camera_shots.cpp src/game/generators.cpp src/game/heart_choice.cpp src/game/hub.cpp src/game/darbys_messages.cpp src/game/level_actors.cpp src/game/level_effects.cpp src/game/level_fog.cpp src/game/glow_lights.cpp src/game/level_stack.cpp src/game/water_warp.cpp src/game/water_surface.cpp src/game/level_bounces.cpp src/game/key_lock.cpp src/game/kicked_balls.cpp src/game/carried_things.cpp src/game/level_harms.cpp src/game/level_lights.cpp src/game/level_links.cpp src/game/level_machines.cpp src/game/level_vexx_links.cpp src/game/level_platforms.cpp src/game/platform.cpp src/game/tilting.cpp src/game/screen_shake.cpp src/game/level_menus.cpp src/game/link_runner.cpp src/game/machine_formula.cpp src/game/path_follower.cpp src/game/pickups.cpp src/game/portals.cpp src/game/rope_bridge.cpp src/game/region_push.cpp src/game/rumble.cpp src/game/screen_flash.cpp src/game/shadows.cpp src/game/sky.cpp src/game/mini_game.cpp src/game/ring_game.cpp src/game/tile_game.cpp src/game/spares.cpp src/game/spot_shadows.cpp src/input/input_script.cpp src/input/touch_controls.cpp src/menu/action_buttons.cpp src/menu/touch_texts.cpp src/menu/countdowns.cpp src/menu/disc_page.cpp src/menu/help_page.cpp src/menu/menu_taps.cpp src/menu/page_taps.cpp src/menu/port_entries.cpp src/menu/port_pages.cpp src/menu/settings.cpp src/menu/control_settings.cpp src/menu/made_words.cpp src/menu/sharp_words.cpp src/menu/graphics_entry.cpp src/menu/graphics_page.cpp src/menu/graphics_settings.cpp src/menu/graphics_words.cpp src/menu/hud_items.cpp src/menu/level_name.cpp src/menu/messages.cpp src/menu/saved_games.cpp src/menu/text_iterator.cpp src/menu/widgets.cpp
  src/movies/movie_ffmpeg.cpp src/movies/movie_file.cpp src/movies/movie_picture.cpp src/movies/movie_player.cpp
  src/particles/emitter_shape.cpp src/particles/formula.cpp src/particles/particle_library.cpp src/particles/particle_world.cpp src/particles/trail.cpp src/particles/lightning.cpp src/particles/hot_air.cpp
  src/player/play.cpp src/player/vexx.cpp src/player/vexx_climbing.cpp src/player/vexx_poles.cpp src/player/vexx_ledges.cpp src/player/vexx_sneaking.cpp src/player/vexx_carrying.cpp src/player/look_around.cpp src/player/vexx_attacks.cpp src/player/vexx_hints.cpp src/player/vexx_hurts.cpp src/player/vexx_powers.cpp src/player/claw_fire.cpp src/player/ground_blast.cpp src/player/vexx_swimming.cpp src/player/find_water.cpp src/player/vexx_modes.cpp src/player/poles.cpp src/player/wall_hands.cpp src/player/vexx_animator.cpp src/player/vexx_posture.cpp src/player/ledge_hands.cpp src/player/vexx_settings.cpp src/player/vexx_sounds.cpp
  src/video/camera_path.cpp src/video/flying_camera.cpp src/video/follow_camera.cpp src/video/frame_times.cpp src/video/material_steps.cpp src/video/view_area.cpp)
vexxed_target(vexxed_archive)
target_link_libraries(vexxed_archive PUBLIC vexxed_files)

# Parts of the original game's code, to compare the port with: docs/notes/game-code-trial.md
option(VEXXED_GAME_CODE "Run the original game's code where it is possible, for comparisons" OFF)
set(VEXXED_DECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/vexx-decompiled" CACHE PATH "Folder of Vexx Decompiled")
if (VEXXED_GAME_CODE)
  if (NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "VEXXED_GAME_CODE needs Clang")
  endif ()
  set(game_dir "${VEXXED_DECOMP_DIR}/src/game")
  set(fixed "")
  if (EXISTS "${game_dir}/collision_octree_parts.hpp" AND EXISTS "${game_dir}/CollisionOctree.cpp")
    file(STRINGS "${game_dir}/collision_octree_parts.hpp" fixed REGEX "KINDS_BYTE")
  endif ()
  if (NOT fixed)
    message(FATAL_ERROR "${VEXXED_DECOMP_DIR} is missing, or too old: without its fixes for 64-bit computers the game's code gives wrong results")
  endif ()
  add_library(vexxed_game_code STATIC
    ${game_dir}/Collision.cpp ${game_dir}/CollisionOctree.cpp ${game_dir}/Intersection.cpp
    src/game_code/stand_ins.cpp)
  target_include_directories(vexxed_game_code SYSTEM PUBLIC "${VEXXED_DECOMP_DIR}/src")
  set_target_properties(vexxed_game_code PROPERTIES CXX_STANDARD 98 CXX_EXTENSIONS ON)
  if (MSVC) # Clang that takes the options of Microsoft's compiler
    target_compile_options(vexxed_game_code PRIVATE /w /Gy /Gw /clang:-fno-strict-aliasing)
    # As below. But this linker asks for the missing names before it leaves the code out, so it has to accept them.
    # A name that is really needed still fails on Linux.
    target_link_options(vexxed_game_code INTERFACE /OPT:REF /INCREMENTAL:NO /FORCE:UNRESOLVED)
  else ()
    target_compile_options(vexxed_game_code PRIVATE -w -fno-exceptions -fno-strict-aliasing -ffunction-sections -fdata-sections)
    # The files also read models from the disc, with classes that are not part of this. Nothing calls that, so the linker leaves it out.
    target_link_options(vexxed_game_code INTERFACE $<IF:$<PLATFORM_ID:Darwin>,-Wl$<COMMA>-dead_strip,-Wl$<COMMA>--gc-sections>)
  endif ()
  target_sources(vexxed_archive PRIVATE src/game_code/hit_test.cpp)
  target_compile_definitions(vexxed_archive PUBLIC VEXXED_GAME_CODE)
  target_link_libraries(vexxed_archive PRIVATE vexxed_game_code)
endif ()

# The movies of the PlayStation 2 and Xbox are decoded with our own small build of FFmpeg (LGPL, see docs/notes/ffmpeg.md), if
# tools/build_ffmpeg.sh has made it. An FFmpeg of the computer is never taken: it can be under the GPL, and players would need it too.
if (ANDROID)
  set(ffmpeg_folder ffmpeg-android-${ANDROID_ABI}) # never the libraries of this computer
else ()
  set(ffmpeg_folder ffmpeg)
endif ()
set(VEXXED_FFMPEG_DIR ${CMAKE_SOURCE_DIR}/build/${ffmpeg_folder} CACHE PATH "Where tools/build_ffmpeg.sh put FFmpeg")
option(VEXXED_REQUIRE_FFMPEG "Fail configuration if Xbox and PlayStation 2 movies would be omitted" OFF)
set(ffmpeg_libraries)
foreach (part avformat avcodec swresample swscale avutil) # each needs those after it
  set(ffmpeg_library "${VEXXED_FFMPEG_DIR}/lib/${CMAKE_STATIC_LIBRARY_PREFIX}${part}${CMAKE_STATIC_LIBRARY_SUFFIX}")
  if (EXISTS "${ffmpeg_library}")
    list(APPEND ffmpeg_libraries "${ffmpeg_library}")
  endif ()
endforeach ()
list(LENGTH ffmpeg_libraries ffmpeg_count)
if (ffmpeg_count EQUAL 5)
  target_include_directories(vexxed_archive SYSTEM PRIVATE ${VEXXED_FFMPEG_DIR}/include)
  target_compile_definitions(vexxed_archive PRIVATE VEXXED_FFMPEG)
  target_link_libraries(vexxed_archive PRIVATE ${ffmpeg_libraries})
  if (WIN32)
    target_link_libraries(vexxed_archive PRIVATE bcrypt)
  elseif (NOT APPLE)
    find_package(Threads REQUIRED)
    target_link_libraries(vexxed_archive PRIVATE Threads::Threads m)
  endif ()
elseif (VEXXED_REQUIRE_FFMPEG)
  message(FATAL_ERROR "Missing FFmpeg libraries in ${VEXXED_FFMPEG_DIR}/lib. Run tools/build_ffmpeg.sh before packaging.")
else ()
  message(STATUS "The movies of the PlayStation 2 and Xbox are left out; tools/build_ffmpeg.sh builds what they need")
endif ()

add_library(vexxed_disc STATIC src/files/game_disc.cpp src/movies/movies.cpp)
vexxed_target(vexxed_disc)
target_link_libraries(vexxed_disc PUBLIC vexxed_archive PRIVATE aurora::dvd)

# Models (.glb) and pictures (.png, .jpg) that players make, and the mods with them
add_library(vexxed_mods STATIC src/mods/glb_files.cpp src/mods/glb_loader.cpp src/mods/glb_materials.cpp src/mods/glb_parse.cpp src/mods/glb_skeleton.cpp src/mods/load_model.cpp src/mods/mod_import.cpp src/mods/mod_library.cpp src/mods/picture_file.cpp src/mods/zip_file.cpp
  src/menu/mods_page.cpp src/menu/worlds_page.cpp)
vexxed_target(vexxed_mods)
target_link_libraries(vexxed_mods PUBLIC vexxed_archive nlohmann_json::nlohmann_json PRIVATE PNG::PNG ZLIB::ZLIB ${AURORA_SDL3_TARGET})

# First-run setup uses the same nod and SDL libraries as the disc reader.
add_library(vexxed_installer STATIC src/installer/data_folder.cpp src/installer/installer.cpp src/installer/replace.cpp)
vexxed_target(vexxed_installer)
target_link_libraries(vexxed_installer PRIVATE vexxed_disc vexxed_files aurora::dvd)
if (WIN32)
  target_link_libraries(vexxed_installer PRIVATE bcrypt)
elseif (NOT APPLE AND NOT ANDROID)
  find_package(OpenSSL REQUIRED COMPONENTS Crypto)
  target_link_libraries(vexxed_installer PRIVATE OpenSSL::Crypto)
endif ()

# The icon of the running game. The other icons of the Dock have round corners and a margin; those of Windows and Linux are squircles without a margin (tools/make_icons.swift).
if (APPLE)
  set(app_icon "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/vexxed-macos.png")
else ()
  set(app_icon "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/vexxed-256.png")
endif ()
set(setup_art "${CMAKE_CURRENT_BINARY_DIR}/installer_art.cpp")
add_custom_command(OUTPUT "${setup_art}"
  COMMAND "${CMAKE_COMMAND}" "-Doutput=${setup_art}" -P "${CMAKE_CURRENT_SOURCE_DIR}/src/installer/embed.cmake"
  DEPENDS src/installer/embed.cmake src/installer/gate.png src/installer/controls.png VERBATIM)
set(icon_art "${CMAKE_CURRENT_BINARY_DIR}/icon_art.cpp")
add_custom_command(OUTPUT "${icon_art}"
  COMMAND "${CMAKE_COMMAND}" "-Doutput=${icon_art}" "-Dicon=${app_icon}" -P "${CMAKE_CURRENT_SOURCE_DIR}/src/installer/embed.cmake"
  DEPENDS src/installer/embed.cmake "${app_icon}" VERBATIM)

# Scene layer: running one level and rendering it
add_library(vexxed_scene STATIC
  src/scene/assets.cpp src/scene/characters.cpp src/scene/creature_behavior.cpp src/scene/creature_looks.cpp src/scene/creature_things_part.cpp src/scene/draw_scene.cpp src/scene/glow_part.cpp src/scene/level_loader.cpp src/scene/reactions_part.cpp src/scene/shadow_effects.cpp src/scene/sky_part.cpp src/scene/small_game_part.cpp src/scene/stage_part.cpp src/scene/vexx_effects.cpp src/scene/vexx_looks.cpp src/scene/vexx_part.cpp src/scene/water_part.cpp
  src/audio/sound_output.cpp src/input/camera_input.cpp src/menu/graphics_screen.cpp src/menu/hud.cpp src/menu/loading_screen.cpp src/menu/menu_screen.cpp src/menu/menus.cpp src/menu/stage.cpp src/menu/update_notice.cpp src/movies/movie_screen.cpp src/video/app_icon.cpp src/video/camera.cpp src/video/character.cpp src/video/creature_things.cpp src/video/draw_budget.cpp src/video/fog.cpp src/video/lights.cpp src/video/lava_glow.cpp src/video/level_reactions.cpp src/video/material.cpp src/video/model.cpp src/video/shadow.cpp src/video/shine.cpp
  src/video/particle_effects.cpp src/video/picture.cpp src/video/picture_effects.cpp src/video/hit_looks.cpp src/video/live_picture.cpp src/video/rift.cpp src/video/screenshot.cpp src/video/text.cpp src/video/touch_overlay.cpp "${icon_art}")
vexxed_target(vexxed_scene)
target_link_libraries(vexxed_scene PUBLIC vexxed_disc vexxed_mods aurora::core aurora::gx aurora::mtx aurora::pad aurora::vi)

# App layer: options, settings, menus, transitions, and main loop
add_library(vexxed_app STATIC
  src/app/disc_change.cpp src/app/draw_frame.cpp src/app/frame_overlay.cpp src/app/level_change.cpp src/app/menu_part.cpp src/app/options.cpp src/app/platform.cpp src/app/program.cpp src/app/settings_keeper.cpp src/app/walked_way.cpp src/app/state_trace.cpp src/app/version_check.cpp src/app/log_export.cpp
  src/installer/screen.cpp "${setup_art}")
vexxed_target(vexxed_app)
# What the player sees, and what is compared with the releases on GitHub. The builds for a release say which one it is.
set(VEXXED_RELEASE "${PROJECT_VERSION}-beta" CACHE STRING "The version of this build, such as 0.1.1-beta")
find_package(Threads REQUIRED)
# The log and the crash report, which Vexxplorer and the level editor write too
add_library(vexxed_logs STATIC src/app/crash_report.cpp src/app/log_file.cpp)
vexxed_target(vexxed_logs)
target_compile_definitions(vexxed_logs PUBLIC VEXXED_VERSION="${VEXXED_RELEASE}")
target_link_libraries(vexxed_logs PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
target_link_libraries(vexxed_app PUBLIC vexxed_scene vexxed_installer vexxed_logs PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
# The log names the commit, as several builds have the same version. A new commit runs CMake again.
set(vexxed_build unknown)
find_package(Git QUIET)
if (GIT_FOUND)
  execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=10 HEAD WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE git_commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE git_result)
  if (git_result EQUAL 0)
    set(vexxed_build "${git_commit}")
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --git-path logs/HEAD WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
      OUTPUT_VARIABLE git_log OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    get_filename_component(git_log "${git_log}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    if (EXISTS "${git_log}")
      set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${git_log}")
    endif ()
  endif ()
endif ()
set_source_files_properties(src/app/log_file.cpp PROPERTIES COMPILE_DEFINITIONS "VEXXED_BUILD=\"${vexxed_build}\"")

# The game
if (ANDROID)
  add_library(vexxed SHARED src/main.cpp)
else ()
  add_executable(vexxed src/main.cpp)
endif ()
vexxed_target(vexxed)
if (ANDROID)
  # Only Java looks for SDL_main, so the linker would leave it out
  target_link_libraries(vexxed PRIVATE vexxed_app "$<LINK_LIBRARY:WHOLE_ARCHIVE,aurora::main>" android log)
  # Gradle compiles the Java sources of exactly this SDL and Aurora
  set(VEXXED_JAVA_DIR "${CMAKE_CURRENT_BINARY_DIR}/java" CACHE PATH "Where to put the Java sources of SDL and Aurora")
  file(COPY "${AURORA_SDL3_JAVA_SOURCE_DIR}/" "${AURORA_ANDROID_JAVA_SOURCE_DIR}/" DESTINATION "${VEXXED_JAVA_DIR}")
  # The licenses of everything that is inside go into the app, as tools/package_game.py does it for computers
  set(VEXXED_LICENSE_DIR "${CMAKE_CURRENT_BINARY_DIR}/licenses" CACHE PATH "Where to put the license files")
  configure_file(LICENSE "${VEXXED_LICENSE_DIR}/vexxed-LICENSE" COPYONLY)
  configure_file("${VEXXED_AURORA_DIR}/LICENSE" "${VEXXED_LICENSE_DIR}/aurora-LICENSE" COPYONLY)
  file(COPY assets/licenses/ DESTINATION "${VEXXED_LICENSE_DIR}")
  file(GLOB libraries "${CMAKE_BINARY_DIR}/_deps/*-src")
  foreach (library ${libraries})
    get_filename_component(name "${library}" NAME)
    string(REGEX REPLACE "-src$" "" name "${name}")
    file(GLOB texts "${library}/LICENSE*" "${library}/COPYING*" "${library}/NOTICE*")
    foreach (text ${texts})
      get_filename_component(file "${text}" NAME)
      configure_file("${text}" "${VEXXED_LICENSE_DIR}/${name}-${file}" COPYONLY)
    endforeach ()
  endforeach ()
  if (ffmpeg_count EQUAL 5)
    configure_file("${VEXXED_FFMPEG_DIR}/COPYING.LGPLv2.1" "${VEXXED_LICENSE_DIR}/ffmpeg-COPYING.LGPLv2.1" COPYONLY)
  endif ()
  return() # the tools and tests are for computers
endif ()
target_link_libraries(vexxed PRIVATE vexxed_app aurora::main)
if (WIN32)
  target_sources(vexxed PRIVATE assets/icons/vexxed.rc)
elseif (APPLE)
  set_target_properties(vexxed PROPERTIES MACOSX_BUNDLE_ICON_FILE "vexxed.icns")
endif ()

# Disc queries and glTF export, independent of the window and renderer
add_library(vexxed_tools STATIC src/tools/catalog.cpp src/tools/discovery.cpp src/tools/gltf.cpp src/tools/save_gltf.cpp)
vexxed_target(vexxed_tools)
target_link_libraries(vexxed_tools PUBLIC vexxed_archive)

# Lists, checks and extracts the files of a disc image
add_executable(vexxed-files src/tools/files_main.cpp)
vexxed_target(vexxed-files)
target_link_libraries(vexxed-files PRIVATE vexxed_disc vexxed_mods vexxed_tools)

# The level editor without its window
add_library(vexxed_editing STATIC src/editor/arenas.cpp src/editor/challenges.cpp src/editor/handles.cpp src/editor/kinds.cpp src/editor/level_document.cpp src/editor/link_parts.cpp src/editor/map_file.cpp src/editor/own_models.cpp src/editor/path_edit.cpp src/editor/placing.cpp src/editor/project.cpp src/editor/puzzles.cpp src/editor/reach.cpp src/editor/setting_info.cpp src/editor/solid_file.cpp
  src/editor/walked.cpp src/editor/world.cpp src/editor/world_objects.cpp src/editor/zones.cpp)
vexxed_target(vexxed_editing)
target_link_libraries(vexxed_editing PUBLIC vexxed_files vexxed_mods nlohmann_json::nlohmann_json)

# The level for comparing the port with the original, see tools/physics_level.py
add_executable(vexxed-physics-level src/tools/physics_level_main.cpp)
vexxed_target(vexxed-physics-level)
target_link_libraries(vexxed-physics-level PRIVATE vexxed_editing)

# Offline model and level browser
find_package(Threads REQUIRED)
add_executable(vexxplorer
  src/explorer/main.cpp src/explorer/window.cpp src/explorer/worker.cpp src/explorer/browser.cpp
  src/explorer/orbit.cpp src/explorer/preview.cpp src/explorer/playback.cpp src/explorer/settings.cpp
  src/explorer/viewport.cpp src/explorer/render.cpp src/explorer/style.cpp src/explorer/icons.cpp
  src/explorer/results.cpp src/explorer/details.cpp src/explorer/import.cpp)
vexxed_target(vexxplorer)
target_link_libraries(vexxplorer PRIVATE vexxed_tools vexxed_scene vexxed_logs aurora::main imgui Threads::Threads)
if (WIN32)
  target_sources(vexxplorer PRIVATE assets/icons/vexxed.rc)
  set_target_properties(vexxplorer PROPERTIES WIN32_EXECUTABLE ON) # no console window
elseif (APPLE)
  set_target_properties(vexxplorer PROPERTIES MACOSX_BUNDLE_ICON_FILE "vexxed.icns")
endif ()

# The level editor
add_executable(vexxed-editor
  src/editor/main.cpp src/editor/panels.cpp src/editor/previews.cpp src/editor/session.cpp src/editor/session_own.cpp src/editor/session_ways.cpp src/editor/session_world.cpp src/editor/stage.cpp src/editor/view.cpp src/editor/view_marks.cpp src/editor/view_paint.cpp src/editor/view_path.cpp src/editor/view_spread.cpp src/editor/view_ways.cpp
  src/editor/window.cpp src/editor/build_panel.cpp src/editor/challenge_panel.cpp src/editor/world_panel.cpp src/editor/mechanics_panel.cpp src/editor/links_panel.cpp src/explorer/icons.cpp src/explorer/settings.cpp src/explorer/style.cpp)
vexxed_target(vexxed-editor)
target_link_libraries(vexxed-editor PRIVATE vexxed_editing vexxed_scene vexxed_installer vexxed_logs aurora::main imgui Threads::Threads)
if (WIN32)
  target_sources(vexxed-editor PRIVATE assets/icons/vexxed.rc)
  set_target_properties(vexxed-editor PROPERTIES WIN32_EXECUTABLE ON) # no console window
elseif (APPLE)
  set_target_properties(vexxed-editor PROPERTIES MACOSX_BUNDLE_ICON_FILE "vexxed.icns")
endif ()

# Compares the results and the speed of the original code and the port's version
if (VEXXED_GAME_CODE)
  add_executable(vexxed-compare src/tools/compare_main.cpp)
  vexxed_target(vexxed-compare)
  target_link_libraries(vexxed-compare PRIVATE vexxed_disc)
endif ()

enable_testing()
if (ffmpeg_count EQUAL 5)
  add_executable(xmv_test tests/xmv_test.cpp)
  vexxed_target(xmv_test)
  target_include_directories(xmv_test SYSTEM PRIVATE ${VEXXED_FFMPEG_DIR}/include)
  target_link_libraries(xmv_test PRIVATE vexxed_archive)
  add_test(NAME xmv COMMAND xmv_test)
endif()
foreach (test text_corrections framerate scene_helpers installer game_folder other_consoles hot_air performance transitions water_surface region_push sharp_words graphics_settings control_settings touch_controls menu_taps page_taps mods cheats countdowns rumble ring_game tile_game generators posture level_name hit_flash picture_effects platforms tree_archive text_document texture film font game_text model character animation level flying_camera follow_camera collision movement powers claw_fire ground_blast poles water frame_times view_area sound particles formula particle_world trail expression face mixer sound_player level_music vexx_sounds links link_runner level_effects level_links machines level_sounds screen_flash sky level_fog level_lights glow_lights shadows input_script camera_path material_steps creatures creature_kinds creature_prototypes hud_items pickups saved_games settings messages camera_shots sensors level_menus hub widgets text_iterator movie_picture movie_file movie_player movies sound_queue disc_page replace_game)
  add_executable(${test}_test tests/${test}_test.cpp)
  vexxed_target(${test}_test)
  target_link_libraries(${test}_test PRIVATE vexxed_archive)
  add_test(NAME ${test} COMMAND ${test}_test)
endforeach ()
target_link_libraries(mixer_test PRIVATE Threads::Threads)
foreach (test gltf catalog save_gltf explorer)
  add_executable(${test}_test tests/${test}_test.cpp)
  vexxed_target(${test}_test)
  target_link_libraries(${test}_test PRIVATE vexxed_tools)
  add_test(NAME ${test} COMMAND ${test}_test)
endforeach ()
target_sources(explorer_test PRIVATE src/explorer/browser.cpp src/explorer/orbit.cpp src/explorer/preview.cpp src/explorer/playback.cpp src/explorer/settings.cpp src/explorer/worker.cpp)
target_link_libraries(explorer_test PRIVATE vexxed_scene vexxed_disc Threads::Threads)
target_link_libraries(movies_test PRIVATE vexxed_disc)
target_link_libraries(game_folder_test PRIVATE vexxed_disc)
target_link_libraries(installer_test PRIVATE vexxed_installer)
target_link_libraries(replace_game_test PRIVATE vexxed_installer)

add_executable(options_test tests/options_test.cpp)
vexxed_target(options_test)
target_link_libraries(options_test PRIVATE vexxed_app)
add_test(NAME options COMMAND options_test)

add_executable(log_file_test tests/log_file_test.cpp)
vexxed_target(log_file_test)
target_link_libraries(log_file_test PRIVATE vexxed_app)
add_test(NAME log_file COMMAND log_file_test)
# The same for the logs of the two tools
add_executable(tool_logs_test tests/tool_logs_test.cpp)
vexxed_target(tool_logs_test)
target_link_libraries(tool_logs_test PRIVATE vexxed_app)
add_test(NAME explorer_logs COMMAND tool_logs_test vexxplorer)
add_test(NAME editor_logs COMMAND tool_logs_test editor)

add_executable(editor_test tests/editor_test.cpp)
vexxed_target(editor_test)
target_link_libraries(editor_test PRIVATE vexxed_editing)
add_test(NAME editor COMMAND editor_test)

add_executable(editor_world_test tests/editor_world_test.cpp)
vexxed_target(editor_world_test)
target_link_libraries(editor_world_test PRIVATE vexxed_editing)
add_test(NAME editor_world COMMAND editor_world_test)
add_executable(editor_build_test tests/editor_build_test.cpp)
vexxed_target(editor_build_test)
target_link_libraries(editor_build_test PRIVATE vexxed_editing)
add_test(NAME editor_build COMMAND editor_build_test)
add_executable(editor_mechanics_test tests/editor_mechanics_test.cpp)
vexxed_target(editor_mechanics_test)
target_link_libraries(editor_mechanics_test PRIVATE vexxed_editing)
add_test(NAME editor_mechanics COMMAND editor_mechanics_test)

add_executable(glb_mod_test tests/glb_mod_test.cpp)
vexxed_target(glb_mod_test)
target_link_libraries(glb_mod_test PRIVATE vexxed_mods vexxed_tools)
add_test(NAME glb_mod COMMAND glb_mod_test)

add_executable(mod_library_test tests/mod_library_test.cpp)
vexxed_target(mod_library_test)
target_link_libraries(mod_library_test PRIVATE vexxed_mods ZLIB::ZLIB)
add_test(NAME mod_library COMMAND mod_library_test)
add_executable(worlds_test tests/worlds_test.cpp)
vexxed_target(worlds_test)
target_link_libraries(worlds_test PRIVATE vexxed_mods)
add_test(NAME worlds COMMAND worlds_test)

add_executable(help_test tests/help_test.cpp)
vexxed_target(help_test)
target_link_libraries(help_test PRIVATE vexxed_app)
add_test(NAME help COMMAND help_test)

# Windows: put Aurora's DLLs next to the programs
if (WIN32)
  set(programs vexxed vexxed-files vexxplorer vexxed-editor installer_test options_test log_file_test tool_logs_test help_test glb_mod_test mod_library_test worlds_test editor_test editor_world_test editor_build_test editor_mechanics_test)
  if (VEXXED_GAME_CODE)
    list(APPEND programs vexxed-compare)
  endif ()
  foreach (program ${programs})
    add_custom_command(TARGET ${program} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:${program}> $<TARGET_FILE_DIR:${program}>
      COMMAND_EXPAND_LISTS)
  endforeach ()
endif ()
