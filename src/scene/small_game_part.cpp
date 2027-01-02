#include "scene/small_game_part.hpp"

#include "animation/pose.hpp"
#include "files/character.hpp"
#include "scene/assets.hpp"
#include "scene/draw_scene.hpp"
#include "scene/game_values.hpp"
#include "scene/reactions_part.hpp"
#include "scene/scene.hpp"
#include "video/picture.hpp"

#include <dolphin/gx.h>

#include <array>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vexxed {
namespace {

void UpdateRules(Scene& scene, TileGame& game, float passed) {
  auto& reactions = *scene.reactions;
  const auto leave = [&](std::size_t tile) {
    LinkTrigger trigger;
    trigger.kind = CauseKind::DisembarkedBy;
    trigger.kinds = 9; // as Vexx himself
    reactions.Tell(tile, trigger);
  };
  const auto rottenTiles = [&] {
    std::vector<std::pair<std::size_t, Vector>> found;
    for (std::size_t i = 0; i < scene.links->objects.size(); ++i)
      if (const auto& state = reactions.Links().Get(i); state.IsSolid() && SameName(scene.links->objects[i].type->code, "MiniGame: TriggeredPlatform"))
        found.emplace_back(i, state.position);
    return found;
  };
  game.Update(scene.vexx->settings,
              {scene.solids, [&](std::size_t tile) { return reactions.Links().Get(tile).IsActive(); }, leave, rottenTiles, [&](std::size_t rotten) { reactions.LetThrough(rotten); },
               [&] { return reactions.GroundOfVexx(); }},
              scene.vexx->play.Get(), passed);
  const auto returning = game.TakeReturningTiles();
  for (const std::size_t tile : returning)
    reactions.Conceal(tile, false);
  if (const std::size_t harm = FindObject(*scene.links, "region"); !returning.empty() && harm != LinkedLevel::kNone)
    reactions.Conceal(harm, true); // nothing hurts him any more
}

void UpdateRules(Scene& scene, RingGame& game, float passed) {
  auto& reactions = *scene.reactions;
  auto& vexx = *scene.vexx;
  const std::string file = LinkedLevel::RingFile(*scene.links->objects[game.Referee()].type);
  const auto appear = [&](const Vector& position) { return reactions.Spawn(file, position); };
  const auto move = [&](std::size_t ring, const Vector& position) { reactions.MoveCreature(ring, position, {}, 1, false); };
  // Its links make a sound and an effect, and remove it.
  const auto remove = [&](std::size_t ring, RingGame::RingEnd end) {
    LinkTrigger trigger;
    if (end == RingGame::RingEnd::Lost) {
      trigger.kind = CauseKind::Name;
      trigger.name = "RingExplode";
    } else {
      trigger.kind = CauseKind::Collided;
      trigger.kinds = 9; // of Vexx, and of his shadows
      trigger.type = end == RingGame::RingEnd::TakenByVexx ? "$/Data/Actors/jinx\\jinx.atr" : "$/Data/Actors/jinx\\MINIGAMESHADOWVEXX\\MinigameShadowVexx.atr";
    }
    reactions.Tell(ring, trigger);
  };
  game.Update(vexx.settings, {scene.solids, appear, move, remove}, vexx.play.Get(), passed);
}

} // namespace

const std::vector<Hud::Label>& SmallGamePart::Points() const {
  static const std::vector<Hud::Label> kEmpty{};
  return m_game ? m_game->points : kEmpty;
}

std::vector<int> SmallGamePart::SoundNumbers() const { return m_game && m_game->effects ? m_game->effects->SoundNumbers() : std::vector<int>{}; }

void SmallGamePart::Load(GameFiles& files, std::map<std::string, Film>& cache, Scene& scene) {
  if (!scene.links || !scene.reactions || !scene.vexx)
    return;
  constexpr char kSavedGame[] = "data\\history\\game.hst";
  constexpr int kPlaysSmallGame = 128; // CMiniGameReferee::Begin: the pause menu does not let him warp away then
  scene.reactions->Links().SetSaved(kSavedGame, kPlaysSmallGame, 0);
  const std::string values = MiniGame::kValues;
  const int rounds = scene.reactions->Links().Saved(values, MiniGame::kRounds);
  std::optional<Data> game;
  if (auto tiles = TileGame::Find(*scene.links, rounds))
    game.emplace(Data{std::move(*tiles)});
  else if (auto rings = RingGame::Find(*scene.links, rounds, static_cast<std::uint32_t>(AnyNumber(1, 1e6f))))
    game.emplace(Data{std::move(*rings)});
  if (!game) {
    scene.reactions->Links().SetSaved(values, MiniGame::kRounds, 0); // a game that he has left begins again
    return;
  }
  std::string error;
  auto loaded = LoadSkinnedModel(files, "data\\actors\\jinx\\shadowvexx_model.atf", cache, error);
  if (!loaded || loaded->character.bones.size() != scene.levelCharacters[scene.vexx->number].character.bones.size()) {
    std::fprintf(stderr, "WARNING: Vexx has nobody to play against: %s\n", error.c_str());
    return;
  }
  m_game = std::move(game);
  scene.vexx->play.SetMaxSpeed(Vexx::kMaxSpeedInSmallGame);
  scene.reactions->Links().SetSaved(kSavedGame, kPlaysSmallGame, 1);
  m_game->animators.resize(m_game->Rules().CountShadows());
  m_game->postures.resize(m_game->animators.size());
  m_game->first = scene.levelCharacters.size();
  std::vector<std::size_t> characters;
  for (std::size_t i = 0; i < m_game->animators.size(); ++i) {
    characters.push_back(scene.levelCharacters.size());
    scene.levelCharacters.push_back({loaded->character, loaded->character.vertices, loaded->textures, {}});
    scene.movements.push_back({std::nullopt, 1, true, {}, std::nullopt}); // Update does it
  }
  m_game->effects = ShadowEffects::Load(files, cache, scene, characters);
}

void SmallGamePart::Update(Scene& scene, float passed) {
  if (!m_game || !scene.vexx || !scene.reactions)
    return;
  constexpr float kDeep = -12;
  auto& [kind, animators, postures, first, points, effects, right] = *m_game;
  auto& vexx = *scene.vexx;
  auto& reactions = *scene.reactions;
  std::visit([&](auto& rules) { UpdateRules(scene, rules, passed); }, kind);
  MiniGame& game = m_game->Rules();
  vexx.play.ClearHitStun(); // CMiniGameReferee::Update
  if (game.StopsVexx())
    vexx.play.HoldAfterRound();
  if (game.TakeDeathOfVexx())
    vexx.play.Lose();
  if (const auto point = game.TakeEndedPoint())
    reactions.Conceal(*point, true); // CStateHold::Update ends it
  if (const auto knock = game.TakeKnock())
    vexx.play.Knock(vexx.settings, knock->source, knock->thrown);
  if (const auto push = game.TakePush())
    vexx.play.Shove(scene.solids, *push);
  if (const auto place = game.TakeReturn()) {
    vexx.play.Put(*place, vexx.play.Get().yaw);
    vexx.play.DropIn();
  }
  else if (vexx.play.Get().position[1] < kDeep) // here he waits; he does not lose a life
    vexx.play.Stay();
  // CRingsGameReferee::PlayerLosesRings / Update: keep player scores in multiplayer.hst items 30..33.
  const std::string file = MiniGame::kValues;
  reactions.Links().SetSaved(file, 30, game.Points().points);
  for (std::size_t i = 0; i < game.CountShadows() && i < 3; ++i)
    reactions.Links().SetSaved(file, 31 + static_cast<int>(i), game.GetShadow(i).points);
  for (std::size_t i = 0; i < animators.size(); ++i) {
    const auto& shadow = game.GetShadow(i);
    auto& placed = scene.levelCharacters[first + i];
    const auto& pose = animators[i].Update(vexx.animations, effects ? effects->Settings() : vexx.settings, shadow.body, passed);
    const Matrix place = PlaceOf(shadow.body);
    postures[i].Update(vexx.settings, shadow.body, animators[i].GetShown().clip, std::nullopt, passed);
    auto bones = postures[i].PoseBones(placed.character, pose, place, scene.solids);
    animators[i].HoldLedge(placed.character, shadow.body, place, bones);
    placed.Move(bones);
    placed.places.clear();
    if (!effects || effects->Shows(i))
      placed.places.push_back(place);
    constexpr float kFallsFor = 1; // the rules let him fall no further
    if (effects)
      effects->Update(scene, i, {shadow.body, animators[i], place, std::move(bones), shadow.outFor > kFallsFor}, {vexx.play.Get().position, right}, passed);
  }

  // It would show where he falls.
  if (const std::size_t disc = FindObject(*scene.links, "VEXXCURSOR"); disc != LinkedLevel::kNone && reactions.Links().Get(disc).IsActive() != game.ShowsDisc())
    reactions.Conceal(disc, !game.ShowsDisc());

  const auto restart = [&](int rounds) { reactions.Links().SetSaved(file, MiniGame::kRounds, rounds); };
  if (const auto result = game.TakeResult()) {
    std::printf("Round over: %s after %d points\n", result->isBest ? "won" : result->isLast ? "lost" : "not won", game.Points().points);
    std::fflush(stdout);
    restart(result->rounds);
    auto values = reactions.Links().Saved();
    values[{file, result->isBest && result->isLastRound ? MiniGame::kHasWon : MiniGame::kRoundIsOver}] = 1;
    reactions.ShareSaved(values);
    if (result->isLast) {
      LinkTrigger trigger;
      trigger.kind = CauseKind::Name;
      trigger.name = "PlayerLost";
      reactions.Tell(game.Referee(), trigger);
    }
  }
  switch (game.TakeNext()) {
  case MiniGame::Next::Round: scene.door = Scene::Door{}; break; // the same level again
  case MiniGame::Next::Heart:
    restart(0);
    if (const std::size_t heart = FindObject(*scene.links, "wraithheart"); heart != LinkedLevel::kNone)
      reactions.Conceal(heart, false);
    break;
  case MiniGame::Next::Nothing: break;
  }
}

void SmallGamePart::PlacePoints(const Vector& vexxPosition, const Mtx view) {
  if (!m_game)
    return;
  m_game->right = {view[0][0], view[0][1], view[0][2]};
  auto& points = m_game->points;
  const MiniGame& game = m_game->Rules();
  points.clear();
  if (!game.ShowsPoints())
    return;
  constexpr float kAbove = 1.25f, kNearest = 0.5f;
  std::array<f32, 7> projection;
  GXGetProjectionv(projection.data());
  const Matrix camera = ToMatrix(view);
  const auto add = [&](const MiniGame::Player& player, const Vector& position) {
    const Vector seen = Transform(camera, {position[0], position[1] + kAbove, position[2]});
    if (player.outFor >= 0 || seen[2] > -kNearest)
      return;
    const float middle = kScreenWidth / 2;
    points.push_back({player.points, middle + projection[1] * seen[0] / -seen[2] * (middle + SideWidth()),
                      kScreenHeight / 2 * (1 - projection[3] * seen[1] / -seen[2])});
  };
  add(game.Points(), vexxPosition);
  for (std::size_t i = 0; i < game.CountShadows(); ++i)
    add(game.GetShadow(i), game.GetShadow(i).body.position);
}

void SmallGamePart::Strike(const Blow& blow) {
  if (m_game)
    m_game->Rules().Strike(blow);
}

void SmallGamePart::HearMessage(std::size_t object, const std::string& message) {
  if (m_game && m_game->Rules().Referee() == object)
    m_game->Rules().Hear(message);
}

} // namespace vexxed
