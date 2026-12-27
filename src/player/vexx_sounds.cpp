#include "vexx_sounds.hpp"

namespace vexxed {
namespace {

using Action = Vexx::Action;

constexpr int kVoice = 2, kGlove = 3; // slots
constexpr int kLand = 570, kSlide = 1760, kScuff = 1138, kHardLanding = 5862;

// The links of the cause ModeChange in his settings, jinx.atr. They are written here and not read, because their
// conditions need more of the game than there is yet. The sounds that belong to his animations are read:
// VexxSettings::Animation has them.
constexpr struct {
  Action action;
  VexxSound sound;
} kStarts[] = {
    {Action::DoubleJump, {5859, 0, kVoice, false, 1}},
    {Action::DoubleJump, {248, 0, 0, false, 1}},
    {Action::DoubleJump, {230, 0, kGlove, false, 0.5f}},
    {Action::HighJump, {231, 0, kGlove, false, 1}},
    {Action::WallJump, {5842, 0, kVoice, false, 1}},
    {Action::WallJump, {248, 0, 0, false, 1}},
    {Action::Skid, {kScuff, 0, 0, true, 1}},
    {Action::Slide, {kScuff, 0, 0, true, 1}},
    {Action::CrouchedSkid, {976, 0, 0, true, 1}},
    {Action::LandSplat, {5864, 0, kVoice, false, 1}},
    {Action::LandSplat, {85, 0, 0, true, 1}},
};

bool IsSliding(Action action) { return action == Action::Slide || action == Action::CrouchedSkid; }
bool IsFalling(Action action) { return action == Action::Fall || action == Action::WallJumpFall; }

} // namespace

VexxSounds::Output VexxSounds::Output::To(SoundPlayer& player) {
  return {[&player](int number, const SoundPlayer::Options& options) { return player.Play(number, options); },
          [&player](SoundPlayer::Playing playing, float fade) { player.Stop(playing, fade); }};
}

std::vector<int> VexxSounds::Numbers(const VexxSettings& settings) {
  std::vector<int> numbers = {kLand, kSlide, kHardLanding};
  for (const auto& start : kStarts)
    numbers.push_back(start.sound.number);
  for (const auto& clip : settings.clips) {
    for (const VexxSound& sound : clip.sounds)
      numbers.push_back(sound.number);
  }
  return numbers;
}

void VexxSounds::Start(const VexxSound& sound, std::uint32_t groundTypes, const Output& output) {
  SoundPlayer::Options options;
  options.volume = sound.volume;
  if (m_isHeld && sound.slot >= 1 && sound.slot <= 5) // HandlePlayedSound
    options.pitch = sound.slot == 2 ? -600.0f : -1800.0f;
  if (sound.onGround)
    options.ground = GroundSound(groundTypes);
  if (sound.slot != 0) {
    if (const auto last = m_slots.find(sound.slot); last != m_slots.end())
      output.stop(last->second, 0);
  }
  const auto playing = output.play(sound.number, options);
  if (sound.slot != 0)
    m_slots[sound.slot] = playing;
}

void VexxSounds::Update(const Play& play, const VexxAnimator& animator, const Output& output) {
  const std::uint32_t ground = play.Get().TouchedTypes();
  m_isHeld = play.IsHeld();
  for (const auto& [from, to, onGround] : play.Changes()) {
    if (IsFalling(from) && onGround)
      Start({kLand, 0, 0, true, 1}, ground, output);
    if (IsSliding(from))
      Start({kScuff, 0, 0, true, 1}, ground, output);
    for (const auto& start : kStarts) {
      if (start.action == to)
        Start(start.sound, ground, output);
    }
    if (to == Action::LandHard) {
      if (m_groansNext)
        Start({kHardLanding, 0, kVoice, false, 1}, ground, output);
      m_groansNext = !m_groansNext;
    }
  }
  for (const VexxSound& sound : animator.Sounds())
    Start(sound, ground, output);

  // This one repeats. What he does now decides, and not the changes: he can also start again at another place.
  const Action action = play.Get().action;
  if (IsSliding(action) && m_sliding == 0) {
    SoundPlayer::Options options;
    options.ground = GroundSound(ground);
    m_sliding = output.play(kSlide, options);
  } else if (!IsSliding(action) && m_sliding != 0) {
    output.stop(m_sliding, m_wasSlope ? 0.25f : 0.2f);
    m_sliding = 0;
  }
  m_wasSlope = action == Action::Slide || (m_wasSlope && !IsSliding(action));
}

} // namespace vexxed
