// The powers that Vexx gets at some places for a short time: he is made of stone, has wings, or swims like a fish. They follow
// GetPowerupSetup, LosePowerupAdvance, GivePowerup and LoseCurrentPowerup in PlayerObject.cpp of Vexx Decompiled, and the
// functions named below. See docs/notes/powers.md.
#include "vexx.hpp"

#include "files/links.hpp"
#include "player/vexx_body.hpp"

namespace vexxed {

using namespace vexx_body;

void Vexx::ChangePower(std::string_view mode) {
  if (IsDying() || action == Action::Celebrate)
    return;
  const bool isGlide = SameName(mode, "get_glide_powerup"), isStone = SameName(mode, "get_stone_powerup");
  if (isGlide || isStone || SameName(mode, "get_swim_powerup")) {
    LosePower();
    m_wall.reset();
    velocity = {};
    lean = bank = bob = 0;
    return Change(isGlide ? Action::GetGlide : isStone ? Action::GetStone : Action::GetSwim);
  }
  if (SameName(mode, "lose_powerup"))
    return LosePower();
  if (IsGettingPower() && (SameName(mode, "idle") || SameName(mode, "fall")))
    Change(onGround && SameName(mode, "idle") ? Action::Idle : Action::Fall);
}

void Vexx::LosePower() {
  if (IsGettingPower())
    Change(Action::Fall);
  const Power before = power;
  power = Power::None;
  if (before == Power::None || IsDying() || IsSuffering() || IsSwimming())
    return;
  lean = bank = 0;
  Change(onGround ? Action::Idle : Action::Fall);
}

// SetModeData, and CRegion::ApplyTo for the water, which carries a part of him
float Vexx::Weight(const VexxSettings& settings, const SolidWorld& world) const {
  const float usual = kGravity * settings.gravity * kStep;
  if (!IsStone())
    return usual;
  return usual * settings.stoneGravity * (world.FindWater(position) ? 1 - 1 / settings.stoneDensity : 1);
}

} // namespace vexxed
