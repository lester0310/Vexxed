// The part of LevelLinks for objects that hurt Vexx when he touches them or comes into them, and for regions that hurt creatures.
#include "level_links.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

void HarmSettings::Apply(const TextPart& settings) {
  const auto read = [&](const char* name, double now) {
    const TextPart* part = settings.Find(name);
    const double number = part ? part->Number() : now;
    return std::isfinite(number) ? std::clamp(number, -1e6, 4e9) : 0;
  };
  targets = static_cast<std::uint32_t>(std::max(read("ad_ty", targets), 0.0));
  touch = static_cast<float>(read("ad_td", touch));
  entry = static_cast<float>(read("ad_ed", entry));
  isPerSecond = read("ad_ti", isPerSecond) != 0;
  pause = static_cast<float>(read("ad_rt", pause));
  const double number = read("ad_dk", static_cast<int>(kind));
  kind = number >= 0 && number <= static_cast<int>(HarmKind::Shock) ? static_cast<HarmKind>(static_cast<int>(number)) : HarmKind::Usual;
}

void LevelLinks::HurtVexx(Harm& harm, float amount) {
  if (amount == 0 || harm.untilNext > 0 || !harm.settings->HurtsVexx())
    return;
  if (amount < 0)
    m_output->Heal(-amount);
  else if (!m_output->HurtVexx(harm.object, amount, harm.settings->kind))
    return; // he could not be hurt just now
  harm.untilNext = harm.settings->pause;
}

// CDamageBehaviour::Apply. As with Vexx, one pause counts for all.
void LevelLinks::HurtCreatures(Harm& harm, float amount) {
  const Region& region = m_regions[harm.region];
  for (std::size_t i = 0; i < m_objects.size() && harm.untilNext <= 0; ++i) {
    const auto& type = *m_level.objects[i].type;
    const State& state = m_objects[i].state;
    if (!type.creature || (type.kinds & harm.settings->targets) == 0 || !state.IsActive() || !Contains(region, state.position, 0))
      continue;
    m_output->HurtCreature(i, amount);
    harm.untilNext = harm.settings->pause;
  }
}

// In regions he is hurt when he comes in, and then all the time; by other things when he touches them.
void LevelLinks::UpdateHarms(float seconds) {
  if (m_vexx.burning) { // CMaterial::Apply2
    const auto& [object, damage, kind] = *m_vexx.burning;
    if (damage < 0)
      m_output->Heal(-damage * seconds);
    else
      m_output->HurtVexx(object, damage * seconds, kind);
  }
  for (Harm& harm : m_harms) {
    harm.untilNext = std::max(harm.untilNext - seconds, 0.0f);
    const State& state = m_objects[harm.object].state;
    const bool isRegion = harm.region != kNone;
    const bool touches = isRegion ? m_regions[harm.region].isInside :
        std::any_of(m_vexx.touches.begin(), m_vexx.touches.end(), [&](const Touch& touch) { return touch.object == harm.object; });
    const bool isNew = touches && !harm.isTouched;
    harm.isTouched = touches;
    if (!state.IsActive() || !state.isOn)
      continue;
    const float amount = harm.settings->touch * (harm.settings->isPerSecond ? seconds : 1);
    if (isRegion && harm.settings->HurtsCreatures())
      HurtCreatures(harm, amount);
    if (!touches)
      continue;
    if (isRegion && isNew)
      HurtVexx(harm, harm.settings->entry);
    HurtVexx(harm, amount);
  }
}

} // namespace vexxed
