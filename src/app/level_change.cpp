#include "app/level_change.hpp"

#include "movies/movies.hpp"
#include "scene/assets.hpp"
#include "scene/level_loader.hpp"

#include <chrono>
#include <cstdio>
#include <future>
#include <utility>

namespace vexxed {

bool LoadPicture(vexxed::GameFiles& files, const Options& options, const vexxed::LevelLinks::SavedValues& saved, Scene& scene, std::string& error) {
  if (!options.model.empty())
    return LoadModel(files, options.model, options.animation, options.expression, scene, error);
  if (!options.effect.empty())
    return LoadEffect(files, options.effect, scene, error);
  if (!options.level.empty()) {
    const LevelRequest request{options.level, options.entrance, options.from, options.play, options.inside,
                               options.isBackground, options.collision, options.noBars, options.daySeconds,
                               options.hour, options.values};
    return LoadLevel(files, request, saved, scene, error);
  }
  if (!options.text.empty())
    return LoadText(files, options.text, options.line, scene, error);
  scene.picture = LoadTexture(files, options.texture.empty() ? kSplashScreen : options.texture, error);
  return scene.picture.has_value();
}

bool LoadMovie(const Options& options, std::shared_ptr<vexxed::GameDisc> disc, Scene& scene, std::string& error) {
  auto movie = std::make_unique<Scene::Movie>();
  movie->disc = std::move(disc);
  movie->player = vexxed::OpenMovie(*movie->disc, options.movie, options.language.value_or(vexxed::Language::English), options.HasSound() ? &movie->mixer : nullptr, 1, error,
                                    options.time);
  if (!movie->player)
    return false;
  scene.movie = std::move(movie);
  return true;
}

// `saved`: from the levels before
bool LoadScene(const Options& options, const vexxed::LevelLinks::SavedValues& saved, Scene& scene, std::string& error) {
  auto disc = OpenDisc(options.disc, error);
  if (disc && !options.movie.empty())
    return LoadMovie(options, std::move(disc), scene, error);
  auto archive = disc ? disc->OpenArchive(error) : std::nullopt;
  if (!archive)
    return false;
  vexxed::GameFiles files(std::move(*archive));
  static bool loggedMods = false;
  AttachMods(options, files, !loggedMods);
  loggedMods = true;
  if (!LoadPicture(files, options, saved, scene, error))
    return false;
  if (!options.HasSound() || (options.sound.empty() && !options.HasMusic() && !scene.menus) || LoadSounds(files, std::move(disc), options.sound, options.level, options.HasMusic(), scene, error))
    return true;
  if (!options.sound.empty())
    return false;
  std::fprintf(stderr, "WARNING: There is no sound: %s\n", error.c_str()); // the level can be played without it
  return true;
}

// The values for a new visit: nothing is taken yet, and only what is saved is there.
void StartOver(const LevelLinks::SavedValues* passing, LevelLinks::SavedValues& values) {
  for (auto& [key, value] : values)
    if (key.first.ends_with(".atr")) // LevelLinks::InstanceValue
      value = 0;
  if (passing)
    for (const auto& [key, value] : *passing)
      if (key.first != "data\\history\\options.hst")
        values[key] = value;
}

// Loads the level behind a door, and changes the options to it. Returns nothing, and a message in `error`, if that fails.
std::unique_ptr<Scene> GoThrough(const Scene::Door& door, Options& options, Scene& before, std::string& error) {
  if (before.reactions)
    before.reactions->Leave(vexxed::LevelLinks::kLeaves);
  Options changed = options;
  if (!door.level.empty()) {
    changed.level = door.level;
    changed.entrance = door.entrance;
    changed.from.reset();
  } else if (!door.entrance.empty()) {
    changed.entrance = door.entrance;
    changed.from.reset();
  } else if (door.isDeath && before.checkpoint) {
    changed.entrance.clear();
    changed.from = before.checkpoint;
  }
  auto scene = std::make_unique<Scene>();
  if (door.isDeath && door.level.empty())
    scene->checkpoint = before.checkpoint;
  scene->firstValues = before.firstValues;
  scene->passingValues = before.passingValues;
  scene->language = before.language;
  scene->menusOnTop = before.menusOnTop;
  scene->graphics = before.graphics;
  scene->cheats = before.cheats;
  scene->leftBehind = before.leftBehind;
  scene->world = before.world;
  auto values = before.reactions ? before.reactions->Links().Saved() : vexxed::LevelLinks::SavedValues{};
  if (door.isFresh) {
    StartOver(before.passingValues, values);
    if (before.leftBehind)
      (*before.leftBehind)[CleanFileName(changed.level)].clear();
  }
  if (!LoadScene(changed, values, *scene, error))
    return nullptr;
  std::printf("Vexx goes to %s, entrance \"%s\"\n", changed.level.c_str(), changed.entrance.c_str());
  std::fflush(stdout);
  scene->flashes.Start({{}, 1, 0, 0, 1}); // CJinxedLevel::Setup: the picture comes out of the dark
  scene->showsTimes = before.showsTimes;
  scene->wallsStopCamera = before.wallsStopCamera;
  options = std::move(changed);
  return scene;
}

// Reads the picture for the time in which levels load. Null: without it, the game stands still for that moment.
std::unique_ptr<vexxed::LoadingScreen> ReadLoadingScreen(const Options& options, MenuPart* menuPart) {
  std::string error;
  std::unique_ptr<vexxed::LoadingScreen> screen;
  if (menuPart) {
    screen = vexxed::LoadingScreen::Read(menuPart->files, error);
  } else if (const auto disc = OpenDisc(options.disc, error)) {
    if (auto archive = disc->OpenArchive(error)) {
      vexxed::GameFiles files(std::move(*archive));
      screen = vexxed::LoadingScreen::Read(files, error);
    }
  }
  if (!screen)
    std::fprintf(stderr, "WARNING: There is no picture while levels load: %s\n", error.c_str());
  return screen;
}

// Loads the level behind an open rift while the game goes on. `waits`: at once, so that a recording is always the same
void OpenRift(Scene& scene, const Options& options, bool waits) {
  auto& behind = scene.behind;
  const bool isLoading = behind && behind->loading.valid();
  if (isLoading && (waits || behind->loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
    behind->scene = behind->loading.get();
    if (!behind->scene)
      std::fprintf(stderr, "WARNING: Nothing is behind the rift, %s cannot be opened: %s\n", behind->way.level.c_str(), behind->error.c_str());
  } else if (isLoading) {
    return;
  }
  if (!scene.opening || !scene.reactions)
    return;
  const auto& way = scene.opening->way;
  if (!behind || behind->way.level != way.level || behind->way.entrance != way.entrance) {
    behind = std::make_unique<Scene::Behind>();
    behind->way = way;
    Options to = options;
    to.level = way.level;
    to.entrance = way.entrance;
    to.from.reset();
    auto next = std::make_unique<Scene>();
    next->firstValues = scene.firstValues;
    next->passingValues = scene.passingValues;
    next->language = scene.language;
    next->menusOnTop = scene.menusOnTop;
    next->graphics = scene.graphics;
    next->cheats = scene.cheats;
    next->leftBehind = scene.leftBehind;
    next->world = scene.world;
    behind->loading = std::async(std::launch::async, [next = std::move(next), to = std::move(to), &error = behind->error,
                                                      saved = scene.reactions->Links().Saved()]() mutable {
      return LoadScene(to, saved, *next, error) ? std::move(next) : nullptr;
    });
    if (waits)
      return OpenRift(scene, options, true);
  }
  if (std::exchange(behind->object, scene.opening->object) != scene.opening->object)
    behind->through.reset();
  if (behind->through || !behind->scene || !behind->scene->links || !(behind->through = vexxed::Portals::Through(*scene.opening, *behind->scene->links)))
    return;
  using namespace vexxed::vector_math;
  const vexxed::Vector middle = scene.opening->corners[0], back = scene.opening->front * -1; // any point of its surface
  const vexxed::Vector there = vexxed::Transform(*behind->through, middle), front = Direction(vexxed::Transform(*behind->through, middle + back) - there, {0, 0, 1});
  behind->surface = vexxed::RiftSurface{there, front};
  const vexxed::Matrix& place = scene.opening->place;
  behind->place = vexxed::Transform(*behind->through, {place[0][3], place[1][3], place[2][3]});
  behind->cut = vexxed::RiftCut(behind->scene->level, *behind->surface);
  behind->cutHere = vexxed::RiftCut(scene.level, {middle, back * -1});
}

// Goes through the rift without a break. Returns nothing if it must be done like a door.
std::unique_ptr<Scene> GoThroughRift(const Scene::Door& door, Options& options, Scene& before) {
  using namespace vexxed;
  using namespace vector_math;
  if (!before.behind || before.behind->way.level != door.level || before.behind->way.entrance != door.entrance)
    return nullptr;
  if (before.behind->loading.valid())
    OpenRift(before, options, true);
  Scene::Behind& behind = *before.behind;
  if (!behind.scene || !behind.scene->vexx || !behind.scene->reactions || !behind.through)
    return nullptr;
  auto next = std::move(behind.scene);
  options.level = behind.way.level;
  options.entrance = behind.way.entrance;
  options.from.reset();

  before.reactions->Leave(LevelLinks::kLeavesThroughRift);
  next->reactions->Links().ComeOutOfRift();
  auto values = before.reactions->Links().Saved(); // they may have changed since it was loaded
  next->hub.Prepare(options.level, values);
  for (const auto& [key, value] : values)
    next->reactions->Links().SetSaved(key.first, key.second, value);
  next->vexx->play.GoThrough(before.vexx->play, *behind.through, behind.place, behind.surface->front);
  // He walks on by himself, out of the way of the rift.
  const bool isDeep = options.level.find("ac2_exterior_dry") != std::string::npos || options.level.find("minaret_portal") != std::string::npos;
  Scene::Run run{behind.place + behind.surface->front * (isDeep ? 5.2f : 3.5f)};
  run.timeLeft = 4;
  run.canJump = false;
  next->vexxRuns = run;
  next->cameFrom = behind.surface;
  next->cut = std::move(behind.cut);
  if (before.opening && before.opening->way.level == door.level)
    next->left = Scene::Left{&before, *before.opening, *behind.through, std::move(behind.cutHere)};
  next->hud = std::move(before.hud); // it does not move in again
  std::printf("Vexx goes through a rift to %s\n", options.level.c_str());
  std::fflush(stdout);
  next->showsTimes = before.showsTimes;
  next->wallsStopCamera = before.wallsStopCamera;
  return next;
}

std::unique_ptr<Scene> GoBack(const Scene::Door& door, Options& options, Scene& before, std::unique_ptr<Scene>& waiting) {
  using namespace vexxed;
  if (door.isDeath || door.isFresh || !Hub::IsCubeRoom(options.level) || !waiting || !waiting->vexxEffects || !waiting->vexx || !waiting->reactions || !before.reactions || !before.vexx ||
      CleanFileName(waiting->levelFile) != CleanFileName(door.level))
    return nullptr;
  auto next = std::move(waiting);
  options.level = door.level;
  options.entrance = door.entrance;
  options.from.reset();
  before.reactions->Leave(LevelLinks::kLeaves);
  auto values = before.reactions->Links().Saved();
  next->hub.Prepare(options.level, values);
  next->reactions->ShareSaved(values); // its links hear what he has done in the meantime
  next->reactions->Links().ComeBack();
  next->opening.reset();
  next->behind.reset();
  next->left.reset();
  next->cameFrom.reset();
  next->cut = {};
  next->vexxRuns.reset();
  next->door.reset();
  const LinkedLevel::Object& start = next->links->objects[next->vexxEffects->object];
  constexpr float kRadians = 3.14159265f / 180;
  next->vexx->play.ComeBack(before.vexx->play, start.position, start.degrees[1] * kRadians);
  next->hud = std::move(before.hud);
  next->flashes.Start({{}, 1, 0, 0, 1}); // as in GoThrough
  std::printf("Vexx goes back to %s\n", options.level.c_str());
  std::fflush(stdout);
  next->showsTimes = before.showsTimes;
  next->wallsStopCamera = before.wallsStopCamera;
  return next;
}

} // namespace vexxed
