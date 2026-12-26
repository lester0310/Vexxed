#include "vexx_settings.hpp"

#include "files/tree_archive.hpp"

#include <cmath>

namespace vexxed {
namespace {

// Y:\Data\... or $/\Data\...: the names are those of the developers' computers
std::string FileName(const std::string& name) {
  const std::string clean = CleanFileName(name);
  const std::size_t root = clean.find("data\\");
  return root == std::string::npos ? clean : clean.substr(root);
}

} // namespace

std::optional<VexxSettings> VexxSettings::Read(const std::vector<TextPart>& file, std::string& error) {
  const TextPart* actor = nullptr;
  for (const TextPart& part : file) {
    if (part.name == "actor")
      actor = &part;
  }
  const TextPart* numbers = actor ? actor->Find("actor_variables") : nullptr;
  const TextPart* modes = actor ? actor->Find("modes") : nullptr;
  const TextPart* mesh = actor ? actor->Find("actor_mesh") : nullptr;
  if (!numbers || !modes || !mesh) {
    error = "this file does not contain the settings of Vexx";
    return std::nullopt;
  }
  VexxSettings settings;
  settings.model = FileName(mesh->text);

  const struct {
    const char* name;
    float& value;
  } kNumbers[] = {
      {"fgravity", settings.gravity},
      {"fmaxhvelocitysneak", settings.sneakSpeed},
      {"fmaxhvelocitywalk", settings.walkSpeed},
      {"fmaxhvelocityjog", settings.jogSpeed},
      {"fmaxhvelocityrun", settings.runSpeed},
      {"fturnspeed", settings.turnSpeed},
      {"facceleratetofullruntime", settings.speedUpTime},
      {"fdeceleratefromfullruntime", settings.slowDownTime},
      {"fjumpinitialyvelocity", settings.jumpSpeed},
      {"fdoublejumpinitialyvelocity", settings.doubleJumpSpeed},
      {"flongjumpinitialzvelocity", settings.longJumpSpeed},
      {"flongjumpinitialyvelocity", settings.longJumpUpSpeed},
      {"fpulsejumpinitialyvelocity", settings.highJumpSpeed},
      {"fsuppressgroundpoundtime", settings.lateCrouchTime},
      {"fdoublejumptimethresholdtime", settings.doubleJumpTime},
      {"fyvelocityscalejumpbuttreleased", settings.releasedJump},
      {"fupwardspeedtostartslowingtransition", settings.slowingSpeed},
      {"faircontrolacceleratetomaxtime", settings.airControlTime},
      {"ftimebeforelandingjumpregisterwindow", settings.earlyJumpTime},
      {"fwallgrabtime", settings.wallGrabTime},
      {"fwalljumpinitialyvelocity", settings.wallJumpUpSpeed},
      {"fwalljumpinitialzvelocity", settings.wallJumpSpeed},
      {"fturnratewhilejumping", settings.wallJumpTurnSpeed},
      {"fwalljumpminvelocitytoexecute", settings.wallGrabMinSpeed},
      {"fwalljumpmaxyvelocity", settings.wallGrabMaxUpSpeed},
      {"fwalljumpmaxallowedanglefromwallnormal", settings.wallGrabMaxAngle},
      {"fwalljumpafterstartingfalltimewindow", settings.wallGrabFallTime},
      {"ftimebeforepanicbegin", settings.panicTime},
      {"ftimetoproducehardlanding", settings.hardLandingTime},
      {"ftimetoproducesplatlanding", settings.splatLandingTime},
      {"fslidingforcescale", settings.slideForce},
      {"fslidingslopeforcescale", settings.slideSlopeForce},
      {"fslidingautoturnrate", settings.slideAutoTurn},
      {"fslidingturnspeed", settings.slideTurn},
      {"fcarvingscalea", settings.carvingA},
      {"fcarvingscaleb", settings.carvingB},
      {"fbrakingscale", settings.braking},
      {"fmaxspeed", settings.slideMostSpeed},
  };
  for (const auto& [name, value] : kNumbers) {
    const TextPart* number = numbers->Find(name);
    const double read = number ? number->Number() : 0;
    // Most of them are divided by, and none makes sense if it is not more than 0.
    if (!(read > 0) || !(read < 100000)) {
      error = std::string("the settings of Vexx have no valid ") + name;
      return std::nullopt;
    }
    value = static_cast<float>(read);
  }

  constexpr struct {
    Clip clip;
    const char* mode;
  } kModes[] = {
      {Clip::Idle, "idle"},           {Clip::Sneak, "sneak"},
      {Clip::Walk, "walk"},           {Clip::Jog, "jog"},
      {Clip::Run, "run"},             {Clip::Skid, "skid_to_stop"},
      {Clip::Jump, "jump"},           {Clip::DoubleJump, "double_jump"},
      {Clip::JumpSlowing, "dummy_jump_slowing"}, {Clip::Fall, "fall"},
      {Clip::Panic, "fall_panicked"}, {Clip::LandLight, "land_light"},
      {Clip::LandHard, "land_hard"},  {Clip::LandSplat, "land_splat"},
      {Clip::Slide, "slope_slide"},   {Clip::Crouch, "crouch"},
      {Clip::CrouchedSkid, "crouched_skid"},     {Clip::LongJump, "long_jump"},
      {Clip::HighJump, "pulse_jump"}, {Clip::WallGrab, "wall_grab"},
      {Clip::WallJump, "wall_jump"},  {Clip::LedgeCatch, "catch_to_shimmy"},
      {Clip::LedgeHang, "ledge_hang"}, {Clip::ShimmyLeft, "ledge_shimmy_left"},
      {Clip::ShimmyRight, "ledge_shimmy_right"}, {Clip::PullUp, "ledge_pullup"},
  };
  static_assert(sizeof(kModes) / sizeof(kModes[0]) == kClips);
  for (const auto& [clip, name] : kModes) {
    const TextPart* file = nullptr;
    const TextPart* speed = nullptr;
    for (const TextPart& mode : modes->parts) {
      const TextPart* animation = CleanFileName(mode.text) == name ? mode.Find("anim") : nullptr;
      if (animation && !file) {
        file = animation->Find("anim_file");
        speed = animation->Find("scal");
      }
    }
    if (!file || file->text.empty()) {
      error = std::string("Vexx has no animation for ") + name;
      return std::nullopt;
    }
    settings.Get(clip).file = FileName(file->text);
    if (speed && speed->Number() > 0)
      settings.Get(clip).speed = static_cast<float>(speed->Number());
  }
  settings.Get(Clip::Run).speed = 1.15f; // from the code: UpdateWalkAnimPair in player_claw_spin.cpp
  return settings;
}

} // namespace vexxed
