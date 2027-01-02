#include "vexx_settings.hpp"

#include "files/tree_archive.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <string_view>
#include <system_error>

namespace vexxed {
namespace {

// Y:\Data\... or $/\Data\...: the names are those of the developers' computers
std::string FileName(const std::string& name) {
  const std::string clean = CleanFileName(name);
  const std::size_t root = clean.find("data\\");
  return root == std::string::npos ? clean : clean.substr(root);
}

// The sounds that the settings link to moments of an animation. CSoundLinkEvent in link_events_front.cpp has the members
// of an event: a what it does, 1 plays; soundfile such as S=84,V=0,0; sc slot; f 4 if the ground decides; vt 1 if vv is
// the volume. The first V gives the ground, the second one what lies on it; 0 is any.
std::vector<VexxSound> ReadSounds(const TextPart* lists, const std::string& animation) {
  std::vector<VexxSound> sounds;
  const auto number = [](const TextPart& part, const char* name) {
    const TextPart* const found = part.Find(name);
    const double value = found ? found->Number() : 0;
    return std::fabs(value) < 1e6 ? static_cast<float>(value) : 0.0f;
  };
  if (!lists)
    return sounds;
  for (const TextPart& list : lists->parts) {
    if (list.name != "links" || FileName(list.text) != animation)
      continue;
    for (const TextPart& link : list.parts) {
      const TextPart* const cause = link.Find("cause");
      const TextPart* const events = link.Find("events");
      if (!cause || !events || cause->text != "Time")
        continue;
      for (const TextPart& event : events->parts) {
        const TextPart* const file = event.Find("soundfile");
        if (event.text != "Play sound" || number(event, "a") != 1 || !file || !file->text.starts_with("S="))
          continue;
        VexxSound sound;
        const char* const end = file->text.data() + file->text.size();
        if (std::from_chars(file->text.data() + 2, end, sound.number).ec != std::errc() || sound.number <= 0)
          continue;
        const auto condition = [&](std::string_view name) {
          int value = 0;
          if (const std::size_t at = file->text.find(name); at != std::string::npos)
            std::from_chars(file->text.data() + at + name.size(), end, value);
          return value;
        };
        sound.ground = condition("V=0,"), sound.groundModifier = condition("V=1,");
        sound.time = std::max(number(*cause, "time"), 0.0f);
        sound.slot = static_cast<int>(number(event, "sc"));
        sound.onGround = (static_cast<int>(number(event, "f")) & 4) != 0;
        if (number(event, "vt") == 1)
          sound.volume = std::clamp(number(event, "vv"), 0.0f, 1.0f);
        sounds.push_back(sound);
      }
    }
  }
  std::stable_sort(sounds.begin(), sounds.end(), [](const VexxSound& a, const VexxSound& b) { return a.time < b.time; });
  return sounds;
}

// The shot of the ground blast: its animation sets the channel 19 + 1, the speed upwards, at a certain moment.
void ReadRecoil(const TextPart* lists, VexxSettings& settings) {
  constexpr int kUpSpeed = 19;
  if (!lists)
    return;
  for (const TextPart& list : lists->parts) {
    if (list.name != "links" || FileName(list.text) != settings.Get(Clip::GroundBlast).file)
      continue;
    for (const TextPart& link : list.parts) {
      const TextPart* const cause = link.Find("cause");
      const TextPart* const events = link.Find("events");
      if (!cause || !events || cause->text != "Time")
        continue;
      for (const TextPart& event : events->parts) {
        const TextPart *const channel = event.Find("tach"), *const value = event.Find("v"), *const time = cause->Find("time");
        if (event.text != "ChCh" || !channel || channel->Number() != kUpSpeed || !value || !time)
          continue;
        settings.blastShotTime = static_cast<float>(std::clamp(time->Number(), 0.0, 10.0));
        settings.blastRecoil = static_cast<float>(std::clamp(value->Number(), 0.0, 100.0));
      }
    }
  }
}

} // namespace

std::optional<VexxSettings> VexxSettings::Read(const std::vector<TextPart>& file, std::string& error, bool ps2Prototype, const TextPart* own) {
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
  settings.blink = BlinkNames::Read(*actor);
  settings.transitions = Transitions::Read(*actor);

  const struct {
    const char* name;
    float& value;
  } kNumbers[] = {
      {"fgravity", settings.gravity},
      {"fmaxhvelocitysneak", settings.sneakSpeed},
      {"fmaxhvelocitywalk", settings.walkSpeed},
      {"fmaxhvelocityjog", settings.jogSpeed},
      {"fmaxhvelocityrun", settings.runSpeed}, {"fmaxhvelocitywalkingcarryingactor", settings.carrySpeed}, {"fjumpcarryingactorinitialyvelocity", settings.carryJumpSpeed},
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
      {"fwallgrabtime", settings.wallGrabTime},
      {"fwalljumpinitialyvelocity", settings.wallJumpUpSpeed},
      {"fwalljumpinitialzvelocity", settings.wallJumpSpeed},
      {"fturnratewhilejumping", settings.wallJumpTurnSpeed},
      {"fwalljumpminvelocitytoexecute", settings.wallGrabMinSpeed},
      {"fwalljumpmaxyvelocity", settings.wallGrabMaxUpSpeed},
      {"fwalljumpmaxallowedanglefromwallnormal", settings.wallGrabMaxAngle},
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
      {"fclimbleapupinitialyvelocity", settings.climbLeapUpSpeed},
      {"fclimbleapleftrightinitialxvelocity", settings.climbLeapSpeed},
      {"fclimbleapleftrightinitialyvelocity", settings.climbLeapSideUpSpeed},
      {"fpoleclimbleapinitialyvelocity", settings.poleLeapUpSpeed},
      {"fpoleclimbleapinitialzvelocity", settings.poleLeapSpeed},
      {"fpolesitleapinitialyvelocity", settings.poleTopLeapUpSpeed},
      {"fpolesitleapinitialzvelocity", settings.poleTopLeapSpeed},
      {"fslash1nocanceltime", settings.slash1Time},
      {"fslash2nocanceltime", settings.slash2Time},
      {"fslash3nocanceltime", settings.slash3Time},
      {"fslash2toregularslash3window", settings.slash3Window},
      {"fslash3altnocanceltime", settings.smashTime},
      {"fpunch3altminchargetime", settings.leastCharge},
      {"fpunch3altmaxchargetime", settings.mostCharge},
      {"fmaxturnbetweenslashes", settings.slashTurn},
      {"ffurybuttontimeout", settings.stabTimeout},
      {"ffurypunchendholdtime", settings.stabHold},
      {"fflarekickinitialyvelocity", settings.kickSpeed},
      {"fmaxyveltocanceluppercut", settings.uppercutCancelSpeed},
      {"fcanceljumpinitialyvelocity", settings.cancelJumpSpeed},
      {"fgroundblasthorzvelocityscale", settings.blastSlowing},
      {"fmintimebeforeswandiveallowed", settings.diveTime},
      {"mass", settings.mass},
      {"fmintimebetweenidletwitches", settings.leastTwitchTime},
      {"fmaxtimebetweenidletwitches", settings.mostTwitchTime},
      {"fworldspecifictwitchpercentchance", settings.worldTwitchChance},
      {"drage", settings.waterArea},
      {"fmaxwatersurfaceswimforce", settings.surfaceForce},
      {"fsurfaceturnspeed", settings.surfaceTurnSpeed},
      {"fmaxunderwaterswimforce", settings.waterForce},
      {"fmaxhvelocityunderwaterswim", settings.fastWaterSpeed},
      {"funderwaterturnrate", settings.waterTurnSpeed},
      {"funderwatermaxturnrate", settings.mostWaterTurnSpeed},
      {"funderwaterturnmaxbank", settings.waterBank},
      {"funderwaterpitchblend", settings.pitchBlend},
      {"funderwatermaxpitchblend", settings.mostPitchBlend},
      {"fshoreleapfinalvelocitypush", settings.shoreLeapSpeed},
      {"fshoreleapfinalvelocitydeceleratetime", settings.shoreLeapTime},
      {"finhibitedtimescale", settings.heldTime},
      {"fbreakvalue", settings.breakValue},
      {"fbreakvaluetobeginshakemode", settings.struggleValue},
      {"fbreakincrease", settings.breakIncrease},
      {"fbreakdecrease", settings.breakDecrease},
      {"fbreakdecreasetimeout", settings.breakDecreaseTime},
      {"fwallknockbackinitialzvelocity", settings.knockbackSpeed},
      {"fwallknockbacktimetodecelerate", settings.knockbackTime},
      {"fwallfacingangle", settings.knockbackMaxAngle},
      {"fminvelocity", settings.knockbackMinSpeed},
      {"fminspeed", settings.slideLeastSpeed},
      {"fshockedtime", settings.shockedTime},
      {"fmininitverticalspeed", settings.leastBurnRise},
      {"fmaxinitverticalspeed", settings.mostBurnRise},
      {"fmininithorizontalspeed", settings.leastBurnSpeed},
      {"fmaxinithorizontalspeed", settings.mostBurnSpeed},
      {"hstime", settings.unhurtableTime},
      {"fflinchinitialzvelocity", settings.flinchSpeed},
      {"fflinchtimetodecelerate", settings.flinchTime},
      {"fstonegravityscale", settings.stoneGravity},
      {"fstonemaxhvelocity", settings.stoneSpeed},
      {"fstoneacceleratetofullruntime", settings.stoneSpeedUpTime},
      {"fstonesideaircontattenuate", settings.stoneSideControl},
      {"fpowerupmaxunderwaterswimforce", settings.suitForce},
      {"fpowerupunderwaterturnrate", settings.suitTurnSpeed},
      {"fpowerupunderwatermaxturnrate", settings.mostSuitTurnSpeed},
      {"fpowerupunderwaterpitchblend", settings.suitPitchBlend},
      {"fpowerupunderwatermaxpitchblend", settings.mostSuitPitchBlend},
      {"fwaterburstleapinitialyvelocity", settings.burstSpeed},
      {"fburstleapnohorzvelocitypitch", settings.burstSteepest},
      {"fstonedensity", settings.stoneDensity},
      {"fglidingmaximumforwardspeed", settings.glideSpeed},
      {"fglidingforwardacceleration", settings.glideSpeedUp},
      {"fglidingmaxpitch", settings.glideSteepest},
      {"fglidingmaxturnrate", settings.glideTurnSpeed},
      {"fglidingmingroundclearance", settings.glideClearance},
  };
  for (const auto& [name, value] : kNumbers) {
    const TextPart* number = numbers->Find(name);
    if (const TextPart* const other = own ? own->Find(name) : nullptr; other && other->Number() > 0 && other->Number() < 100000)
      number = other;
    if (ps2Prototype && !number && std::string_view(name) == "fslash3nocanceltime")
      continue; // The November build omits this timing. Keep the default.
    const double read = number ? number->Number() : 0;
    // Most of them are divided by, and none makes sense if it is not more than 0.
    if (!(read > 0) || !(read < 100000)) {
      error = std::string("the settings of Vexx have no valid ") + name;
      return std::nullopt;
    }
    value = static_cast<float>(read);
  }

  const struct {
    const char* name;
    float& value;
  } kFallSpeeds[] = {{"fglidingminfallspeed", settings.glideFallSpeed}, {"fminfallvelocitytotriggerdamage", settings.hurtingFallSpeed}};
  for (const auto& [name, value] : kFallSpeeds) {
    const TextPart* const speed = numbers->Find(name);
    if (!speed || !(speed->Number() < 0) || !(speed->Number() > -1000)) {
      error = std::string("the settings of Vexx have no valid ") + name;
      return std::nullopt;
    }
    value = static_cast<float>(speed->Number());
  }
  // CPlayerLookParameters: optional so synthetic test files keep their defaults.
  const struct {
    const char* name;
    float& value;
    bool negative;
  } kLook[] = {{"fpitchupmax", settings.lookPitchUp, false}, {"fpitchdownmax", settings.lookPitchDown, true},
               {"fpitchrate", settings.lookPitchRate, false}, {"fyawoffsetmax", settings.lookYawMax, false},
               {"fyawrate", settings.lookYawRate, false}};
  for (const auto& [name, value, negative] : kLook)
    if (const TextPart* const found = numbers->Find(name))
      if (const double read = found->Number(); negative ? (read < 0 && read > -1000) : (read > 0 && read < 10000))
        value = static_cast<float>(read);

  constexpr struct {
    Clip clip;
    const char* mode;
    int number = 0; // of its animation, if the mode has several
  } kModes[] = {
      {Clip::Idle, "idle"},           {Clip::Sneak, "sneak"},
      {Clip::Walk, "walk"},           {Clip::Jog, "jog"},
      {Clip::Run, "run"},             {Clip::Skid, "skid_to_stop"},
      {Clip::Jump, "jump"},           {Clip::DoubleJump, "double_jump"},
      {Clip::JumpSlowing, "dummy_jump_slowing"}, {Clip::Fall, "fall"},
      {Clip::Panic, "fall_panicked"}, {Clip::LandLight, "land_light"},
      {Clip::LandHard, "land_hard"},  {Clip::LandSplat, "land_splat"},
      {Clip::Slide, "slope_slide"},   {Clip::Crouch, "crouch"},
      {Clip::CrouchedSkid, "crouched_skid"}, {Clip::SlideSkid, "skid_left_facing"},     {Clip::LongJump, "long_jump"},
      {Clip::HighJump, "pulse_jump"}, {Clip::WallGrab, "wall_grab"},
      {Clip::WallJump, "wall_jump"},  {Clip::LedgeCatch, "catch_to_shimmy"},
      {Clip::LedgeHang, "ledge_hang"}, {Clip::ShimmyLeft, "ledge_shimmy_left"},
      {Clip::ShimmyRight, "ledge_shimmy_right"}, {Clip::PullUp, "ledge_pullup"},
      {Clip::ClimbIdle, "climb_idle"}, {Clip::ClimbUp, "climb"},
      {Clip::ClimbLeft, "climb_left"}, {Clip::ClimbRight, "climb_right"},
      {Clip::ClimbSlide, "climb_down"}, {Clip::LeapUpStart, "dummy_climb_leap_up_anticipation"},
      {Clip::LeapUp, "dummy_climb_leap_up_fall"}, {Clip::LeapUpCatch, "dummy_climb_leap_up_catch"},
      {Clip::LeapLeftStart, "dummy_climb_leap_left_anticipation"}, {Clip::LeapLeft, "dummy_climb_leap_left_fall"},
      {Clip::LeapLeftCatch, "dummy_climb_leap_left_catch"}, {Clip::LeapRightStart, "dummy_climb_leap_right_anticipation"},
      {Clip::LeapRight, "dummy_climb_leap_right_fall"}, {Clip::LeapRightCatch, "dummy_climb_leap_right_catch"},
      {Clip::BarMove, "monkeybar_forward"}, {Clip::BarHangLeft, "monkeybar_idle_left"},
      {Clip::BarHangRight, "monkeybar_idle_right"}, {Clip::PoleIdleLeft, "pole_idle_left"},
      {Clip::PoleIdleRight, "pole_idle_right"}, {Clip::PoleClimb, "pole_climb"},
      {Clip::PoleDownLeft, "pole_climb_down_left"}, {Clip::PoleDownRight, "pole_climb_down_right"},
      {Clip::PoleOnto, "pole_climb_onto"}, {Clip::PoleLand, "pole_land_on_top"},
      {Clip::PoleSit, "pole_sit"},
      {Clip::Slash1, "punch1"},       {Clip::Slash2, "punch2"},
      {Clip::Slash3, "punch3"},       {Clip::Charge, "punch3_alt_charge"},
      {Clip::ChargeHold, "punch3_alt_charge_hold"}, {Clip::Smash, "punch3_alt"},
      {Clip::ChargedSmash, "punch3_alt_full_charge"}, {Clip::Launch, "uppercut_alt"},
      {Clip::StabLeft, "fury_stab_left"}, {Clip::StabRight, "fury_stab_right"}, {Clip::LastStab, "fury_end"},
      {Clip::ThrowFire, "fireball_ground"}, {Clip::ThrowFireInAir, "fireball_air"}, {Clip::Ignite, "ignite_gauntlets"},
      {Clip::Uppercut, "uppercut"},   {Clip::FlareKick, "flare_kick"},
      {Clip::GroundBlast, "ground_blast"}, {Clip::CancelJump, "cancel_jump"},
      {Clip::Dive, "swan_dive"},      {Clip::DiveLand, "land_dive"},
      {Clip::SurfaceIdle, "surface_idle"}, {Clip::SurfaceSwim, "surface_swim"},
      {Clip::WaterIdle, "underwater_idle"}, {Clip::WaterSwim, "underwater_swim"},
      {Clip::WaterSwimUp, "dummy_swim_up"}, {Clip::WaterSwimDown, "dummy_swim_down"},
      {Clip::LeapToShore, "leap_from_water_to_shore"}, {Clip::Drown, "death_underwater_drowning"},
      {Clip::Flinch, "flinch"},       {Clip::FlinchBackwards, "flinch_backwards"},
      {Clip::KnockedBack, "knocked_back"}, {Clip::KnockedBackLand, "knocked_back_land"},
      {Clip::GetUp, "knocked_back_getup"}, {Clip::Dangle, "dangle_idle"}, {Clip::PickedUp, "sumo_picked_up"}, {Clip::Punched, "sumo_punched"}, {Clip::Shocked, "shocked"}, {Clip::Struggle, "inhibitor_shake"},
      {Clip::BreakFree, "inhibitor_break"}, {Clip::Burn, "on_fire"}, {Clip::FakeRun, "fake_run"},
      {Clip::OpenDoors, "open_doors"}, {Clip::GateBlast, "gate_blast_start"}, {Clip::Finale, "powerup_finale"}, {Clip::SceneCrouch, "cinema_crouch"},
      {Clip::Balance, "sundial_idle"}, {Clip::BalanceRight, "sundial_turn_right"}, {Clip::BalanceLeft, "sundial_turn_left"},
      {Clip::LeanLeft, "breakout_lean_left"}, {Clip::LeanRight, "breakout_lean_right"},
      {Clip::GetOnCannon, "beast_get_on"}, {Clip::SitAtCannon, "beast_idle"}, {Clip::CannonRecoil, "beast_bumpback"},
      {Clip::GetGlide, "get_glide_powerup"}, {Clip::GetStone, "get_stone_powerup"}, {Clip::GetSwim, "get_swim_powerup"},
      {Clip::BurstLeap, "water_burst_leap"},
      {Clip::StoneRun, "stone_run"},  {Clip::Glide, "glide"}, {Clip::GlideDive, "glide_dive"}, {Clip::GlideBrake, "glide_brake"}, {Clip::Die, "death"},
      {Clip::DieSquashed, "death_squashed_or_crushed"}, {Clip::DieLava, "death_lava"}, {Clip::DieQuicksand, "death_quicksand"},
      {Clip::DieInAir, "falling_dead"}, {Clip::LandDead, "landed_dead"}, {Clip::WallKnockback, "wall_knockback"},
      {Clip::SlideLeanLeft, "dummy_slope_lean_left"}, {Clip::SlideLeanRight, "dummy_slope_lean_right"},
      {Clip::TurnKneeUp, "turn_knee_up"}, {Clip::TurnLowerKnee, "turn_lower_knee"},
      {Clip::TurnLeft, "turn_to_run_left"}, {Clip::TurnRight, "turn_to_run_right"},
      {Clip::WallSneak, "wall_sneak_idle"}, {Clip::WallSneakLeft, "wall_sneak_move_left"}, {Clip::WallSneakRight, "wall_sneak_move_right"},
      {Clip::WallPeekLeft, "wall_sneak_peek_left"}, {Clip::WallPeekRight, "wall_sneak_peek_right"},
      {Clip::LookOver, "first_person"}, {Clip::LookTurn, "fp_turn_left"}, {Clip::Push, "push"}, {Clip::CarryIdle, "idle_carrying_object"}, {Clip::CarryWalk, "walk_carrying_object"},
      {Clip::CarryJump, "jump_carrying_object"}, {Clip::CarryFall, "fall_carrying_object"}, {Clip::Lift, "lift_object"},
      {Clip::Throw, "throw_object"}, {Clip::ThrowInAir, "throw_object_air"},
      {Clip::Celebrate, "activate_shaman"},
      {Clip::LookAround, "idle_twitch"}, {Clip::ScratchEar, "idle_twitch", 1}, {Clip::Startle, "idle_twitch", 2},
      {Clip::LookLeft, "idle_twitch", 3}, {Clip::LookRight, "idle_twitch", 4}, {Clip::LookAtClaws, "idle_twitch_world1", 1},
      {Clip::Scout, "idle_twitch_world3"},
  };
  static_assert(sizeof(kModes) / sizeof(kModes[0]) == kClips);
  for (const auto& [clip, modeName, number] : kModes) {
    const char* name = ps2Prototype && clip == Clip::GateBlast ? "put_heart_in_gate" : modeName;
    const TextPart* file = nullptr;
    const TextPart* used = nullptr;
    const TextPart* speed = nullptr;
    std::uint32_t flags = 0; // of the mode
    for (const TextPart& mode : modes->parts) {
      const TextPart* animation = nullptr;
      if (int left = number; CleanFileName(mode.text) == name)
        for (const TextPart& part : mode.parts)
          if (part.name == "anim" && left-- == 0)
            animation = &part;
      if (animation && !file) {
        file = animation->Find("anim_file");
        used = animation;
        speed = animation->Find("scal");
        const TextPart* properties = mode.Find("prop");
        const TextPart* number = properties ? properties->Find("mf") : nullptr;
        flags = number ? static_cast<std::uint32_t>(std::clamp(number->Number(), 0.0, 255.0)) : 0;
      }
    }
    if ((!file || file->text.empty()) && clip == Clip::SlideSkid) { // a disc without it: he skids as from a crouch, as before
      settings.Get(clip) = settings.Get(Clip::CrouchedSkid);
      continue;
    }
    if (!file || file->text.empty()) {
      error = std::string("Vexx has no animation for ") + name;
      return std::nullopt;
    }
    settings.Get(clip).file = FileName(file->text);
    constexpr std::uint32_t kTurnsHead = 8;
    settings.Get(clip).turnsHead = (flags & kTurnsHead) != 0;
    settings.Get(clip).sounds = ReadSounds(actor->Find("link_lists"), settings.Get(clip).file);
    settings.Get(clip).expressions = ExpressionNames::Read(*actor, *used);
    if (speed && speed->Number() > 0)
      settings.Get(clip).speed = static_cast<float>(speed->Number());
  }
  ReadRecoil(actor->Find("link_lists"), settings);
  settings.Get(Clip::Run).speed = 1.15f; // from the code: UpdateWalkAnimPair in player_claw_spin.cpp
  return settings;
}

void VexxSettings::TakeSounds(const std::vector<TextPart>& file) {
  const auto actor = std::find_if(file.begin(), file.end(), [](const TextPart& part) { return part.name == "actor"; });
  const TextPart* const lists = actor == file.end() ? nullptr : actor->Find("link_lists");
  for (Animation& clip : clips)
    clip.sounds = ReadSounds(lists, clip.file);
}

} // namespace vexxed
