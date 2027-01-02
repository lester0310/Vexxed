#pragma once

#include "app/menu_part.hpp"
#include "app/options.hpp"
#include "files/game_disc.hpp"
#include "files/game_files.hpp"
#include "game/level_links.hpp"
#include "menu/loading_screen.hpp"
#include "scene/scene.hpp"

#include <memory>
#include <string>

namespace vexxed {

bool LoadPicture(GameFiles& files, const Options& options, const LevelLinks::SavedValues& saved,
                 Scene& scene, std::string& error);
bool LoadMovie(const Options& options, std::shared_ptr<GameDisc> disc, Scene& scene, std::string& error);
// `saved`: from the levels before
bool LoadScene(const Options& options, const LevelLinks::SavedValues& saved, Scene& scene, std::string& error);
// Loads the level behind a door, and changes the options to it. Returns nothing, and a message in `error`, if that fails.
std::unique_ptr<Scene> GoThrough(const Scene::Door& door, Options& options, Scene& before, std::string& error);
// Reads the picture for the time in which levels load. Null: without it, the game stands still for that moment.
std::unique_ptr<LoadingScreen> ReadLoadingScreen(const Options& options, MenuPart* menuPart);
// Loads the level behind an open rift while the game goes on. `waits`: at once, so that a recording is always the same
void OpenRift(Scene& scene, const Options& options, bool waits);
// Goes through the rift without a break. Returns nothing if it must be done like a door.
std::unique_ptr<Scene> GoThroughRift(const Scene::Door& door, Options& options, Scene& before);
// Goes back to the level that waited while Vexx was in a room of the cube, see Hub::IsCubeRoom. Returns nothing, and leaves `waiting` alone,
// if the door leads somewhere else.
std::unique_ptr<Scene> GoBack(const Scene::Door& door, Options& options, Scene& before, std::unique_ptr<Scene>& waiting);

} // namespace vexxed
