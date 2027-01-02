#include "scene/shadow_effects.hpp"

#include "files/compiled_text.hpp"
#include "player/vexx_modes.hpp"
#include "scene/assets.hpp"
#include "scene/game_values.hpp"
#include "scene/scene.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

// The causes besides the moments of animations. What is not here needs a power, water, or a blow: between players, no link of a blow
// fits, because the shadows are no creatures (CPlayerAttack::ApplyPlayerAttack).
bool IsUsed(CauseKind kind) { return kind == CauseKind::ModeChange || kind == CauseKind::Name || kind == CauseKind::Died; }

Matrix PlacePoint(const LinkedLevel::Type& type, std::size_t point, const Matrix& place, const Character& character, const std::vector<Matrix>& bones) {
  Matrix down = kNoChange;
  down[1][3] = -type.ground; // as in VexxEffectHost: hot points are measured from his middle
  return PlaceHotPoint(type, point, Multiply(place, down), &character, bones);
}

} // namespace

// Does what their links say. The hot points are those of Vexx: both files have the same.
class ShadowEffects::Host : public LinkHost {
public:
  Host(ShadowEffects& all, Scene& scene, std::shared_ptr<One> shadow, const Vexx& body, const Listener& listener)
      : m_all(all), m_scene(scene), m_shadow(std::move(shadow)), m_body(body), m_listener(listener), m_object(scene.vexxEffects->object) {}

  void Tell(CauseKind kind, std::string_view name = {}, std::string_view before = {}) {
    LinkTrigger trigger;
    trigger.kind = kind;
    trigger.name = name;
    trigger.previousName = before;
    m_shadow->runner.Handle(trigger, *this);
  }

  void Animate(const VexxAnimator::Shown& shown) {
    // As for Vexx: a jump is a pose of only two pictures, over and over, and its effects must not start each time.
    const bool isPose = m_scene.vexx->animations[static_cast<std::size_t>(shown.clip)].frames <= 2;
    if (isPose && shown.clip == m_shadow->clip)
      return;
    m_isAnimating = true;
    m_shadow->runner.AdvanceAnimation(m_all.m_settings.Get(shown.clip).file, shown.before, std::max(shown.now, shown.before + 0.0001f * isPose), *this);
    m_isAnimating = false;
  }

  void Play(const VexxSound& sound) {
    if (!m_scene.sounds || sound.number <= 0)
      return;
    auto& player = m_scene.sounds->player;
    SoundPlayer::Options options;
    options.volume = sound.volume;
    options.ground = sound.onGround ? GroundSound(m_body.TouchedTypes()) : sound.ground;
    options.groundModifier = sound.groundModifier;
    options.place = m_listener.Hear(m_body.position);
    if (sound.slot == 0) {
      player.Play(sound.number, options);
      return;
    }
    auto& playing = m_shadow->slots[sound.slot];
    player.Stop(playing, 0);
    playing = player.Play(sound.number, options);
  }

  void Happen(const LinkEvent& event, std::uint32_t) override {
    switch (event.kind) {
    case EventKind::Name: return Tell(CauseKind::Name, event.parameters.Text("name"));
    case EventKind::PlaySound: return m_isAnimating ? void() : HearSound(event); // VexxAnimator finds those of the animations
    case EventKind::ScreenShake: return m_scene.shakes.Start(event.parameters, m_body.position, AnyNumber);
    case EventKind::SpawnParticle: return StartEffects(event);
    case EventKind::Hide: m_shadow->isHidden = true; return EndEffects();
    default: return; // his blows and his speed are in the rules and in Vexx; the saved values are only for Vexx himself
    }
  }

  std::optional<bool> Holds(const LinkCondition& condition, std::uint32_t) override {
    const auto& values = condition.parameters;
    if (condition.kind == ConditionKind::Mode)
      return SameName(values.Text("m"), Mode()) == (values.Integer("c") == 0);
    if (condition.kind == ConditionKind::Ground) {
      const auto isWater = [this](const Vector& place) { return m_scene.solids.FindWater(place) != nullptr; };
      return LevelLinks::TouchFits(values, LevelLinks::Touches(m_body.onGround, m_body.position, isWater));
    }
    return StartsInNewGame({condition}, LinkCause::Rule::All);
  }
  std::string_view Mode() const override { return ModeName(m_body.action); }
  float Random(float low, float high) override { return AnyNumber(low, high); }

  // Those that follow him go on, or end with what he did.
  void MoveEffects(bool hasChanged) {
    auto& world = m_scene.effects->World();
    std::erase_if(m_shadow->playing, [&](const One::Playing& one) {
      if (hasChanged && one.start.endsWithMode)
        world.Remove(one.handle);
      else if (world.Exists(one.handle))
        world.Move(one.handle, Place(one.start));
      return !world.Exists(one.handle);
    });
  }

  void EndEffects() {
    for (const auto& one : m_shadow->playing)
      m_scene.effects->World().Remove(one.handle);
    m_shadow->playing.clear();
  }

private:
  void HearSound(const LinkEvent& event) {
    constexpr std::uint32_t kPlays = 1, kStops = 2, kOnGround = 4;
    const auto& values = event.parameters;
    const int slot = values.Integer("sc");
    if ((values.Bits("a") & kStops) != 0 && m_scene.sounds && slot != 0)
      m_scene.sounds->player.Stop(std::exchange(m_shadow->slots[slot], 0), 0);
    if ((values.Bits("a") & kPlays) != 0)
      Play({LevelSounds::NumberOf(event), 0, slot, (values.Bits("f") & kOnGround) != 0, 1});
  }

  void StartEffects(const LinkEvent& event) {
    for (const auto& start : MakeEffects(*m_scene.links, m_object, event)) {
      const auto number = m_all.m_numbers.find(start.file);
      if (start.target != m_object || number == m_all.m_numbers.end() || number->second == ParticleLibrary::kNone)
        continue;
      const auto handle = m_scene.effects->Start(number->second, Place(start), start.MustMove(), FindPoint());
      if (start.takesSpeed)
        m_scene.effects->World().Push(handle, m_body.velocity);
      if (start.MustMove())
        m_shadow->playing.push_back({start, handle});
    }
  }

  Matrix Place(const EffectStart& start) const {
    const auto& type = *m_scene.links->objects[m_object].type;
    Matrix down = kNoChange;
    down[1][3] = -type.ground;
    const Matrix object = Multiply(m_shadow->place, down);
    if (start.hotPoint < 0)
      return PlaceEffect(start, object, nullptr);
    const Matrix point = PlacePoint(type, static_cast<std::size_t>(start.hotPoint), m_shadow->place, m_scene.levelCharacters[m_shadow->character].character, m_shadow->bones);
    return PlaceEffect(start, object, &point);
  }

  // It lives longer than this object, but not longer than the scene.
  ParticleWorld::FindPoint FindPoint() const {
    return [&scene = m_scene, shadow = m_shadow, object = m_object](const std::string& name) -> std::optional<Vector> {
      const auto& type = *scene.links->objects[object].type;
      const auto found = std::find_if(type.hotPoints.begin(), type.hotPoints.end(), [&](const auto& point) { return SameName(point.name, name); });
      if (found == type.hotPoints.end())
        return std::nullopt;
      const Matrix place = PlacePoint(type, static_cast<std::size_t>(found - type.hotPoints.begin()), shadow->place, scene.levelCharacters[shadow->character].character, shadow->bones);
      return Vector{place[0][3], place[1][3], place[2][3]};
    };
  }

  ShadowEffects& m_all;
  Scene& m_scene;
  std::shared_ptr<One> m_shadow;
  const Vexx& m_body;
  const Listener& m_listener;
  std::size_t m_object; // Vexx in `links`
  bool m_isAnimating = false;
};

std::optional<ShadowEffects> ShadowEffects::Load(GameFiles& files, std::map<std::string, Film>& cache, Scene& scene, const std::vector<std::size_t>& characters) {
  if (!scene.links || !scene.effects || !scene.vexx || !scene.vexxEffects)
    return std::nullopt;
  std::string error;
  const auto data = files.Read("data\\actors\\jinx\\minigameshadowvexx\\minigameshadowvexx.atr", error);
  const auto parts = data ? ParseCompiledText(*data, error) : std::nullopt;
  if (!parts) {
    std::fprintf(stderr, "WARNING: The shadows have no effects and no sounds: %s\n", error.c_str());
    return std::nullopt;
  }
  ShadowEffects out;
  out.m_links = std::make_shared<const TypeLinks>(ReadTypeLinks(*parts));
  out.m_settings = scene.vexx->settings;
  out.m_settings.TakeSounds(*parts);

  const auto reader = EffectFiles(files, cache);
  const auto load = [&](const Link& link) {
    for (const auto& event : link.events)
      for (const auto& start : MakeEffects(*scene.links, scene.vexxEffects->object, event)) {
        const auto [place, isNew] = out.m_numbers.try_emplace(start.file, ParticleLibrary::kNone);
        if (isNew && (place->second = scene.effects->Load(start.file, reader, error)) == ParticleLibrary::kNone)
          std::fprintf(stderr, "WARNING: The effect %s is missing: %s\n", start.file.c_str(), error.c_str());
      }
  };
  for (const auto& clip : out.m_settings.clips)
    if (const auto* const links = out.m_links->FindAnimation(clip.file))
      std::for_each(links->All().begin(), links->All().end(), load);
  for (const auto& link : out.m_links->links.All())
    if (IsUsed(link.cause.kind))
      load(link);
  for (const std::size_t character : characters)
    out.m_shadows.push_back(std::make_shared<One>(character, *out.m_links));
  return out;
}

std::vector<int> ShadowEffects::SoundNumbers() const {
  std::vector<int> numbers;
  for (const auto& clip : m_settings.clips)
    for (const auto& sound : clip.sounds)
      numbers.push_back(sound.number);
  for (const auto& link : m_links->links.All())
    if (IsUsed(link.cause.kind))
      for (const auto& event : link.events)
        if (const int number = LevelSounds::NumberOf(event); number != 0)
          numbers.push_back(number);
  return numbers;
}

void ShadowEffects::Update(Scene& scene, std::size_t shadow, Moment moment, const Listener& listener, float passed) {
  const auto& one = m_shadows[shadow];
  one->place = moment.place;
  one->bones = std::move(moment.bones);
  Host host(*this, scene, one, moment.body, listener);
  const Vexx::Action before = std::exchange(one->action, moment.body.action);
  if (moment.isAway) {
    host.EndEffects();
    return;
  }
  const bool hasChanged = before != moment.body.action;
  host.MoveEffects(hasChanged);
  one->runner.Advance(passed, host);
  if (hasChanged) {
    host.Tell(CauseKind::ModeChange, ModeName(moment.body.action), ModeName(before));
    if (moment.body.IsDying()) // CPlayerObject::HandleDeath, at the start of it. After 3 seconds his links let him explode, and hide him.
      host.Tell(CauseKind::Died);
    else
      one->isHidden = false;
  }
  if (one->isHidden)
    return;
  for (const VexxSound& sound : moment.animator.Sounds())
    host.Play(sound);
  const auto& shown = moment.animator.GetShown();
  host.Animate(shown);
  one->clip = shown.clip;
}

} // namespace vexxed
