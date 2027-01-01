#include "vexx_modes.hpp"

#include "files/links.hpp"

#include <algorithm>
#include <iterator>

namespace vexxed {

// From the table m_ModeTable of CPlayerObject. The names are those of MODES in jinx.atr.
std::string_view ModeName(Vexx::Action action) {
  using Action = Vexx::Action;
  switch (action) {
  case Action::Idle: return "idle";
  case Action::Move: return "run"; // also sneak, walk and jog in the original; no link asks for them
  case Action::Skid: return "skid_to_stop";
  case Action::Crouch: return "crouch";
  case Action::CrouchedSkid: return "crouched_skid";
  case Action::Jump: return "jump";
  case Action::DoubleJump: return "double_jump";
  case Action::LongJump: return "long_jump";
  case Action::HighJump: return "pulse_jump";
  case Action::WallGrab: return "wall_grab";
  case Action::WallJump: return "wall_jump";
  case Action::WallJumpFall: return "wall_jump_fall";
  case Action::LedgeHang: return "ledge_hang";
  case Action::ShimmyLeft: return "ledge_shimmy_left";
  case Action::ShimmyRight: return "ledge_shimmy_right";
  case Action::PullUp: return "ledge_pullup";
  case Action::Fall: return "fall";
  case Action::LandHard: return "land_hard";
  case Action::LandSplat: return "land_splat";
  case Action::Slide: return "slope_slide";
  case Action::ClimbIdle: return "climb_idle";
  case Action::ClimbUp: return "climb";
  case Action::ClimbLeft: return "climb_left";
  case Action::ClimbRight: return "climb_right";
  case Action::ClimbSlide: return "climb_down";
  case Action::ClimbLeapStart: return "climb_leap_anticipate";
  case Action::ClimbLeap: return "climb_leap_fall";
  case Action::ClimbCatch: return "climb_leap_catch";
  case Action::BarMove: return "monkeybar_forward";
  case Action::BarHangLeft: return "monkeybar_idle_left";
  case Action::BarHangRight: return "monkeybar_idle_right";
  case Action::PoleIdle: return "pole_idle_left";
  case Action::PoleClimb: return "pole_climb";
  case Action::PoleSlide: return "pole_climb_down_left";
  case Action::PoleOnto: return "pole_climb_onto";
  case Action::PoleSit: return "pole_sit";
  case Action::PoleLeap: return "pole_climb_leap";
  case Action::Slash1: return "punch1";
  case Action::Slash2: return "punch2";
  case Action::Slash3: return "punch3";
  case Action::Charge: return "punch3_alt_charge";
  case Action::ChargeHold: return "punch3_alt_charge_hold";
  case Action::Smash: return "punch3_alt";
  case Action::ChargedSmash: return "punch3_alt_full_charge";
  case Action::Launch: return "uppercut_alt";
  case Action::Stab: return "fury";
  case Action::LastStab: return "fury_end";
  case Action::ThrowFire: return "fireball_ground";
  case Action::ThrowFireInAir: return "fireball_air";
  case Action::Ignite: return "ignite_gauntlets";
  case Action::Uppercut: return "uppercut";
  case Action::FlareKick: return "flare_kick";
  case Action::GroundBlast: return "ground_blast";
  case Action::CancelJump: return "cancel_jump";
  case Action::Dive: return "swan_dive";
  case Action::DiveLand: return "land_dive";
  case Action::SurfaceIdle: return "surface_idle";
  case Action::SurfaceSwim: return "surface_swim";
  case Action::WaterIdle: return "underwater_idle";
  case Action::WaterSwim: return "underwater_swim";
  case Action::WaterSwimUp: return "dummy_swim_up";
  case Action::WaterSwimDown: return "dummy_swim_down";
  case Action::LeapToShore: return "leap_from_water_to_shore";
  case Action::Drown: return "death_underwater_drowning";
  case Action::Flinch: return "flinch";
  case Action::FlinchBackwards: return "flinch_backwards";
  case Action::KnockedBack: return "knocked_back";
  case Action::KnockedBackLand: return "knocked_back_land";
  case Action::GetUp: return "knocked_back_getup";
  case Action::Dangle: return "dangle_idle";
  case Action::PickedUp: return "sumo_picked_up";
  case Action::Punched: return "sumo_punched";
  case Action::Shocked: return "shocked";
  case Action::Struggle: return "inhibitor_shake";
  case Action::BreakFree: return "inhibitor_break";
  case Action::Burn: return "on_fire";
  case Action::FakeRun: return "fake_run";
  case Action::OpenDoors: return "open_doors";
  case Action::GateBlast: return "gate_blast_start";
  case Action::Finale: return "powerup_finale";
  case Action::SceneCrouch: return "cinema_crouch";
  case Action::GetGlide: return "get_glide_powerup";
  case Action::GetStone: return "get_stone_powerup";
  case Action::GetSwim: return "get_swim_powerup";
  case Action::Die: return "death";
  case Action::DieSquashed: return "death_squashed_or_crushed";
  case Action::DieLava: return "death_lava";
  case Action::DieQuicksand: return "death_quicksand";
  case Action::DieInAir: return "falling_dead";
  case Action::WallSneak: return "wall_sneak_idle";
  case Action::WallSneakLeft: return "wall_sneak_move_left";
  case Action::WallSneakRight: return "wall_sneak_move_right";
  case Action::WallPeekLeft: return "wall_sneak_peek_left";
  case Action::WallPeekRight: return "wall_sneak_peek_right";
  case Action::LookAround: return "first_person";
  case Action::Push: return "push";
  case Action::Lift: return "lift_object";
  case Action::CarryIdle: return "idle_carrying_object";
  case Action::CarryWalk: return "walk_carrying_object";
  case Action::CarryJump: return "jump_carrying_object";
  case Action::CarryFall: return "fall_carrying_object";
  case Action::Throw: return "throw_object";
  case Action::ThrowInAir: return "throw_object_air";
  case Action::WallKnockback: return "wall_knockback";
  case Action::FallToDeath: return "death_fall";
  case Action::Celebrate: return "activate_shaman";
  case Action::Glide: return "glide";
  case Action::BurstLeap: return "water_burst_leap";
  case Action::GlideDive: return "glide_dive";
  case Action::GlideBrake: return "glide_brake";
  case Action::Fly: return "fly";
  }
  return {};
}

bool KnowsLinkMode(std::string_view mode) {
  // Play::ChangePower, Pose and Sit, and the names that the scene reads itself (reactions_part.cpp)
  static constexpr std::string_view kDone[] = {
      "idle", "fall", "shocked", "jump", "pulse_jump", "activate_shaman", "fake_run", "sundial_idle", "sundial_turn_left", "sundial_turn_right",
      "lose_powerup", "get_glide_powerup", "get_stone_powerup", "get_swim_powerup", "open_doors", "gate_blast_start", "put_heart_in_gate",
      "powerup_finale", "cinema_crouch", "land_splat", "breakout_lean_left", "breakout_lean_right", "beast_get_on", "beast_idle", "beast_bumpback"};
  // Decided: these change nothing by themselves, because what comes with them already does it.
  // "underwater_idle" comes with a "Hold" in the water, and Play::Update lets go of the stick then.
  static constexpr std::string_view kLeftOut[] = {"vexx_idle", "underwater_swim", "underwater_idle", "walk", "swan_dive", "nudged_intentional", "nudged_unintentional",
                                                  "knocked_forward", "knocked_back"};
  const auto has = [&](const auto& names) { return std::any_of(std::begin(names), std::end(names), [&](std::string_view name) { return SameName(name, mode); }); };
  return has(kDone) || has(kLeftOut);
}

} // namespace vexxed
