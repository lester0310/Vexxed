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

// CDamageBehaviour::Apply: hurts creatures and destructible objects in regions or touching solid damaging objects.
void LevelLinks::HurtObjects(Harm& harm, float amount) {
  if (amount <= 0 || harm.untilNext > 0)
    return;
  if (!m_damageableReady) {
    m_damageableReady = true;
    m_damageable.clear();
    for (std::size_t i = 1; i < m_objects.size(); ++i) {
      const auto& def = m_level.objects[i];
      if (def.type->creature || m_objects[i].state.health > 0 || def.health.value_or(def.type->health) > 0)
        m_damageable.push_back(i);
    }
  }
  const bool isRegion = harm.region != kNone;
  const State& sourceState = m_objects[harm.object].state;
  const float sourceRadius = std::max({m_level.objects[harm.object].type->hitRadius, m_level.objects[harm.object].type->fallRadius,
                                       vector_math::Length(m_level.objects[harm.object].type->size) * 0.5f, 0.5f});
  for (std::size_t idx = 0; idx < m_damageable.size() && harm.untilNext <= 0; ++idx) {
    const std::size_t i = m_damageable[idx];
    if (i == harm.object || i == m_vexx.object)
      continue;
    const auto& def = m_level.objects[i];
    const auto& type = *def.type;
    const State& state = m_objects[i].state;
    const std::uint32_t kinds = def.kinds.value_or(type.kinds);
    if ((kinds & harm.settings->targets) == 0 || !state.IsActive())
      continue;
    const bool hits = isRegion ? Contains(m_regions[harm.region], state.position, 0)
                               : vector_math::Length(vector_math::operator-(state.position, sourceState.position)) <= sourceRadius + std::max(type.hitRadius, 0.5f);
    if (!hits)
      continue;
    if (type.creature) {
      m_output->HurtCreature(i, amount);
      harm.untilNext = harm.settings->pause;
    } else if (state.health > 0 || def.health.value_or(type.health) > 0) {
      if (DamageObject(i, amount, *m_output, harm.object))
        harm.untilNext = harm.settings->pause;
    }
  }
}

// CDamageBehaviour::Apply. As with Vexx, one pause counts for all.
void LevelLinks::HurtCreatures(Harm& harm, float amount) { HurtObjects(harm, amount); }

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
    if (!state.IsActive() || !Harms(harm.object) || (isRegion && !state.isOn)) // a region that is off knows nobody inside
      continue;
    const float amount = harm.settings->touch * (harm.settings->isPerSecond ? seconds : 1);
    if (harm.settings->targets != 0 && (harm.settings->HurtsCreatures() || (harm.settings->targets & ~8u) != 0))
      HurtObjects(harm, amount);
    if (!touches)
      continue;
    if (isRegion && isNew)
      HurtVexx(harm, harm.settings->entry);
    HurtVexx(harm, amount);
  }
}

bool LevelLinks::Bounces(std::size_t object) const {
  const std::int8_t set = m_objects[object].state.bounces;
  return set < 0 ? m_level.objects[object].bounces : set != 0;
}

bool LevelLinks::Harms(std::size_t object) const {
  const std::int8_t set = m_objects[object].state.harms;
  return set < 0 ? m_level.objects[object].harms : set != 0;
}

// The event "Set"
void LevelLinks::SwitchWorks(State& state, std::uint32_t on, std::uint32_t off) {
  if ((on | off) & 1)
    state.bounces = (off & 1) == 0;
  if ((on | off) & 2)
    state.harms = (off & 2) == 0;
}

} // namespace vexxed
