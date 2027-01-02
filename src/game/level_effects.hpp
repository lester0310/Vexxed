// The objects of a level with their links, and the particle effects that are there from the start: those of the links with
// the cause "Setup" and the event "SpawnParticle". It draws nothing.
//
//   1. LinkedLevel::Load reads the objects and their types.
//   2. SetupEffects gives the effects. `file` is a name for ParticleLibrary::Load.
//   3. Start an effect at PlaceEffect(...). If it follows, call PlaceEffect again each frame and move it there.
//
// MakeEffects does the same for an event that a LinkRunner gives while the game runs.
// The rules follow SpawnParticle and GetHotPoint in actor_grid_and_links.cpp, scene_level_management_suite.cpp and
// hud_ui_overlay_suite.cpp of Vexx Decompiled. See docs/notes/links.md.
#pragma once

#include "files/character.hpp"
#include "files/compiled_text.hpp"
#include "files/level.hpp"
#include "files/links.hpp"
#include "files/matrix.hpp"
#include "files/vector.hpp"
#include "files/paths.hpp"
#include "files/way_points.hpp"
#include "game/generators.hpp"
#include "game/sensors.hpp"
#include "game/level_fog.hpp"
#include "game/bounce.hpp"
#include "game/harm.hpp"
#include "game/key_lock.hpp"
#include "game/platform.hpp"
#include "game/region_push.hpp"
#include "game/facing.hpp"
#include "game/tilting.hpp"
#include "game/rope_bridge.hpp"
#include "game/level_lights.hpp"
#include "game/shadows.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

struct LinkedLevel {
  struct HotPoint { // a place on an object, where effects can start
    std::string name;
    std::string boneName;
    int bone = -1; // or below 0: it belongs to the object as a whole
    std::array<float, 3> position{};
  };
  struct Mode { // something that an object can do
    struct Clip {
      std::string animation, expressions{};
      float speed = 1, chance = 100;
      bool repeats = true, backwards = false;
    };
    std::string name;
    std::string animation; // the first one of it; the file
    float speed = 1;
    bool repeats = true;
    bool backwards = false; // play == 3: once and backwards
    std::uint32_t carried = 4; // see TakePose
    std::string expressions{}; // the face that plays together with it; may be empty
    std::vector<Clip> clips{}; // all anim entries with freq weights (CActor::GetModeAnimation)
  };
  // CPartInfo::ParseProperty: what the number FLAG of a shape means. Without any of its bits a shape does everything; with 1 all
  // but stopping at the level; with 2 it only stops at the level. The other bits are taken as they are.
  static constexpr std::uint8_t kStopsAtLevel = 8, kMeetsObjects = 16, kFeelsBlows = 64;
  static std::uint8_t ShapeFlags(int given) {
    auto flags = static_cast<std::uint8_t>(given);
    if ((flags & 0x7B) == 0)
      flags |= 0x78;
    if ((flags & 1) != 0)
      flags = static_cast<std::uint8_t>((flags | 0x78) & ~8);
    if ((flags & 2) != 0)
      flags = static_cast<std::uint8_t>((flags & ~0x78) | 8);
    return flags;
  }
  struct Ball { // a part of the shape of an object that is not a model, in its own space
    std::array<float, 3> middle{};
    float radius = 0;
    std::uint8_t flags = 0x78; // as ShapeFlags gives them
  };
  // Where the saved values keep whether this has been collected: a file as in LevelLinks::SavedName, and a number in it
  struct OwnValue {
    std::string file;
    int item = 0;
  };
  static constexpr std::uint32_t kPickup = 512; // of Type::kinds: Vexx takes it when he touches it

  // CBasicPhysics::SetMass and ParseProperty: a file that gives the weight 0 means that nothing moves the thing, and one below 0 that it
  // has none.
  static constexpr float kImmovable = 1e30f;
  static float MassFrom(double given) { return given == 0 || given >= kImmovable ? kImmovable : given < 0 ? 0 : static_cast<float>(given); }

  struct Type {
    std::string file;
    std::string code;  // ACTOR_CODE: the kind of object, such as BoxRegion
    std::string model; // name of the file; may be empty
    std::uint32_t kinds = 0; // the bits of its setting TYPE
    bool isWorld = false;    // it belongs to the level, and is lit like it
    int counters = 0;        // how many it has
    float health = 0;        // 0: nothing can damage it
    float maxHealth = 0, minDamage = 0; // CActorHealth: MaxHealth, MinDamage
    std::uint32_t renderFlags = 0;      // CActorDrawInfo: a_rnf
    float updateDistance = -1, updateArea = 0; // CActorUpdateInfo: au_d, au_a
    std::uint32_t updateFlags = 0;      // au_f
    float density = 0;                  // CFloatingPhysics density
    bool EntersRegions() const;         // whether regions notice it, if its settings do not tell
    std::uint32_t flags = 0; // A_FL: 1 Vexx can carry it, 2 he can use it, 4 he can push it
    float interest = 0;      // so near, Vexx looks at it. 0: never
    std::vector<Mode> modes;
    bool isCharacter = false; // its model has a skeleton: hot points with a bone move with it
    Vector scale{1, 1, 1};    // of all its objects, before their own
    float ground = 0;         // as in Level: the model of a character stands this much below its position
    std::vector<HotPoint> hotPoints;
    std::vector<Ball> balls; // only of pickups, and of Yabu's fire
    std::vector<Ball> touchBalls; // where Vexx touches something without a surface: a ball of fire, or a boulder that an event has made
    // Of what falls and rolls, and is neither a creature nor something that Vexx takes, such as a snowball
    float fallRadius = 0; // 0: it is no such thing
    // Of what an event makes and moves: the size of the ball that hits the world. 0: it goes through everything.
    float hitRadius = 0;
    float flyRadius = 0;  // the same for an object of the level, which flies once a link gives it a speed, such as the ball of the Breakout game
    bool goesOn = false;  // it hears of what it hits, but nothing stops it
    float elasticity = 1; // this part of its speed it keeps when it hits something
    float friction = 0;
    float mass = 1;       // 0: none; kImmovable: nothing moves it, which is what a file without a weight gives
    bool isBall = false; // Vexx can kick it, see kicked_balls.cpp
    // CActor::UpdateBasicPhysics: every thing that has a weight and a gravity falls in each frame, also one that has not moved yet. So
    // it lies on what is under it, and rides on it if that carries. Only what has a ball that stops at the level takes part: without
    // one a thing of the original falls through the level, or rests on a shape that the port does not have. Creatures, Vexx and rings
    // fall by their own code.
    bool FallsFromTheStart() const {
      const bool hasBall = fallRadius > 0 || (hitRadius > 0 && !goesOn) || flyRadius > 0 || !balls.empty();
      return hasBall && !creature && code != "Player" && code != kRing;
    }
    std::vector<Ball> targets; // only of what has no model and feels blows, see blow_targets.hpp
    float gravity = 0;       // of the usual one. Only spares fall.
    TypeLinks links;
    std::map<std::string, std::string> expressions; // see ExpressionNames::Files
    std::optional<TextPart> creature; // all its settings, if its code starts with "Creature:" or "Bosses:"
    std::optional<TextPart> widget;   // the same for a text or picture of a menu: its code is "Widget". Also for what hands out texts, see text_iterator.hpp
    std::optional<TextPart> camera;   // the same for what pulls the camera: "CameraAttractor", see camera_shots.hpp. "CameraCircle", "CameraPath" and "CameraVector", too
    std::optional<TextPart> portal;   // the same for "Portal", see portals.hpp
    std::optional<TextPart> referee;  // the same for that of the small game with rings, see ring_game.hpp
    Vector middle{}, size{};          // of the box around its model
  };
  // It is not carried along its path: it falls and bounces on the ground, and only its way over the ground follows the path (SlidesOnPath
  // with FreePathY). The two burning boulders in Timberdale do this. Without FreePathY it stays on the path like a bead on a wire: the rings of
  // the bouncers there, which jump up when Vexx is thrown and fall back.
  struct PathSlide {
    std::uint32_t pathId = 0; // 0: it does not
    float push = 0;           // metres per second
    bool warpsBack = false;   // from the end to the start
    bool isWire = false;
    float gravity = 0;        // only for a wire, of the usual one
  };
  struct Object {
    std::uint32_t id = 0; // that links use for it; 0: none
    std::string name;
    std::shared_ptr<const Type> type;
    Matrix place = kNoChange; // the same as Level::Object::place, but without `ground`
    LinkSet links;            // of this object alone
    // False if the object is hidden or invisible at first. Its effects run, but are not drawn until it is shown.
    bool showsEffects = true;
    RegionSettings region{}; // only for regions
    PlatformSettings platform{};
    TiltSettings tilt{};
    FacingSettings facing{};
    std::optional<RopeSettings> rope = {}; // of a "Spring Manager"
    HarmSettings harm{};
    BounceSettings bounce{};
    KeyLock lock{};
    std::optional<std::uint32_t> flags = {}; // its own A_FL, instead of that of its type
    // CBasicPhysics::ParseProperty: what the level gives this one object, instead of the values of its type. A level sets the weight and
    // the gravity of most of its crates and platforms to 0, so that they stay where they are.
    std::optional<float> mass = {}, gravity = {}, friction = {}, elasticity = {};
    float Mass() const { return mass.value_or(type->mass); }
    // CActor::UpdateBasicPhysics: only what has a weight falls, and what nothing can move has none.
    float Gravity() const { return Mass() > 0 && Mass() < kImmovable ? gravity.value_or(type->gravity) : 0; }
    float Friction() const { return friction.value_or(type->friction); }
    float Elasticity() const { return elasticity.value_or(type->elasticity); }
    float Weight() const { return Mass() < kImmovable ? Mass() : 0; } // on what carries it (HasMass of the original)
    bool isUsable = false; // Vexx uses it with the button for attacks
    float hiddenFor = 0; // seconds that it is hidden at first; below 0 until something shows it
    float heldFor = 0;   // seconds that it does not move at first; below 0 until something releases it
    bool isRendered = true, isSolid = true; // these settings; not whether it has a model or a shape
    bool isUpdated = true; // else it stands still until a link sets this
    bool spinsOnOwnAxes = false; // RelRot
    bool crushes = false; // Vexx, if it moves against him and he cannot get out of its way
    bool entersRegions = true; // the setting 32: regions notice it. Few things have it
    bool bounces = true, harms = true; // the settings 1 and 2: its bouncer and its damager work. A link can change them
    bool isOn = true; // else it waits until something turns it on: a region then tells nobody who is inside
    float opacity = 1;
    // What `place` is made of; angles in degrees
    std::array<float, 3> position{}, degrees{}, scale{1, 1, 1};
    std::array<float, 3> spin{}; // degrees a second: SPINX and the others are the seconds of one turn
    std::optional<TextPart> creature = {}; // the settings that only this creature has
    std::optional<TextPart> widget = {};   // those that only this widget has
    std::optional<TextPart> camera = {};
    std::optional<TextPart> portal = {};
    std::optional<int> counters = {};      // how many it has, if that is not as in its type
    std::optional<float> health = {};      // the same for this
    std::optional<float> maxHealth = {}, minDamage = {};
    std::optional<std::uint32_t> renderFlags = {};
    std::optional<float> updateDistance = {};
    std::optional<std::uint32_t> updateFlags = {};
    std::optional<float> interest = {};    // and this
    std::optional<GeneratorSettings> generator = {}; // if it is one, see generators.hpp
    int group = 0; // that the event "Group." shows and hides together; 0: none
    SensorSettings sensor{};
    std::uint32_t pathId = 0; // of the path that it follows from the start; 0: none
    PathSlide slide = {};
    OwnValue own = {};
    bool isSpare = false; // it is not there until the event "SpawnActor" or a generator needs one of its type
    std::shared_ptr<const Type> spareType = {}; // what it was at first, if it is a spare: the night can change `type`
    std::optional<LevelLight> light = {}; // if it is one
    SpotShadow shadow = {};
    std::optional<std::uint32_t> kinds = {}; // the bits of its own setting TYPE, instead of those of its type
  };

  std::vector<Object> objects; // the first one is the level itself
  std::vector<LevelPath> paths;
  WayPoints ways;
  LevelFog fog; // at the start
  std::optional<TextPart> ownVexx; // values of Vexx that are different in this level, see VexxSettings::Read
  float gravity = 1; // CLevelProperties
  Vector wind{};     // CLevelProperties
  // Types that creatures can change into, such as those of the night, by file. See NextTypeOf.
  std::map<std::string, std::shared_ptr<const Type>> laterTypes;

  static constexpr std::size_t kNone = static_cast<std::size_t>(-1);
  static constexpr char kClawFire[] = "data\\actors\\devices\\vexxfireball\\vexxfireball.atr"; // Vexx throws it
  static constexpr char kHealth[] = "data\\actors\\pickups\\health\\health.atr"; // what a creature leaves behind
  static constexpr char kRubble[] = "\\wall_block_pieces\\wall_block_piece1\\"; // part of the file: what stays of a broken block
  static constexpr char kRottenTile[] = "\\game2_fallingplatforms\\"; // the same: it takes the place of a tile of the small game, and falls
  static constexpr char kHeldGlow[] = "data\\actors\\creatures\\hobbletrod\\gloveglow\\gloveglow.atr"; // at both hands while something holds Vexx
  static std::string RingFile(const Type& type); // of what the referee of the small game with rings throws; or empty
  static bool IsFire(const Type& type); // of Yabu, or of the monster that he becomes
  static constexpr char kFireball[] = "Bosses: YabuSmallFireball"; // the code of what Yabu lets fall on Vexx
  static constexpr char kRing[] = "MiniGame: RingPickup"; // of the small game with rings
  static std::string SpawnedFile(const LinkEvent& event); // the type of what "SpawnActor" makes

  // As Level::Load. Objects whose type is not on the disc are left out.
  static std::optional<LinkedLevel> Load(const std::string& name, const Level::ReadFile& read, std::string& error);
  // The level with his head, which lies over the game while he speaks
  static constexpr char kDarbysHead[] = "\\huds\\darbypopuphead\\darbypopuphead.atr";
  // Adds the object whose links show Darby's messages and his head, and play his voice, once a value of Darbyhead.hst asks for it.
  void AddDarbysMessages(const Level::ReadFile& read);

  // The type that a creature becomes by this event, or null: "jcrespawn." with the name of a file
  std::shared_ptr<const Type> NextTypeOf(const LinkEvent& event) const;
  std::vector<Level::Object> Spares() const; // how those that have a model look
  std::vector<Level::Solid> SolidSpares() const; // those on which Vexx can stand
  std::size_t FindById(std::uint32_t id) const; // kNone if there is no such object
  // Null if there is no such path. Of several, the first counts.
  const LevelPath* FindPath(std::uint32_t id) const;
  const LevelPath* FindPath(std::string_view name) const;
  const LevelPath* RouteOf(std::size_t object) const; // of a creature that walks along a path; an addition of the port. Else null
  // The numbers of the objects that get an event or are asked by a condition; empty for those that only the running game knows.
  std::vector<std::size_t> FindTargets(LinkTarget target, std::uint32_t id, const std::string& name, std::size_t self) const;
};

struct EffectStart {
  // What becomes of the effect when its object ends; the parameter AR
  enum class AtEnd : std::uint8_t { Remove, Nothing, LetEnd, Leave };

  std::string file;     // data\particle\... with .eff or .par
  std::size_t source = 0; // the object with the link
  std::size_t target = LinkedLevel::kNone; // the object where it starts; kNone: not known before the game runs, see `targetKind`
  LinkTarget targetKind = LinkTarget::Object;

  float delay = 0, delayRange = 0; // seconds
  int repeats = 0;                 // how often after the first time; below 0 without end
  float chance = 0;                // percent, as in LinkEvent
  std::vector<LinkCondition> conditions; // of the link: it only starts if they hold, see LinkCause::Rule
  LinkCause::Rule rule = LinkCause::Rule::All;

  int hotPoint = -1; // in Type::hotPoints of the target
  bool follows = false;
  bool isRelative = false; // it takes the turn and the size of the target, not only the position
  bool usesOffset = false;
  std::array<float, 3> offset{}, degrees{};
  AtEnd atEnd = AtEnd::Remove;
  bool isAtSource = false;   // MimmicSource: it belongs to the target, but it is placed as the source is, with its size along z
  bool takesSpeed = false;   // it begins with the speed of its object
  bool endsWithMode = false; // removed when the target does something else
  bool atContact = false;    // at the point of a collision; the target does not matter then

  // Whether it must be moved each frame.
  bool MustMove() const { return follows && atEnd != AtEnd::Nothing; }
  // Whether it can be seen, as long as nothing hides or shows the target.
  bool IsShown(const LinkedLevel& level) const {
    return atEnd == AtEnd::Nothing || target >= level.objects.size() || level.objects[target].showsEffects;
  }
};

// The effects of all Setup links, in the order in which the game starts them. `delay` and the others are left to the caller.
std::vector<EffectStart> SetupEffects(const LinkedLevel& level);
// The effects of one SpawnParticle event of the object `self`: one for each target. Empty for other events.
std::vector<EffectStart> MakeEffects(const LinkedLevel& level, std::size_t self, const LinkEvent& event);

// Where the effect is. `object`: the place of the target now. `hotPoint`: that of its hot point, or null if it has none.
Matrix PlaceEffect(const EffectStart& effect, const Matrix& object, const Matrix* hotPoint);
// The same for an object as the level has it. A hot point on a bone is taken as if the character stood as its model is stored.
Matrix PlaceEffect(const EffectStart& effect, const LinkedLevel& level);

// The place of a hot point. If it has a bone, `bones` is what PoseBones gives for the character, or empty.
Matrix PlaceHotPoint(const LinkedLevel::Type& type, std::size_t hotPoint, const Matrix& object, const Character* character = nullptr,
                     const std::vector<Matrix>& bones = {});

} // namespace vexxed
