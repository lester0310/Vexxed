#include "creature_settings.hpp"

#include "files/links.hpp"
#include "files/tree_archive.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

constexpr float kRadians = 3.14159265f / 180;

constexpr struct {
  CreatureMode mode;
  std::string_view name;
} kModes[] = {
    {CreatureMode::Idle, "idle"},
    {CreatureMode::Patrol, "patrol"},
    {CreatureMode::Alert, "alert"},
    {CreatureMode::Approach, "approach"},
    {CreatureMode::Attack, "attack"},
    {CreatureMode::Evade, "evade"},
    {CreatureMode::Flank, "flank"},
    {CreatureMode::Stunned, "stunned"},
    {CreatureMode::StunnedFar, "stunnedfar"},
    {CreatureMode::StunnedHigh, "stunnedhigh"},
    {CreatureMode::StunnedByFury, "stunfury"},
    {CreatureMode::Recover, "recover"},
    {CreatureMode::Taunt, "taunt"},
    {CreatureMode::Retreat, "retreat"},
    {CreatureMode::Return, "return"},
    {CreatureMode::Die, "die"},
    {CreatureMode::Tumble, "tumble"},
    {CreatureMode::TurnAway, "turnawayfromobstacle"},
    {CreatureMode::StunRecover, "stunrecover"},
    {CreatureMode::Charge, "charge"},
    {CreatureMode::Missed, "missed"},
    {CreatureMode::IdleLook, "idlelook"},
    {CreatureMode::SwingLow, "swinglow"},
    {CreatureMode::SwingHigh, "swinghigh"},
    {CreatureMode::Throw, "throw"},
    {CreatureMode::IdleAttack, "idleattack"},
    {CreatureMode::Sink, "sink"},
    {CreatureMode::IdleSink, "idlesink"},
    {CreatureMode::Hide, "hide"},
    {CreatureMode::Rise1, "rise1"},
    {CreatureMode::Rise2, "rise2"},
    {CreatureMode::SwingAxe, "swingaxe"},
    {CreatureMode::PullAxe, "pullaxe"},
    {CreatureMode::FadeAway, "fadeaway"},
    {CreatureMode::SwoopAttack, "swoopattack"},
    {CreatureMode::Dive, "dive"},
    {CreatureMode::Bump, "bump"},
    {CreatureMode::LookAround, "lookaround"},
    {CreatureMode::Jump, "jump"},
    {CreatureMode::HoldPosition, "holdposition"},
    {CreatureMode::ReadyToJump, "preparetojump"},
    {CreatureMode::HitGround, "hitground"},
    {CreatureMode::Uncurl, "uncurl"},
    {CreatureMode::Peek, "peek"},
    {CreatureMode::ComeOut, "exit"},
    {CreatureMode::GoIn, "enter"},
    {CreatureMode::Seize, "throw"},
    {CreatureMode::Attack1, "attack1"},
    {CreatureMode::Attack2, "attack2"},
    {CreatureMode::Attack3, "attack3"},
    {CreatureMode::Attack4, "attack4"},
    {CreatureMode::Attack5, "attack5"},
    {CreatureMode::Attack6, "attack6"},
    {CreatureMode::Attack7, "attack7"},
    {CreatureMode::Run, "run"},
    {CreatureMode::Bark, "bark"},
    {CreatureMode::Growl, "growl"},
    {CreatureMode::Flinch, "flinch"},
    {CreatureMode::ComeOn, "comeon"},
    {CreatureMode::PreAttack, "preattack"},
    {CreatureMode::Presummon, "presummon"},
    {CreatureMode::BellyBounce, "bellybounce"},
    {CreatureMode::Laugh, "laugh"},
    {CreatureMode::EdgeGrab, "edgegrab"},
    {CreatureMode::SummonRock, "summonrock"},
    {CreatureMode::ThrowRock, "throwrock"},
    {CreatureMode::Knockout, "knockout3"},
    {CreatureMode::SummonPrey, "summonplayer"},
    {CreatureMode::PickUp, "pickup"},
    {CreatureMode::Punch, "punch"},
    {CreatureMode::Toss, "toss"},
    {CreatureMode::FirstKnockout, "knockout"},
    {CreatureMode::SecondKnockout, "knockout2"},
    {CreatureMode::RollUp, "rollup"},
    {CreatureMode::Unroll, "unroll"},
    {CreatureMode::SlamAttackJump, "slamattackjump"},
    {CreatureMode::SlamAttackLand, "slamattackland"},
    {CreatureMode::LockedOn, "lockedon"},
    {CreatureMode::BallBounce, "bounce"},
    {CreatureMode::Inhibit, "inhibitplayer"},
    {CreatureMode::SummonWraiths, "summonwraiths"},
    {CreatureMode::SummonWraiths2, "summonwraiths2"},
    {CreatureMode::Point, "point"},
    {CreatureMode::Scream, "scream"},
    {CreatureMode::Idle2, "idle2"},
    {CreatureMode::Disappear, "disappear"},
    {CreatureMode::Reappear, "reappear"},
    {CreatureMode::Victory, "victory"},
    {CreatureMode::BattleIntro, "battleintro"},
    {CreatureMode::ThrowSmall, "throwsmall"},
    {CreatureMode::SummonWraithsToSelf, "summonwraithstoself"},
    {CreatureMode::SummonWraithsToSelf2, "summonwraithstoself2"},
    {CreatureMode::Arise, "arise"},
    {CreatureMode::AttackStab, "attackstab"},
    {CreatureMode::AttackSlap, "attackslap"},
    {CreatureMode::AttackJump, "attackjump"},
    {CreatureMode::AttackLand, "attackland"},
    {CreatureMode::Inhale, "attackinhale"},
    {CreatureMode::FireBreathe, "attackfirebreathe"},
    {CreatureMode::SlapHit, "slaphit"},
    {CreatureMode::SlapMiss, "slapmiss"},
    {CreatureMode::HitInFace, "hitinface"},
    {CreatureMode::HitInAss, "hitinass"},
    {CreatureMode::OnBack, "onback"},
    {CreatureMode::HitReaction, "hitreaction"},
    {CreatureMode::JumpTurn, "jumpturn"},
    {CreatureMode::MissingAmulet, "missingamulet"},
    {CreatureMode::SummonColumn, "summoncolumn"},
    {CreatureMode::ThrowBig, "throwbig"},
    {CreatureMode::DeathReaction, "deathreaction"},
    {CreatureMode::Ignite, "ignite"},
    {CreatureMode::Suck, "suck"},
    {CreatureMode::Blow, "blow"},
};

// GetDefaultNudgeBackMultiplier and GetDefaultNudgeUpMultiplier in enemies_creature_mode_speeds.cpp
constexpr CreatureSettings::ByAttack kUsualBack = {0, 0.3f, 0.7f, 1, 1, 0.5f, 0.5f, 1, 1, 0.5f, 0};
constexpr CreatureSettings::ByAttack kUsualUp = {0, 0.3f, 0.5f, 2, 1, 1, 0.5f, 1, 1, 1, 1};

// The settings of a creature: its own count more than those of its type.
class Numbers {
public:
  Numbers(const TextPart* type, const TextPart* own) : m_type(type), m_own(own) {}
  float Get(const char* name, float other = 0) const {
    for (const TextPart* const settings : {m_own, m_type})
      if (const TextPart* const found = settings ? settings->Find(name) : nullptr)
        if (const double value = found->Number(other); std::isfinite(value) && std::fabs(value) < 1e9)
          return static_cast<float>(value);
    return other;
  }
  CreatureSettings::Seconds Seconds(const char* least, const char* more) const { return {Get(least), Get(more)}; }
  CreatureSettings::Growing Growing(const char* usual, const char* added) const { return {Get(usual), Get(added)}; }

private:
  const TextPart *m_type, *m_own;
};

std::string FileName(const std::string& name) {
  const std::string clean = CleanFileName(name);
  const std::size_t root = clean.find("data\\");
  return root == std::string::npos ? clean : clean.substr(root);
}

} // namespace

std::string_view NameOf(CreatureMode mode) {
  const auto found = std::find_if(std::begin(kModes), std::end(kModes), [&](const auto& one) { return one.mode == mode; });
  return found == std::end(kModes) ? std::string_view() : found->name;
}

CreatureMode FindCreatureMode(std::string_view name) {
  const auto found = std::find_if(std::begin(kModes), std::end(kModes), [&](const auto& one) { return SameName(one.name, name); });
  return found == std::end(kModes) ? CreatureMode::None : found->mode;
}

std::optional<Species> CreatureSettings::FindSpecies(std::string_view code) {
  constexpr struct {
    std::string_view code;
    Species species;
  } kSpecies[] = {{"Creature: Podling", Species::Podling},
                  {"Creature: Puggle", Species::Puggle},
                  {"Creature: Flymbee", Species::Flymbee},
                  {"Creature: Hulk", Species::Hulk},
                  {"Creature: ShadowMinion", Species::ShadowMinion},
                  {"Creature: Flemblossom1", Species::Flemblossom1},
                  {"Creature: Flemblossom2", Species::Flemblossom2},
                  {"Creature: ShadowCreep", Species::ShadowCreep},
                  {"Creature: ShadowWraith", Species::ShadowWraith},
                  {"Creature: Krunk", Species::Krunk},
                  {"Creature: Moddax", Species::Moddax},
                  {"Creature: YabuGuard", Species::YabuGuard},
                  {"Creature: GooBeast", Species::GooBeast},
                  {"Creature: MiniGooBeast", Species::MiniGooBeast},
                  {"Creature: Whisper", Species::Whisper},
                  {"Creature: Snicker", Species::Snicker},
                  {"Creature: HobbleTrod", Species::HobbleTrod},
                  {"Creature: Flopper", Species::Flopper},
                  {"Creature: BlastBug", Species::BlastBug},
                  {"Creature: Sliph", Species::Sliph},
                  {"Creature: Shark", Species::Shark},
                  {"Creature: BoulderDasher", Species::BoulderDasher},
                  {"Creature: Rex", Species::Rex},
                  {"Creature: TikTok", Species::TikTok},
                  {"Creature: Snuffle", Species::Snuffle},
                  {"Bosses: Sumo1", Species::Sumo},
                  {"Bosses: Sumo2", Species::Sumo},
                  {"Bosses: Mummy", Species::Mummy},
                  {"Bosses: NormalYabu1", Species::Yabu},
                  {"Bosses: MonsterYabu", Species::YabuMonster},
                  {"Bosses: NormalYabu2", Species::LastYabu},
                  {"Bosses: YabuShadowWraith", Species::YabuWraith},
                  {"Bosses: YabuShadowWraith2", Species::YabuWraith2}};
  for (const auto& one : kSpecies)
    if (SameName(one.code, code))
      return one.species;
  return std::nullopt;
}

bool CreatureSettings::Can(CreatureMode mode) const {
  const auto lasts = [&](const Seconds& seconds) { return seconds.least != 0 && !ClipsOf(mode).empty(); };
  switch (mode) {
  case CreatureMode::Idle: return lasts(idle);
  case CreatureMode::Patrol: return lasts(patrolling) && !staysHome;
  case CreatureMode::Alert: return lasts(alert);
  case CreatureMode::Approach: return lasts(approach);
  case CreatureMode::Attack: return lasts(attack);
  case CreatureMode::Evade: return lasts(evade);
  case CreatureMode::Flank: return lasts(flank);
  case CreatureMode::Stunned: return lasts(stunned);
  case CreatureMode::StunnedFar: return fliesWhenHit && !ClipsOf(mode).empty();
  case CreatureMode::StunnedHigh: return risesWhenHit && !ClipsOf(mode).empty();
  case CreatureMode::Recover: return lasts(recover);
  case CreatureMode::Taunt: return lasts(taunt);
  case CreatureMode::Retreat: return lasts(retreat);
  default: return !ClipsOf(mode).empty();
  }
}

// The names of MemberProperties of CMummyBall
void CreatureSettings::ReadBall(const TextPart& actor, float scale) {
  const Numbers numbers(actor.Find("actor_variables"), nullptr);
  const auto three = [&](std::array<float, 3>& out, const char* first, const char* second, const char* third) {
    out = {numbers.Get(first, out[0]), numbers.Get(second, out[1]), numbers.Get(third, out[2])};
  };
  three(rolls.moves, "is", "sah1", "sah2");
  three(rolls.turns, "its", "tsah1", "tsah2");
  three(rolls.times, "ibat", "batfh", "batsh");
  three(rolls.varies, "irat", "ratfh", "ratsh");
  constexpr float kThrowBack = 5, kThrowUp = 8; // as in Read
  rolls.damage = numbers.Get("ctpd", rolls.damage);
  rolls.throwsBack = numbers.Get("cpbb", 1) * kThrowBack;
  rolls.throwsUp = numbers.Get("cpbu", 1) * kThrowUp;
  rolls.looksAhead = numbers.Get("smwall", rolls.looksAhead);
  rolls.looksDown = numbers.Get("smstep", rolls.looksDown);
  if (const TextPart* const shapes = actor.Find("cols"); shapes && !shapes->parts.empty())
    if (const TextPart* const size = shapes->parts[0].Find("size"); size && size->Number() > 0)
      rolls.radius = static_cast<float>(size->Number()) * scale / 2;
}

std::optional<CreatureSettings> CreatureSettings::Read(const TextPart& actor, const TextPart* own, float scale) {
  const TextPart* const code = actor.Find("actor_code");
  const auto species = code ? FindSpecies(code->text) : std::nullopt;
  const TextPart* const modes = actor.Find("modes");
  if (!species || !modes || !(scale > 0))
    return std::nullopt;
  CreatureSettings out;
  out.species = *species;
  out.scale = scale;
  const Numbers numbers(actor.Find("actor_variables"), own);
  constexpr int kFlies = 0x80, kStaysHome = 8, kNoLostDespawn = 16, kUsesWays = 64, kNoFallDeath = 128;
  out.health = std::max(numbers.Get("health", 1), 0.01f);
  out.gravity = numbers.Get("gravity", 1);
  out.flies = (static_cast<int>(numbers.Get("smtype")) & kFlies) != 0 || out.species == Species::Whisper || out.species == Species::Snicker;
  out.swims = out.species == Species::Shark;
  out.flies = out.flies || out.swims;
  out.pitchSpeed = numbers.Growing("pspeed", "cpsi");
  out.maxUpPitch = numbers.Get("cmup", 60);
  out.maxDownPitch = numbers.Get("cmdp", 60);
  const int flags = static_cast<int>(numbers.Get("cf"));
  out.staysHome = (flags & kStaysHome) != 0;
  out.noLostDespawn = (flags & kNoLostDespawn) != 0;
  out.usesWays = (flags & kUsesWays) != 0;
  out.noFallDeath = (flags & kNoFallDeath) != 0;
  out.leashedToRegion = numbers.Get("lear") != 0;
  out.isRooted = out.species == Species::Flemblossom1 || out.species == Species::Flemblossom2 || out.species == Species::Sliph ||
                 out.species == Species::Yabu || out.species == Species::LastYabu;
  out.returns = static_cast<int>(numbers.Get("creic"));
  out.returnsAfter = numbers.Get("cmrt");
  if (out.returnsAfter <= 0) // CCreatureRespawner
    out.returnsAfter = 40;
  out.growsAfter = numbers.Get("mgbrt");
  out.breath = {numbers.Get("sbrd"), numbers.Get("sbdg") / 2 * kRadians, numbers.Get("sbcs") / 100, numbers.Get("sbes") / 100, numbers.Get("sbfr") / 100, numbers.Get("sbtm")};
  if (out.species == Species::Flymbee) {
    for (const char* name : {"flymbee_approach1", "wide_sine_approach_swing", "circling_approach"})
      out.approaching.emplace_back().file = std::string("data\\actors\\creatures\\gestural_anims\\") + name + ".anm";
    out.circlesFor = 1;
  } else if (out.species == Species::Hulk) {
    out.circlesFor = 1;
  } else if (out.species == Species::Podling) {
    out.circlesFor = 1.0f / 3;
  }
  out.safeTime = numbers.Get("hstime");
  out.swingChance = numbers.Get("csp") / 100;
  out.axeWait = numbers.Get("gxwt");
  out.turnsWithin = numbers.Get("cfb2yaw");
  out.stepHeight = numbers.Get("smstep");
  out.moveSpeed = numbers.Growing("fspeed", "cmsi");
  out.turnSpeed = numbers.Growing("tspeed", "ctui");
  out.sight = numbers.Growing("vva", "vvai");
  out.leash = numbers.Growing("led", "ledi");
  out.patrol = numbers.Growing("pad", "padi");
  const float hidden = numbers.Get("bhdtm"), change = numbers.Get("rhdtm");
  out.hidden = {std::max(hidden - change, 0.0f), 2 * change};
  out.patrolHeight = numbers.Growing("pahd", "pahdi");
  out.excitedFor = std::max(numbers.Get("cadt"), 1.0f);
  out.idle = numbers.Seconds("cit", "citv");
  out.patrolling = numbers.Seconds("cpt", "cptv");
  out.alert = numbers.Seconds("calt", "caltv");
  out.approach = numbers.Seconds("capt", "captv");
  out.evade = numbers.Seconds("cevt", "cevtv");
  out.flank = numbers.Seconds("cflt", "cfltv");
  out.attack = numbers.Seconds("catt", "cattv");
  out.stunned = numbers.Seconds("cstt", "csttv");
  out.recover = numbers.Seconds("crct", "crctv");
  out.taunt = numbers.Seconds("ctat", "ctav");
  out.retreat = numbers.Seconds("crtt", "crttv");
  out.ignore = numbers.Seconds("cipt", "cipv");
  out.attackDistance = numbers.Get("capd");
  out.attackHeight = numbers.Get("caph");
  out.leapDistance = numbers.Get("smjd");
  out.leapHeight = numbers.Get("smjh");
  out.evadeDistance = numbers.Get("cevd");
  out.flankDistance = numbers.Get("cfld");
  out.retreatDistance = numbers.Get("crd");
  out.retreatDistanceVariation = numbers.Get("crdv");
  out.evadeChance = numbers.Get("cevp") / 100;
  out.flankChance = numbers.Get("cflp") / 100;
  out.evades = static_cast<std::uint32_t>(std::clamp(numbers.Get("cevat"), 0.0f, 65535.0f));
  out.fliesWhenHit = numbers.Get("ccbsf") != 0;
  out.risesWhenHit = numbers.Get("ccbsh") != 0;
  out.heldHeight = numbers.Get("cfapyo", out.heldHeight);
  out.touchDamage = numbers.Get("ctpd");
  out.touchPause = numbers.Get("ctst");
  constexpr float kThrowBack = 5, kThrowUp = 8; // kPlayerBounceBack and kPlayerBounceUp in Creature.cpp
  out.throwsBack = numbers.Get("cpbb") * kThrowBack;
  out.throwsUp = numbers.Get("cpbu") * kThrowUp;
  out.recoilsBack = numbers.Get("ccbb");
  out.recoilsUp = numbers.Get("ccbu");
  out.squashed = std::clamp(numbers.Get("pbmys", 1), 0.1f, 1.0f);
  const float depth = numbers.Get("cccdd");
  out.cliffDepth = depth != 0 ? depth : out.stepHeight != 0 ? out.stepHeight : 0.5f;
  out.approachRamp = numbers.Get("carut");
  out.attackRamp = numbers.Get("catut");
  out.obstacleDistance = numbers.Get("coad");
  out.obstacleRadius = numbers.Get("coar");
  out.obstacleHeight = numbers.Get("coao");
  out.groundDistance = numbers.Get("cogo");

  out.roundMoves = {numbers.Get("ims"), numbers.Get("sak1"), numbers.Get("sak2"), numbers.Get("sak3")};
  out.roundTurns = {numbers.Get("its"), numbers.Get("tsak1"), numbers.Get("tsak2"), numbers.Get("tsak3")};
  out.roundDashes = {numbers.Get("idas"), numbers.Get("dasafk"), numbers.Get("dasask"), numbers.Get("dasatk")};
  out.grabs = SameName(code->text, "Bosses: Sumo1");
  out.pulls = numbers.Get("sf");
  out.pullsFor = numbers.Get("msat");
  out.punchesFor = numbers.Get("bht");
  out.dashEvery = numbers.Get("btfl");
  out.dashVaries = numbers.Get("rtfl");
  out.summonEvery = numbers.Get("btfs");
  out.summonVaries = numbers.Get("rtfs");
  out.dashThrows = numbers.Get("dapbbm", 1);
  out.flinches = numbers.Get("oasnbm", 1);

  constexpr const char* kDamage[] = {"", "pdms1", "pdms2", "pdms3", "pdmu", "pdme", "pdmt", "pdmk", "pdmo", "pdmh", "pdms"};
  constexpr const char* kNudges[] = {"", "s1", "s2", "s3", "upp", "elb", "tac", "kick", "pou", "thr", "slam"};
  for (std::size_t i = 1; i < out.damage.size(); ++i) {
    out.damage[i] = numbers.Get(kDamage[i], 1);
    out.back[i] = numbers.Get((std::string("cnb_") + kNudges[i]).c_str(), kUsualBack[i]);
    out.up[i] = numbers.Get((std::string("cnu_") + kNudges[i]).c_str(), kUsualUp[i]);
  }

  if (const TextPart* const ground = actor.Find("grnd_y"))
    out.ground = static_cast<float>(ground->Number()) * scale;
  const TextPart* const shapes = actor.Find("cols");
  if (out.species == Species::Moddax || out.species == Species::Sliph || out.swims)
    for (const TextPart& shape : shapes ? shapes->parts : std::vector<TextPart>()) {
      const TextPart *const bone = shape.Find("bone"), *const place = shape.Find("pos"), *const size = shape.Find("size");
      if (!bone || bone->Number(-1) < 0 || !place || place->numbers.size() != 3 || !size)
        continue;
      Part part{static_cast<std::size_t>(bone->Number()), {}, static_cast<float>(size->Number()) * scale / 2};
      for (std::size_t i = 0; i < 3; ++i)
        part.place[i] = static_cast<float>(place->numbers[i]);
      out.parts.push_back(part);
    }
  if (out.species == Species::Rex) // his head, and his mouth: where the bone begins
    for (const TextPart& shape : shapes ? shapes->parts : std::vector<TextPart>())
      if (const TextPart *const bone = shape.Find("bone"), *const place = shape.Find("pos"), *const size = shape.Find("size");
          SameName(shape.text, "HEAD") && bone && bone->Number(-1) >= 0 && place && place->numbers.size() == 3 && size) {
        const Vector middle = {static_cast<float>(place->numbers[0]), static_cast<float>(place->numbers[1]), static_cast<float>(place->numbers[2])};
        const auto number = static_cast<std::size_t>(bone->Number());
        out.parts = {{number, middle, static_cast<float>(size->Number()) * scale / 2}, {number, {}, 0}};
      }
  if (out.species == Species::YabuMonster || out.species == Species::LastYabu) { // its head, and the medallion at its back; or his right hand
    constexpr float kMedallionRadius = 1; // of its own type
    const auto add = [&](const char* list, const char* name, float radius) {
      const TextPart* const all = actor.Find(list);
      for (const TextPart& shape : all ? all->parts : std::vector<TextPart>())
        if (const TextPart *const bone = shape.Find("bone"), *const place = shape.Find("pos"), *const size = shape.Find("size");
            SameName(shape.text, name) && bone && bone->Number(-1) >= 0 && place && place->numbers.size() == 3)
          out.parts.push_back({static_cast<std::size_t>(bone->Number()),
                               {static_cast<float>(place->numbers[0]), static_cast<float>(place->numbers[1]), static_cast<float>(place->numbers[2])},
                               size ? static_cast<float>(size->Number()) * scale / 2 : radius});
    };
    if (out.species == Species::LastYabu) {
      add("hotps", "wrist_r", 0);
    } else {
      add("cols", "BONE_HEAD", 0);
      add("hotps", "Medallion", kMedallionRadius);
    }
  }
  const auto isBody = [&](const TextPart& shape) { return !(out.swims || out.species == Species::Yabu) || (shape.Find("bone") && shape.Find("bone")->Number() < 0); };
  if (shapes)
    if (const auto body = std::find_if(shapes->parts.begin(), shapes->parts.end(), isBody); body != shapes->parts.end()) {
      const TextPart *const place = body->Find("pos"), *const size = body->Find("size");
      for (std::size_t i = 0; place && place->numbers.size() == 3 && i < 3; ++i)
        out.middle[i] = static_cast<float>(place->numbers[i]) * scale;
      if (size && size->Number() > 0)
        out.radius = std::clamp(static_cast<float>(size->Number()) * scale / 2, 0.05f, 20.0f);
    }
  if (out.species == Species::Mummy && shapes) { // one ball around its body and its legs, which stands where they stand
    float lowest = 0, widest = 0;
    for (const TextPart& shape : shapes->parts)
      if (const TextPart *const place = shape.Find("pos"), *const size = shape.Find("size"); place && place->numbers.size() == 3 && size) {
        const float half = static_cast<float>(size->Number()) / 2;
        lowest = std::min(lowest, static_cast<float>(place->numbers[1]) - half);
        widest = std::max(widest, std::fabs(static_cast<float>(place->numbers[0])) + half);
      }
    if (widest > 0) {
      out.radius = widest * scale;
      out.middle = {0, (lowest + widest) * scale, 0};
    }
  }

  out.transitions = Transitions::Read(actor);
  out.blink = BlinkNames::Read(actor);
  for (const TextPart& mode : modes->parts) {
    const CreatureMode number = mode.name == "mode" ? FindCreatureMode(mode.text) : CreatureMode::None;
    if (number == CreatureMode::None)
      continue;
    for (const TextPart& animation : mode.parts) {
      const TextPart* const file = animation.name == "anim" ? animation.Find("anim_file") : nullptr;
      if (!file || file->text.empty())
        continue;
      const auto get = [&](const char* name, double other) {
        const TextPart* const found = animation.Find(name);
        return static_cast<float>(found ? found->Number(other) : other);
      };
      const float speed = get("scal", 1);
      const int play = static_cast<int>(get("play", 0)); // 0 again and again, 1 once, 3 once and backwards
      out.clips[static_cast<std::size_t>(number)].push_back({FileName(file->text), speed > 0 ? speed : 1, play == 0, play == 3, std::max(get("freq", 100), 0.0f), mode.text, ExpressionNames::Read(actor, animation), 1, {}});
    }
  }
  return out;
}

} // namespace vexxed
