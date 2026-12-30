#include "app/menu_part.hpp"

#include "app/disc_change.hpp"
#include "app/platform.hpp"
#include "app/settings_keeper.hpp"
#include "files/sound.hpp"
#include "menu/saved_games.hpp"
#include "movies/movies.hpp"
#include "scene/assets.hpp"
#include "scene/draw_scene.hpp"
#include "video/camera.hpp"
#include "video/flying_camera.hpp"

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_error.h>
#include <aurora/aurora.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string_view>
#include <utility>

namespace vexxed {

std::unique_ptr<MenuPart> MenuPart::Open(const Options& options, std::string& error) {
  auto disc = OpenDisc(options.disc, error);
  auto archive = disc ? disc->OpenArchive(error) : std::nullopt;
  if (!archive)
    return nullptr;
  auto part = std::make_unique<MenuPart>(GameFiles(std::move(*archive)));
  AttachMods(options, part->files, false);
  part->options = options;
  if (const std::filesystem::path folder = ModsFolder(options); !folder.empty())
    part->mods = std::make_unique<ModLibrary>(folder, [from = disc]() -> std::optional<GameFiles> {
      std::string ignored;
      auto archive = from->OpenArchive(ignored);
      return archive ? std::optional(GameFiles(std::move(*archive))) : std::nullopt;
    });
  if (options.HasSound()) {
    if (auto files = SoundFiles::Open(part->files.Main(), error))
      part->sounds = std::make_unique<Scene::Sounds>(nullptr, std::move(*files));
    else
      std::fprintf(stderr, "WARNING: The menus are silent: %s\n", error.c_str());
  }
  part->disc = std::move(disc);
  part->menus = std::make_unique<Menus>(
      part->files, EffectFiles(part->files, part->cache), part->sounds ? &part->sounds->player : nullptr,
      SavedGames(ReadSavedValueLists(part->files), SaveFolder(options), part->files.Main().MadeFor(), part->files.Main().IsPs2Prototype()),
      Menus::Program{[owner = part.get()](const std::string& name, float volume) { owner->PlayMovie(name, volume); },
                     [owner = part.get()](bool paused) { owner->PauseMovie(paused); },
                     [owner = part.get()](int mode) {
                       if (owner->sounds)
                         owner->sounds->mixer.SetMono(mode == 0);
                     }});
  if (const std::filesystem::path folder = SaveFolder(options); !folder.empty())
    part->menus->KeepWordsIn(folder.parent_path() / "words");
#if !defined(__ANDROID__) // an app cannot start itself again as a new process
  if (options.isInstalled)
    part->menus->OfferDiscChange(&AskForDiscChange);
#endif
  part->menus->OfferWorlds();
  if (part->mods) {
    part->mods->offersFolders = kCanChooseFolders;
    part->menus->OfferMods(*part->mods, [owner = part.get()](bool isFolder) { owner->ChooseMod(isFolder); });
  }
  return part;
}

void MenuPart::PlayMovie(const std::string& name, float volume) {
  movie.reset();
  if (name.empty())
    return;
  std::string error;
  movie = OpenMovie(*disc, name, static_cast<Language>(menus->language), sounds ? &sounds->mixer : nullptr, volume, error);
  if (movie)
    return;
  std::fprintf(stderr, "WARNING: The movie %s is left out: %s\n", name.c_str(), error.c_str());
  menus->EndMovie();
}

void MenuPart::PauseMovie(bool paused) {
  if (!movie)
    return;
  if (paused)
    movie->Pause();
  else
    movie->Resume();
}

void MenuPart::Update(float seconds, std::uint32_t buttons, const std::optional<MenuFinger>& finger) {
  UpdateMods();
  if (chosenMod.valid())
    buttons = 0; // they are for the other window
  menus->Update(seconds, {buttons & ~held, held & ~buttons, buttons}, finger && !chosenMod.valid() ? &*finger : nullptr);
  held = buttons;
  if (!movie)
    return;
  movie->Update(seconds);
  if (movie->Now() != MoviePlayer::State::Playing) {
    if (!movie->Error().empty())
      std::fprintf(stderr, "WARNING: The movie ends early: %s\n", movie->Error().c_str());
    movie.reset();
    menus->EndMovie();
  }
}

// The system asks in its own window. Its answer may come from another thread.
void MenuPart::ChooseMod(bool isFolder) {
  if (chosenMod.valid())
    return;
  static constexpr SDL_DialogFileFilter kFilter{"Mod (.zip)", "zip"};
  auto answer = std::make_unique<std::promise<std::string>>();
  chosenMod = answer->get_future();
  const SDL_DialogFileCallback take = [](void* context, const char* const* files, int) {
    std::unique_ptr<std::promise<std::string>> waiting(static_cast<std::promise<std::string>*>(context));
    if (!files)
      std::fprintf(stderr, "WARNING: The system cannot ask for a file: %s\n", SDL_GetError());
    waiting->set_value(files && files[0] ? files[0] : "");
  };
  if (isFolder)
    SDL_ShowOpenFolderDialog(take, answer.release(), aurora_get_window(), nullptr, false);
  else
    SDL_ShowOpenFileDialog(take, answer.release(), aurora_get_window(), &kFilter, 1, nullptr, false);
}

void MenuPart::Drop(const std::string& path) {
  if (mods && menus->ShowsMods())
    mods->Import(TextToPath(path));
}

void MenuPart::UpdateMods() {
  using namespace std::chrono_literals;
  if (!mods)
    return;
  if (chosenMod.valid() && chosenMod.wait_for(0s) == std::future_status::ready)
    if (const std::string path = chosenMod.get(); !path.empty())
      mods->Import(TextToPath(path), NameOfChosenFile(path));
  mods->Update();
  if (std::exchange(modsVersion, mods->Version()) == mods->Version())
    return;
  AttachMods(options, files, false); // for the menus that open from now on. Levels do it when they begin.
  cache.clear();
}

void SetVolumes(const LevelLinks::SavedValues& saved, Mixer& mixer) {
  using Category = SoundInfo::Category;
  constexpr float kFull = 2600;
  constexpr std::pair<Category, int> kItems[] = {{Category::Effects, 7}, {Category::Boundary, 7}, {Category::Music, 8}, {Category::Speech, 11}};
  for (const auto& [category, item] : kItems)
    if (const auto found = saved.find({"data\\history\\options.hst", item}); found != saved.end())
      mixer.SetVolume(category, static_cast<float>(found->second) / kFull);
  const auto mode = saved.find({"data\\history\\options.hst", 15}); // 0 mono, 1 stereo, 2 surround: here the same as stereo
  mixer.SetMono(mode != saved.end() && mode->second == 0);
}

bool AllowsRumble(const LevelLinks::SavedValues& saved) {
  const auto isOff = saved.find({"data\\history\\options.hst", 17}); // menuscreenone.atr
  return isOff == saved.end() || isOff->second == 0;
}

void SetUpMenuCamera(const Scene& scene, Mtx view) {
  const auto find = [&](std::string_view name) -> std::optional<Vector> {
    const auto& objects = scene.links->objects;
    const auto found = std::find_if(objects.begin(), objects.end(), [&](const auto& object) { return SameName(object.name, std::string(name)); });
    return found == objects.end() ? std::nullopt
                                  : std::optional(scene.reactions->Links().Get(static_cast<std::size_t>(found - objects.begin())).position);
  };
  const auto eye = find("Vexx_position"), target = find("Vexx_target");
  if (!eye || !target)
    return;
  const auto way = vector_math::operator-(*target, *eye);
  constexpr float kDegrees = 57.29578f;
  const FlyingCamera camera{*eye, std::atan2(way[0], way[2]) * kDegrees, std::atan2(way[1], std::hypot(way[0], way[2])) * kDegrees};
  SetUpInnerCamera(camera.View(), FarthestView(scene), view);
}

} // namespace vexxed
