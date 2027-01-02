#include "app/menu_part.hpp"

#include "app/disc_change.hpp"
#include "app/log_export.hpp"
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
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_misc.h>
#include <aurora/aurora.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <functional>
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
  UpdateHelp();
  const bool isAsking = chosenMod.valid() || logsFile.valid();
  if (isAsking)
    buttons = 0; // they are for the other window
  const bool isOnNotice = finger && !isAsking && !ShownVersion().empty() && notice->IsOn(*finger);
  if (!isAsking && !ShownVersion().empty() && ((buttons & ~held & MenuButton::kY) != 0 || (isOnNotice && finger->ends && finger->IsStill())))
    SDL_OpenURL(kDownloadPage);
  menus->Update(seconds, {buttons & ~held, held & ~buttons, buttons}, finger && !isAsking && !isOnNotice ? &*finger : nullptr);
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

namespace {
// The answer of a window in which the system asks for a file. It may come from another thread. Empty: the player has closed it
std::future<std::string> AskSystem(const std::function<void(SDL_DialogFileCallback take, void* context)>& show) {
  auto answer = std::make_unique<std::promise<std::string>>();
  auto out = answer->get_future();
  show([](void* context, const char* const* files, int) {
    std::unique_ptr<std::promise<std::string>> waiting(static_cast<std::promise<std::string>*>(context));
    if (!files)
      std::fprintf(stderr, "WARNING: The system cannot ask for a file: %s\n", SDL_GetError());
    waiting->set_value(files && files[0] ? files[0] : "");
  }, answer.release());
  return out;
}

bool IsReady(const std::future<std::string>& answer) {
  return answer.valid() && answer.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}
} // namespace

void MenuPart::ChooseMod(bool isFolder) {
  if (chosenMod.valid())
    return;
  static constexpr SDL_DialogFileFilter kFilter{"Mod (.zip)", "zip"};
  chosenMod = AskSystem([&](SDL_DialogFileCallback take, void* context) {
    if (isFolder)
      SDL_ShowOpenFolderDialog(take, context, aurora_get_window(), nullptr, false);
    else
      SDL_ShowOpenFileDialog(take, context, aurora_get_window(), &kFilter, 1, nullptr, false);
  });
}

void MenuPart::OfferHelp(bool& looks, bool isPlayed) {
  looksForUpdates = &looks;
  asksGitHub = isPlayed;
  if (!options.newVersion.empty())
    versionCheck.Pretend(options.newVersion);
  notice = UpdateNotice::Load(files);
  HelpPage::Host host;
  host.version = VEXXED_VERSION;
  host.looksForUpdates = &looks;
  host.newerVersion = [this] { return versionCheck.Newer(); };
  host.openDownloads = [] { SDL_OpenURL(kDownloadPage); };
  if (!SaveFolder(options).empty()) {
    host.saveLogs = [this] { SaveLogs(); };
    host.saving = [this] { return savingLogs; };
    host.sharesLogs = kSharesFiles;
    if (!kSharesFiles)
      host.openLogs = [folder = LogFolder(options)] { OpenFolder(folder); };
  }
  menus->OfferHelp(std::move(host));
}

static std::string ReadLogs(const Options& options) {
  std::fflush(stdout);
  const char* const home = SDL_GetUserFolder(SDL_FOLDER_HOME);
  return JoinLogs(LogFolder(options), home ? home : "");
}

void MenuPart::SaveLogs() {
  if (logsFile.valid())
    return;
  savingLogs = HelpPage::Saving::Asking;
  if (kSharesFiles) {
    savingLogs = ShareText(NameOfJoinedLogs(), ReadLogs(options)) ? HelpPage::Saving::Done : HelpPage::Saving::Failed;
    return;
  }
  static constexpr SDL_DialogFileFilter kFilter{"Text (.txt)", "txt"};
  const char* folder = SDL_GetUserFolder(SDL_FOLDER_DESKTOP);
  if (!folder)
    folder = SDL_GetUserFolder(SDL_FOLDER_HOME);
  const std::string suggested = folder ? PathToText(TextToPath(folder) / NameOfJoinedLogs()) : NameOfJoinedLogs();
  logsFile = AskSystem([&](SDL_DialogFileCallback take, void* context) { SDL_ShowSaveFileDialog(take, context, aurora_get_window(), &kFilter, 1, suggested.c_str()); });
}

std::string MenuPart::ShownVersion() const { return notice && looksForUpdates && *looksForUpdates && !movie && menus->IsMainMenu() ? versionCheck.Newer() : std::string(); }

void MenuPart::DrawNotice() {
  if (const std::string version = ShownVersion(); !version.empty())
    notice->Draw(version, menus->language);
}

void MenuPart::UpdateHelp() {
  if (asksGitHub && *looksForUpdates)
    versionCheck.Ask();
  if (!IsReady(logsFile))
    return;
  std::filesystem::path file = TextToPath(logsFile.get());
  if (file.empty()) { // the player has closed the window
    savingLogs = HelpPage::Saving::No;
    return;
  }
  if (!file.has_extension()) // not every system adds it
    file += ".txt";
  savingLogs = WriteText(file, ReadLogs(options)) ? HelpPage::Saving::Done : HelpPage::Saving::Failed;
}

void MenuPart::Drop(const std::string& path) {
  if (mods && menus->ShowsMods())
    mods->Import(TextToPath(path));
}

void MenuPart::UpdateMods() {
  if (!mods)
    return;
  if (IsReady(chosenMod))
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
