#include "scene/vexx_effects.hpp"

#include "animation/pose.hpp"
#include "collision/solid_model.hpp"
#include "files/character.hpp"
#include "files/model.hpp"
#include "player/find_water.hpp"
#include "player/vexx_modes.hpp"
#include "scene/assets.hpp"
#include "scene/characters.hpp"
#include "scene/creature_behavior.hpp"
#include "scene/creature_looks.hpp"
#include "scene/creature_things_part.hpp"
#include "scene/draw_scene.hpp"
#include "scene/game_values.hpp"
#include "scene/reactions_part.hpp"
#include "scene/small_game_part.hpp"
#include "scene/stage_part.hpp"
#include "scene/vexx_part.hpp"
#include "video/camera.hpp"
#include "video/material.hpp"
#include "video/picture.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace vexxed {

const std::string kBlastShot = vexxed::CleanFileName("data\\particle\\jinx\\ground_blast\\collision_sphere_explosion.par");

// Reads the effects of what he does before they are needed, so that the game does not stop for a moment later.
void LoadVexxEffects(vexxed::GameFiles& files, TextureCache& cache, Scene& scene) {
  if (!scene.links || !scene.effects)
    return;
  const auto& objects = scene.links->objects;
  const auto found = std::find_if(objects.begin(), objects.end(), [](const auto& object) {
    return object.type && vexxed::SameFileName(object.type->file, "data/actors/jinx/jinx.atr");
  });
  if (found == objects.end())
    return;
  const auto number = static_cast<std::size_t>(found - objects.begin());
  Scene::VexxEffects out{number, vexxed::LinkRunner(nullptr, &found->type->links), {}, {}};
  const auto reader = EffectFiles(files, cache);
  const auto loadFile = [&](const std::string& file) {
    std::string error;
    const auto [place, isNew] = out.numbers.try_emplace(file, vexxed::ParticleLibrary::kNone);
    if (isNew && (place->second = scene.effects->Load(file, reader, error)) == vexxed::ParticleLibrary::kNone)
      std::fprintf(stderr, "WARNING: The effect %s is missing: %s\n", file.c_str(), error.c_str());
  };
  const auto load = [&](const vexxed::Link& link) {
    for (const auto& event : link.events)
      for (const auto& start : vexxed::MakeEffects(*scene.links, number, event))
        loadFile(start.file);
  };
  for (const char* const file : kBlastEffects)
    loadFile(vexxed::CleanFileName(file));
  for (const auto& clip : scene.vexx->settings.clips) {
    if (const auto* const links = found->type->links.FindAnimation(clip.file))
      std::for_each(links->All().begin(), links->All().end(), load);
  }
  for (const auto& link : found->type->links.links.All()) {
    if (link.cause.kind == vexxed::CauseKind::ModeChange || link.cause.kind == vexxed::CauseKind::Name)
      load(link);
  }
  scene.vexxEffects = std::move(out);

  if (!scene.vexx->face)
    return;
  for (const auto& object : objects)
    for (const auto& link : object.links.All())
      for (const auto& event : link.events) {
        const std::string name = event.kind == vexxed::EventKind::MorphExpression ? vexxed::CleanFileName(event.parameters.Text("n")) : "";
        const auto file = found->type->expressions.find(name);
        if (name.empty() || file == found->type->expressions.end() || scene.expressionsOfLinks.contains(name))
          continue;
        const auto clip = LoadFaceClip(files, *scene.vexx->face, {{}, {{file->second, 0, 1, 1, 1, 1}}});
        if (!clip.cues.empty())
          scene.expressionsOfLinks.emplace(name, clip.cues[0]);
      }
}

// Creatures and objects feel a blow of Vexx.
void StrikeAll(Scene& scene, const vexxed::Blow& blow) {
  if (scene.creatures)
    scene.creatures->all.Strike(blow);
  if (scene.reactions)
    scene.reactions->Feel({blow.from, blow.to, blow.radius, static_cast<int>(blow.kind), blow.number, blow.damage,
                           vexxed::LevelLinks::OtherOf(scene.vexxEffects->object), blow.back, blow.up, scene.vexx->play.Get().Forward(),
                           blow.way == vexxed::Blow::Way::FromPoint});
  scene.smallGame.Strike(blow);
}

// Starts them at their moments, and lets them move with his bones.
class VexxEffectHost : public vexxed::LinkHost {
public:
  explicit VexxEffectHost(Scene& scene) : m_scene(scene) {}

  void Update(float passed) {
    auto& effects = *m_scene.vexxEffects;
    const auto& [clip, before, now] = m_scene.vexx->animator.GetShown();
    auto& world = m_scene.effects->World();
    const auto& play = m_scene.vexx->play;
    if (!play.Changes().empty()) {
      for (const auto& [start, handle] : effects.playing) {
        if (start.endsWithMode)
          world.Remove(handle);
      }
    }
    std::erase_if(effects.playing, [&](const auto& playing) { return !world.Exists(playing.handle); });
    for (const auto& [start, handle] : effects.playing)
      world.Move(handle, Place(start));
    effects.lasting.Update(passed, [&](const vexxed::Blow& blow) { StrikeAll(m_scene, blow); });
    effects.runner.Advance(passed, *this);
    if (const int stabs = play.Get().Stabs(); std::exchange(effects.stabs, stabs) != stabs && stabs > 1) { // each is an attack of its own
      ++effects.attack;
      effects.blow.reset();
      effects.lasting.Clear();
    }
    for (const auto& [from, to, onGround] : play.Changes()) {
      ++effects.attack;
      effects.blow.reset();
      effects.lasting.Clear(); // CPlayerObject::SetMode
      vexxed::LinkTrigger change;
      change.kind = vexxed::CauseKind::ModeChange;
      change.previousName = vexxed::ModeName(from);
      change.name = vexxed::ModeName(to);
      effects.runner.Handle(change, *this);
      if (m_scene.reactions)
        m_scene.reactions->ChangeVexxMode(change.previousName, change.name);
    }
    LosePowers();
    // Punch3AltChargeHoldAdvance: once the smash will be strong
    const float charged = effects.charging;
    effects.charging = clip == vexxed::Clip::ChargeHold ? charged + passed : 0;
    const float least = m_scene.vexx->settings.leastCharge;
    if (charged < least && effects.charging >= least)
      Name("Punch3AltFullCharge");
    // The jumps are a pose of only two pictures, over and over. Their effects must not start 30 times a second.
    const bool isPose = m_scene.vexx->animations[static_cast<std::size_t>(clip)].frames <= 2;
    if (!isPose || clip != effects.clip)
      effects.runner.AdvanceAnimation(m_scene.vexx->settings.Get(clip).file, before, std::max(now, before + 0.0001f * isPose), *this);
    effects.clip = clip;
  }

  void Happen(const vexxed::LinkEvent& event, std::uint32_t) override {
    if (event.kind == vexxed::EventKind::Name)
      return Name(event.parameters.Text("name"));
    if (event.kind == vexxed::EventKind::VexxDamage)
      return Strike(event.parameters);
    if (event.kind == vexxed::EventKind::ScreenShake)
      return m_scene.shakes.Start(event.parameters, m_scene.vexx->play.Get().position, AnyNumber);
    if (event.kind == vexxed::EventKind::Rumble)
      return m_scene.rumble.Start(event.parameters, {}, {});
    // His powers have the first two. `Set` is in his attacks: for a moment of each slash and of the uppercut nothing can hurt him (8192).
    if (event.kind == vexxed::EventKind::History || event.kind == vexxed::EventKind::Countdown || event.kind == vexxed::EventKind::Set) {
      if (m_scene.reactions)
        m_scene.reactions->HappenToVexx(event);
      return;
    }
    if (event.kind == vexxed::EventKind::ChangeChannel)
      return ScaleSpeed(event.parameters);
    auto& effects = *m_scene.vexxEffects;
    for (const auto& start : vexxed::MakeEffects(*m_scene.links, effects.object, event)) {
      const auto number = effects.numbers.find(start.file);
      if (start.target != effects.object || number == effects.numbers.end() || number->second == vexxed::ParticleLibrary::kNone)
        continue;
      const auto handle = m_scene.effects->Start(number->second, Place(start), start.MustMove(), FindPoint(), effects.object);
      if (start.takesSpeed && m_scene.vexx)
        m_scene.effects->World().Push(handle, m_scene.vexx->play.Get().velocity);
      if (start.file == kBlastShot) {
        const vexxed::Matrix place = Place(start);
        effects.blast.Start({place[0][3], place[1][3], place[2][3]});
        m_scene.effects->World().IgnoreLinks(handle);
      }
      if (start.MustMove())
        effects.playing.push_back({start, handle});
    }
  }
  std::optional<bool> Holds(const vexxed::LinkCondition& condition, std::uint32_t) override {
    const auto& values = condition.parameters;
    if (condition.kind == vexxed::ConditionKind::Mode)
      return vexxed::SameName(values.Text("m"), Mode()) == (values.Integer("c") == 0);
    if (condition.kind == vexxed::ConditionKind::Ground) {
      const vexxed::Vexx& vexx = m_scene.vexx->play.Get();
      const auto isWater = [this](const vexxed::Vector& place) { return m_scene.solids.FindWater(place) != nullptr; };
      return vexxed::LevelLinks::TouchFits(values, vexxed::LevelLinks::Touches(vexx.onGround, vexx.position, isWater));
    }
    return StartsInNewGame({condition}, vexxed::LinkCause::Rule::All);
  }
  std::string_view Mode() const override { return vexxed::ModeName(m_scene.vexx->play.Get().action); }
  float Random(float low, float high) override { return AnyNumber(low, high); }

  // Where his hot point with this name is
  static std::optional<vexxed::Matrix> PlaceNamed(const Scene& scene, std::string_view name) {
    const auto& points = scene.links->objects[scene.vexxEffects->object].type->hotPoints;
    const auto found = std::find_if(points.begin(), points.end(), [&](const auto& point) { return vexxed::SameName(point.name, name); });
    return found == points.end() ? std::nullopt : std::optional(PlacePoint(scene, static_cast<std::size_t>(found - points.begin())));
  }

private:
  // CLinkEventToChangeChannel: he loses a part of his speed over the ground whenever a fall ends. What the other links do to his speed
  // in his attacks is in Vexx.
  void ScaleSpeed(const vexxed::LinkParameters& values) {
    constexpr int kMultiply = 2, kSpeedX = 18; // in the file, channels count from 0
    const int axis = values.Integer("tach") - kSpeedX;
    if (values.Integer("app") != kMultiply || axis < 0 || axis > 2 || values.Number("time") != 0)
      return;
    vexxed::Vector speed = m_scene.vexx->play.Get().velocity;
    speed[static_cast<std::size_t>(axis)] *= static_cast<float>(values.Number("v"));
    m_scene.vexx->play.SetSpeed(speed);
  }
  // CJinxAttackEvent and ApplyPlayerAttack in PlayerAttack.cpp: the blows of one attack follow each other, and what is between
  // them is hit, too.
  void Strike(const vexxed::LinkParameters& values) {
    auto& last = m_scene.vexxEffects->blow;
    const auto number = [&](const char* name) { return static_cast<float>(values.Number(name)); };
    const auto point = static_cast<std::size_t>(std::max(values.Integer("hpx"), 0));
    const auto& points = m_scene.links->objects[m_scene.vexxEffects->object].type->hotPoints;
    // Nearly all blows have a place of their own, measured from him. They stay there for a moment. Only the others go with his hand.
    const vexxed::Vector own = {number("dx"), number("dy"), number("dz")};
    const bool hasPlace = own != vexxed::Vector{};
    const vexxed::Matrix body = PlaceVexx(m_scene), place = !hasPlace && point < points.size() ? PlacePoint(m_scene, point) : body;
    vexxed::Blow blow;
    constexpr int kKinds = static_cast<int>(vexxed::AttackKind::Count) - 1;
    blow.kind = static_cast<vexxed::AttackKind>(std::clamp(values.Integer("type"), 0, kKinds - 1) + 1);
    blow.way = static_cast<vexxed::Blow::Way>(std::clamp(values.Integer("cnd"), 0, 3));
    blow.damage = number("d");
    constexpr float kUsualRadius = 0.5f;
    blow.radius = number("radi") != 0 ? number("radi") : kUsualRadius;
    blow.back = number("cbb");
    blow.up = number("cbu");
    blow.to = hasPlace ? vexxed::Transform(body, own) : vexxed::Vector{place[0][3], place[1][3], place[2][3]};
    blow.from = last && !hasPlace ? last->to : blow.to;
    blow.number = m_scene.vexxEffects->attack;
    StrikeAll(m_scene, blow);
    m_scene.vexxEffects->lasting.Remember(blow, number("t"), m_scene.vexx->play.Get().position, m_scene.vexx->play.Get().yaw);
    if (!hasPlace) {
      last = blow;
      return;
    }
    const float wallRadius = number("ocr");
    if (wallRadius > 0)
      HitWalls(blow, wallRadius);
    m_scene.vexxEffects->lasting.Add(blow, number("t"), wallRadius != 0);
  }
  // Walls stop his claws: they throw him back a little, and there are sparks.
  void HitWalls(const vexxed::Blow& blow, float radius) {
    auto& play = m_scene.vexx->play;
    const vexxed::Vector start = m_scene.vexxEffects->lasting.LastWallCheck().value_or(play.Get().position);
    vexxed::Vector way = blow.to;
    for (std::size_t i = 0; i < 3; ++i)
      way[i] -= start[i];
    if (!m_scene.reactions || !m_scene.reactions->StopsBlow(start, way, radius))
      return;
    play.BounceBack({});
    vexxed::LinkTrigger trigger;
    trigger.kind = vexxed::CauseKind::HitByVexx;
    trigger.number = static_cast<int>(blow.kind);
    constexpr std::uint32_t kNoDamage = 2, kNoCreature = 8, kWall = 16;
    trigger.bits = kNoDamage | kNoCreature | kWall;
    m_scene.reactions->Tell(m_scene.vexxEffects->object, trigger);
  }
  // The saved values 49 to 51 tell the level which power he has. The links that begin a power set them. Those of the modes in which it
  // ends set them back; the port has no such modes, because he can move at once (LoseStonePowerupSetup and the others).
  void LosePowers() {
    using Vexx = vexxed::Vexx;
    struct Kept { int item; Vexx::Power power; Vexx::Action begin; std::string_view end; };
    static constexpr Kept kAll[] = {{49, Vexx::Power::Stone, Vexx::Action::GetStone, "lose_stone_powerup"},
                                    {50, Vexx::Power::Swim, Vexx::Action::GetSwim, "lose_swim_powerup"},
                                    {51, Vexx::Power::Glide, Vexx::Action::GetGlide, "lose_glide_powerup"}};
    const Vexx& vexx = m_scene.vexx->play.Get();
    if (m_scene.vexx->play.TakeLostGlide())
      m_scene.time.Stop();
    for (const auto& [item, power, begin, end] : kAll) {
      if (!m_scene.reactions || vexx.power == power || vexx.action == begin || m_scene.reactions->Links().Saved("data\\history\\game.hst", item) == 0)
        continue;
      vexxed::LinkTrigger change;
      change.kind = vexxed::CauseKind::ModeChange;
      change.name = end;
      m_scene.vexxEffects->runner.Handle(change, *this);
    }
  }
  void Name(std::string_view name) {
    vexxed::LinkTrigger trigger;
    trigger.kind = vexxed::CauseKind::Name;
    trigger.name = name;
    m_scene.vexxEffects->runner.Handle(trigger, *this);
  }
  static vexxed::Matrix PlaceVexx(const Scene& scene) {
    vexxed::Matrix down = vexxed::kNoChange;
    down[1][3] = -scene.links->objects[scene.vexxEffects->object].type->ground; // the hot points are measured from his middle, and Play::Place from the ground
    return vexxed::Multiply(scene.vexx->play.Place(), down);
  }
  static vexxed::Matrix PlacePoint(const Scene& scene, std::size_t hotPoint) {
    return vexxed::PlaceHotPoint(*scene.links->objects[scene.vexxEffects->object].type, hotPoint, PlaceVexx(scene),
                                 &scene.levelCharacters[scene.vexx->number].character, scene.vexxEffects->bones);
  }
  vexxed::Matrix Place(const vexxed::EffectStart& start) const {
    const auto object = PlaceVexx(m_scene);
    if (start.hotPoint < 0)
      return vexxed::PlaceEffect(start, object, nullptr);
    const auto point = PlacePoint(m_scene, static_cast<std::size_t>(start.hotPoint));
    return vexxed::PlaceEffect(start, object, &point);
  }
  // It lives longer than this object, but not longer than the scene.
  vexxed::ParticleWorld::FindPoint FindPoint() const {
    return [&scene = m_scene](const std::string& name) -> std::optional<vexxed::Vector> {
      const auto& points = scene.links->objects[scene.vexxEffects->object].type->hotPoints;
      const auto found = std::find_if(points.begin(), points.end(), [&](const auto& point) { return vexxed::SameName(point.name, name); });
      if (found == points.end())
        return std::nullopt;
      const vexxed::Matrix place = PlacePoint(scene, static_cast<std::size_t>(found - points.begin()));
      return vexxed::Vector{place[0][3], place[1][3], place[2][3]};
    };
  }

  Scene& m_scene;
};

void UpdateVexxEffects(Scene& scene, float passed) { VexxEffectHost(scene).Update(passed); }

std::optional<Matrix> VexxHotPointPlace(const Scene& scene, std::string_view name) {
  return VexxEffectHost::PlaceNamed(scene, name);
}

} // namespace vexxed
