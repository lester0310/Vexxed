// Lets the objects of a level react while the game runs: it tells the links what happens (Vexx comes into a region, touches
// something or stands on it, a timer is over, ...), and does what their events say with the state of the objects. What can be
// seen or heard goes to an Output. Without graphics and sound.
//
//   LevelLinks links(level);
//   links.Update(passed, vexx, day, output); // once a frame; the first time also all links with the cause Setup
//
// Objects with nothing to do cost no time. Events that are not known are ignored.
// How objects move is in level_machines.cpp: along paths, driven by others, or by the events "Move" and "Turn".
// What Vexx can take, and objects that appear while the game runs, are in pickups.cpp.
// The rules follow actor_grid_and_links.cpp, actor_hierarchy_behavior_suite.cpp, actor_world_motion.cpp, actor_carriers.cpp,
// region.cpp, counters.cpp, channel_change_behaviour.cpp and the files of the events (see link_runner.hpp) of Vexx Decompiled.
// docs/notes/links.md tells which causes and events work.
#pragma once

#include "files/collision.hpp"
#include "game/platform.hpp"
#include "game/tilting.hpp"
#include "game/rope_bridge.hpp"
#include "files/matrix.hpp"
#include "files/vector.hpp"
#include "game/level_effects.hpp"
#include "game/link_runner.hpp"
#include "game/machine_formula.hpp"
#include "game/path_follower.hpp"

#include <optional>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vexxed {

class LevelLinks {
public:
  static constexpr std::size_t kNone = LinkedLevel::kNone;

  enum class FocusWay : std::uint8_t { Up, Down, Left, Right };
  // The buttons in the numbers of the cause "CoBu": bit 0 is its button 1. See level_menus.cpp for their names.
  struct Buttons {
    std::uint32_t pressed = 0, released = 0, held = 0; // `pressed` and `released`: since the last update
  };
  struct LevelChange { // CLinkEventToChangeLevel
    std::uint32_t actions = 0, options = 0; // the bits of DO and F
    std::string level, entrance;            // empty: the one with the link
  };

  // All objects go by their number in LinkedLevel::objects.
  struct Touch {
    std::size_t object;
    std::uint32_t types; // of the surface: Hit::types
  };
  struct Visitor { // Vexx, as he is now
    std::size_t object = kNone;
    Vector middle{};
    Matrix place = kNoChange;
    Vector velocity{};
    std::size_t ground = kNone; // on which object he stands
    std::size_t carrier = kNone; // the same, if it takes him along when it moves
    bool isOnGround = false;    // on whatever it is
    std::vector<Touch> touches; // what his body touches, also the ground
    struct Burning { // a surface that hurts him, such as lava
      std::size_t object;
      float damage; // a second; below 0 it heals
      HarmKind kind;
    };
    std::optional<Burning> burning{};
    struct Belt { // a surface that carries him
      std::size_t object;
      Vector speed; // along the axes of the object
    };
    std::optional<Belt> belt{};
    std::optional<Vector> eye{}; // where the camera is, which some regions wait for
    std::array<float, 3> eyeDegrees{}; // and its direction, for what follows it
    float health = 1;
    bool passes = false;        // he flies: he touches nothing, and regions do not notice him
    bool canTake = false;       // he takes the pickups that he touches
    std::string mode;           // what he does, see ModeName
  };

  // How an object is now
  struct State {
    Matrix place = kNoChange;
    Vector position{}, degrees{}, scale{1, 1, 1};
    Vector spin{}; // degrees a second
    Vector speed{}; // only of spares, see LinkedLevel::Object, and of balls
    float opacity = 1;
    float animationSpeed = 1; // times that of its mode
    float told = 0; // the last number that a sensor told it, see sensors.hpp
    float hiddenFor = 0; // seconds; below 0 until something shows it
    float heldFor = 0;   // seconds in which it does not go to other places; below 0 until something releases it
    bool isRendered = true, showsEffects = true, isSolid = true, isRemoved = false;
    bool isHiding = false; // a creature that nobody sees
    bool isGroupShown = true;
    bool isUpdated = true; // else it stands still, also its animation
    bool isOn = true;
    bool mayBeCarried = true; // the setting 0x100000, for things that Vexx can lift
    std::int8_t bounces = -1, harms = -1; // the settings 1 and 2, once a link has set them: 0 or 1. Below 0: as the level says
    std::uint32_t renderFlags = 0; // CActorDrawInfo::a_rnf
    float health = 0, maxHealth = 0, minDamage = 0; // CActorHealth
    std::string_view mode; // what it does; empty: nothing special

    bool IsActive() const { return !isRemoved && hiddenFor == 0; }
    bool IsDrawn() const { return IsActive() && isRendered && !isHiding && isGroupShown && opacity > 0; }
    bool ShowsEffects() const { return IsActive() && showsEffects && isGroupShown; }
    bool IsSolid() const { return IsActive() && isSolid; }
  };

  // What the player sees and hears of it. All functions may be called several times in one Update.
  class Output {
  public:
    virtual ~Output() = default;
    // Whether it is drawn, solid or shows its effects may have changed, see Get.
    virtual void ShowChange(std::size_t) {}
    virtual void Move(std::size_t) {} // it has a new place
    virtual void Remove(std::size_t) {} // for ever, with its effects and sounds
    virtual void SetMode(std::size_t, const LinkedLevel::Mode&) {}
    virtual void StartEffect(const EffectStart&) {} // the target is always known
    virtual void EndFollowing(std::size_t) {}       // the effects that belong to this object
    // The event "Play sound" for this target
    virtual void PlaySound(std::size_t, const LinkEvent&) {}
    // The volume (0 to 1) or the pitch (in cents) of the sound of this object with the number `slot`; 0 if there is none
    virtual float SoundValue(std::size_t, int /*slot*/, bool /*isPitch*/) { return 0; }
    virtual void SetSound(std::size_t, int /*slot*/, bool /*isPitch*/, float) {}
    virtual void PushCreature(std::size_t, const Vector& /*speed*/) {}
    // Lightning goes from the hot point `shpn` of one object to `thpn` of the other, or that which begins at `to` ends (without `turnon`).
    virtual void Lighten(std::size_t /*from*/, std::size_t /*to*/, const LinkEvent&) {}
    virtual void SetSoundCategory(std::size_t, float /*volume*/) {} // for all sounds of a kind, see SoundInfo::Category
    // The event "Screen flash" for this target
    virtual void StartFlash(std::size_t, const LinkEvent&) {}
    // The events "jatd" and "Damage" of this object: its animation strikes at this moment.
    virtual void Strike(std::size_t, const LinkEvent&) {}
    // The events "SpawnActor" and "Vel." of this object: it makes something new for which the level has no spares, or throws what it holds.
    virtual void Spawn(std::size_t, const LinkEvent&) {}
    virtual void Throw(std::size_t, const LinkEvent&) {}
    virtual void Say(std::size_t, const std::string& /*message*/, std::size_t /*subject*/ = kNone) {} // the event "Hey" to this object
    virtual void Command(std::size_t /*target*/, const Vector& /*place*/) {} // the event "jcmd" to a creature or Vexx
    // The event "jcrespawn.": this creature becomes one of another type. If it is its own type, it is dead and comes back later. Change its type in LinkedLevel after the Update, then call Renew.
    virtual void Become(std::size_t, const std::shared_ptr<const LinkedLevel::Type>&) {}
    // `kind`: see HarmKind. False: nothing can hurt him just now.
    virtual bool HurtVexx(std::size_t /*by*/, float /*amount*/, HarmKind) { return false; }
    virtual void HurtCreature(std::size_t, float /*amount*/) {}
    virtual void Heal(float) {}                   // Vexx
    virtual void ChangeVexx(const std::string& /*mode*/) {} // he shall do this
    // What an object with this radius hits on its way, and how far it comes, from 0 to 1
    struct Bump {
      float part = 1;
      Vector normal{};
      std::uint32_t types = 0; // of the surface
      std::size_t object = kNone; // to which it belongs, if that is an object of the level
    };
    virtual std::optional<Bump> FindBump(std::size_t /*object*/, const Vector& /*from*/, const Vector& /*way*/, float /*radius*/) { return std::nullopt; }
    virtual std::optional<Vector> FindHotPoint(std::size_t, int) { return std::nullopt; } // if it moves with his bones
    // A point of `fixed.to` as it is now, on its bone. Else it is taken as if the object were at rest.
    virtual std::optional<Matrix> PlacePoint(std::size_t, int) { return std::nullopt; }
    // Vexx goes to this level, at the object with the name `entrance`; if that is empty, to the start of the level.
    virtual void GoToLevel(const std::string& /*level*/, const std::string& /*entrance*/) {}

    // For menus, see level_menus.cpp
    // The levels that are open lie on each other, like menus over a level. Returns false if only GoToLevel is known here.
    virtual bool ChangeLevels(const LevelChange&) { return false; }
    // The event "Wdgt." or "WidText." for this widget
    virtual void ChangeWidget(std::size_t, const LinkEvent&) {}
    // The widget next to this one that can get the focus, or kNone. `goesAround`: after the last one comes the first
    virtual std::size_t FindFocus(std::size_t, FocusWay, float /*tolerance*/, bool /*goesAround*/) { return kNone; }
    virtual void SetFocusable(std::size_t, bool) {}
    // This name reaches an object of a menu, from `from`. What comes back is a name for `from`; empty: nothing
    virtual std::string AskIterator(std::size_t, std::size_t /*from*/, std::string_view /*name*/) { return {}; }
    // How often Vexx has hit this creature since it could last move, and how many creatures cannot move now because of him
    struct Stuns {
      int ofThis = 0, creatures = 0;
    };
    virtual Stuns CountStuns(std::size_t) { return {}; }
    virtual float ReadingTime(std::size_t /*widget*/) { return 0; } // seconds for the text that it shows now
    // The movie with this name begins; empty: the one that plays ends
    virtual void PlayMovie(std::size_t, const std::string& /*name*/, float /*volume*/) {}
    virtual void PauseMovie(bool /*paused*/) {}
    virtual void SetSoundMode(int /*mode*/) {} // 0 mono, 1 stereo, 2 surround
    virtual void UseMemoryCard(std::size_t, const LinkEvent&) {}
    // Puts Vexx somewhere: after a fall, or through a door. `degrees` as for objects: 0 looks towards smaller z.
    struct Flight {
      Vector to{};
      float seconds = 0;
      bool isArc = true;
      Vector velocity{}; // when !isArc
    };
    struct VexxOrder {
      std::optional<Vector> position; // of his middle
      std::optional<float> degrees;
      std::array<std::optional<float>, 3> speed; // to his right, up, and backwards
      std::array<std::optional<float>, 3> worldSpeed; // along x, y and z
      bool isHeld = false;                       // he stays where he is, even in the air
      bool isSeated = false;                     // he is fixed to an object, and only does what links tell him
      bool passes = false;                       // nothing is solid for him
      bool floats = false;                       // nothing pulls him down
      Vector push{};                             // a speed that comes to his own, such as from a steam vent
      Vector carry{};                            // it moves him along, but is not his own speed: a conveyor belt
      std::optional<Vector> knock;               // throws him on his back with this speed
      std::optional<float> health;               // 0 kills him
      std::optional<Flight> flight;              // he flies in an arc to a place
      float lockTime = 0;                        // seconds in which he cannot steer in the air
      bool IsEmpty() const { return !position && !degrees && !speed[0] && !speed[1] && !speed[2] && !worldSpeed[0] && !worldSpeed[1] && !worldSpeed[2] && !isHeld && !isSeated && !passes && !floats && !health && push == Vector{} && carry == Vector{} && !knock && !flight && lockTime == 0; }
    };
    virtual void OrderVexx(const VexxOrder&) {}
    // For scenes: the events "Camera", "jmsg" (a text) and "jhud" (bars above and below the picture)
    virtual void Direct(std::size_t, const LinkEvent&) {}
  };

  // Values of the saved game, by file and number. Those that are missing are 0.
  using SavedValues = std::map<std::pair<std::string, int>, int>;

  // `level` must stay as it is. `seed`: for all that is left to chance
  // `saved`: what happened in the levels before, so that a door that was opened there stays open
  explicit LevelLinks(const LinkedLevel& level, std::uint32_t seed = 1, SavedValues saved = {});

  // `vexx`: null if the level is only looked at. `day`: 0 is midnight, 0.5 noon
  void Update(float seconds, const Visitor* vexx, float day, Output& output);
  // Whether Vexx touched a pickup or a thing without a surface in the last update: CPlayerObject::HandleCollisionToActor hears of these too.
  bool IsTouchedByVexx() const { return m_isTouchedByVexx; }
  // When the bones have moved: what is fixed to a point of an object goes there.
  void FollowPoints(Output& output);
  // For the next Update. Only objects that listen to a controller feel them.
  void SetButtons(const Buttons& buttons) { m_buttons = buttons; }
  // Where the player holds the stick, from -1 to 1. Only objects that have the controller feel it, such as a sundial.
  void SetStick(float right, float forward) { m_stick = {right, forward}; }
  // The part of the day from 0 to 1, if a link has changed it since the last time
  // Bits of the cause "Level.", besides those that Update sends by itself. Vexx is on his way to another level:
  static constexpr std::uint32_t kLeaves = 2048, kLeavesThroughRift = 2048 | 8 | 16 | 32;
  void Leave(std::uint32_t bits, Output& output);
  // He has come out of a rift, or back to a level that waited for him. The links hear it with the next Update.
  void ComeOutOfRift() { m_comesOutOfRift = true; }
  void ComeBack() { m_updates = 1; }
  std::optional<float> TakeDay() { return std::exchange(m_newDay, std::nullopt); }
  // Tells all objects, for example that a movie has ended (VideoStream)
  void TellAll(const LinkTrigger& trigger, Output& output);
  // The object has a new type, and begins again as if the level began.
  void Renew(std::size_t object, Output& output);
  int Counter(std::size_t object, int number) const; // its counter with this number, from 1, or 0 if it has none
  // Vexx begins to do something else. For the objects that links have fixed to him
  void ChangeVexxMode(std::string_view from, std::string_view to, Output& output);
  // An event of the links that belong to his modes. They are followed where his animations are, and the level only does what concerns it.
  void HappenToVexx(const LinkEvent& event, Output& output);
  // The settings that a `Set` event can change on Vexx. The first two are done here, the others by the scene (SetVexx).
  struct VexxBits {
    static constexpr std::uint32_t kRendered = 64, kCollision = 128, kProtected = 8192, kNeverUpdates = 16384, kIsTarget = 0x40000;
    // CActor::UpdateBasicPhysics: without it nothing pulls him down. CPlayerObject::HeadTrackCallBack: he turns his head to things.
    static constexpr std::uint32_t kFalls = 4, kLooksAround = 0x2000000;
    // They change nothing for him: 2 lets a creature hurt (CPlayerAttack::ApplyCreatureAttack asks the creature), and with 0x80000
    // an object is updated however far it is, as he always is.
    static constexpr std::uint32_t kWithoutEffect = 2 | 0x80000;
    static constexpr std::uint32_t kAll = kRendered | kCollision | kProtected | kNeverUpdates | kIsTarget | kFalls | kLooksAround | kWithoutEffect;
  };
  // The original treats Vexx like any object: every event does to him what it does to a crate. The port gives him a list of what it
  // lets links do. This says what of an event that list leaves out, or nothing if all of it is done. ApplyToVexx warns with it once,
  // so a level that needs something missing says so: that was the fault behind the platforms that flip their bars.
  static std::string MissingForVexx(const LinkEvent& event);
  // The setting 2: its damager works, and as a creature it can hurt Vexx (CPlayerAttack::ApplyCreatureAttack).
  bool Harms(std::size_t object) const;
  static bool ChannelReachesVexx(int channel);
  // Vexx, who looks along `forward`, uses the thing before him. False: there is none
  bool Use(const Vector& position, const Vector& forward, Output& output);
  // The thing that Use would take, or kNone. It changes nothing: the buttons on a touchscreen ask.
  std::size_t FindUsable(const Vector& position, const Vector& forward) const;
  // Whether the player moves Vexx. A scene can take the controller away from him, let another object listen to it, or hide him.
  bool VexxListens() const { return m_vexx.object == kNone || (m_objects[m_vexx.object].listens && !m_isVexxHidden); }
  // A heart that he has taken opens the menu that saves the game. The one in the first level disappears before that. True once.
  bool TakeSaveWish() { return std::exchange(m_wantsSave, false); }
  // Whether the stick moves something else in place of Vexx, such as a sundial or the cannon of the airship
  bool StickSteers() const;
  static constexpr std::uint32_t kFasterButton = 0x80; // of the airship
  bool OthersFeel(std::uint32_t buttons) const; // whether something besides him has the controller and waits for one of them
  void LetVexxListen(bool listens = true) { if (m_vexx.object != kNone) m_objects[m_vexx.object].listens = listens; }
  std::size_t Focus() const { return m_focus; } // the widget that has it, or kNone
  // For a finger: the same as if the buttons had led there. False: nothing in this menu feels the buttons now.
  bool GiveFocus(std::size_t object, Output& output);
  bool FeelsHeld(std::size_t object, std::uint32_t buttons) const; // whether it does something for as long as one of them is held
  bool FeelsPressed(std::size_t object, std::uint32_t buttons) const; // the same when one of them is pressed
  // Also for a finger: the hearts of the menus that let the player choose one, see heart_choice.cpp. They count from 1; 0: there is none.
  int CountShownHearts() const;
  int ChosenHeart() const;
  std::array<std::size_t, 2> HeartObjects(int heart) const; // the red one and the black one, or kNone
  void ChooseBefore(int heart); // MenuButton::kRight then leads to this heart, with all that the menu does
  int Saved(const std::string& file, int item) const { return History(file, item); }
  // The key of a file in SavedValues, without the start of a name such as "$\\Data\\History\\Game.hst"
  static std::string SavedName(const std::string& file);
  // Takes over what another level has changed, and tells the objects
  void ShareSaved(const SavedValues& values, Output& output);
  // The shape of a ComplexRegion, such as a lake, is in a file. Until this gives it, nothing is inside.
  void SetRegionMesh(std::size_t object, std::shared_ptr<const CollisionMesh> mesh);
  // Tells whether a place is in water. Links ask it for the camera, for example before they end what it looks like under water.
  void SetWaterTest(std::function<bool(const Vector&)> isWater) { m_isWater = std::move(isWater); }
  // What something touches, as CActorGroundLinkConditional sees it: 1 the ground, 4 water, 8 only a film of water
  static std::uint32_t Touches(bool isOnGround, const Vector& place, const std::function<bool(const Vector&)>& isWater);
  static bool TouchFits(const LinkParameters& values, std::uint32_t touches);
  void SetSaved(const std::string& file, int item, int value); // without telling anybody
  // 1 American, 2 British, 3 French, 4 German, 5 Japanese, 6 Spanish, 7 Italian: game_language_settings.cpp
  int Language() const { return m_language; }
  void SetLanguage(int language) { m_language = language; }
  // What the saved values are in a new game. They must stay where they are.
  void SetFirstValues(const SavedValues* values) { m_firstValues = values; }
  // What Vexx has made in a level and left there, such as the heart for 100 shards: it lies there again when he comes back (the event
  // "jlspawn"). The list must stay where it is, and belongs to one level.
  struct LeftBehind {
    std::string type;
    Vector position{}, degrees{};
    LinkedLevel::OwnValue own;
  };
  // `forgetAll`: empties the lists of all levels. CJinxedGame::ResetHistories does that: after a death nothing is left anywhere.
  void SetLeftBehind(std::vector<LeftBehind>* left, std::function<void()> forgetAll = {}) {
    m_leftBehind = left;
    m_forgetLeftBehind = std::move(forgetAll);
  }
  // What the event "Hist" sets back when Vexx dies; see SavedGames::PassingValues
  void SetPassingValues(const SavedValues* values) { m_passingValues = values; }
  // The animation of an object went on, in seconds. For those in LinkedLevel::Type::links.timed; call it after Update.
  void Animate(std::size_t object, std::string_view file, float from, float to, Output& output);
  // A sound in a numbered place came to its end. `whose`: 0 of the object, 1 of the level, 2 of the game
  void EndSound(std::size_t object, int slot, int whose, Output& output);

  // The number of an object for LinkTrigger::other; 0: nobody
  static std::uint32_t OtherOf(std::size_t object) { return static_cast<std::uint32_t>(object + 1); }
  // For creatures, which decide themselves what they do: see src/creatures.
  void SetOpacity(std::size_t object, float opacity, Output& output);
  void MoveCreature(std::size_t object, const Vector& position, const Vector& degrees, float height, bool isHiding, Output& output);
  void SetCreatureMode(std::size_t object, std::string_view mode, Output& output);
  void Tell(std::size_t object, const LinkTrigger& trigger, Output& output);
  void SetSolid(std::size_t object, bool isSolid, Output& output);
  struct Rider { // a creature that stands on something
    std::size_t creature, ground;
    Vector position;
  };
  void SetRiders(std::vector<Rider> riders) { m_riders = std::move(riders); }
  void TellTouch(std::size_t object, std::size_t creature, Output& output); // a creature touches it
  // A blow of Vexx against the balls that he can kick. It goes from one point to another; each ball feels a `number` once.
  struct BallBlow {
    Vector from{}, to{};
    float radius = 0;
    int number = 0;
    float back = 0, up = 0; // the speeds that it gives
    Vector forward{0, 0, 1};
    bool isFromPoint = false; // it pushes away from `to`, not forward
  };
  // See carried_things.cpp. Lift: he takes something in front of him, if there is anything. `hands`: where it is between his hands; without
  // them he is still lifting it, for this long.
  bool Lift(const Vector& position, float yaw, Output& output);
  std::size_t FindCarriable(const Vector& position, float yaw) const; // what Lift would take, or kNone
  bool HasBurden() const;
  void MoveBurden(const Vector& position, float yaw, float liftTime, const std::optional<Matrix>& hands, float seconds, Output& output);
  void DropBurden(const Vector& position, float yaw, bool isThrown, Output& output);
  void StrikeBalls(const BallBlow& blow, const LinkTrigger& trigger, Output& output);
  void RemoveCreature(std::size_t object, Output& output);
  void RemoveCollected(Output& output); // the pickups that Vexx has taken since the level began
  // An object of this type appears, if LinkedLevel::Load has kept some of it.
  std::size_t Spawn(const std::string& type, const Vector& position, Output& output, const Vector& speed = {}); // its number, or kNone
  void Conceal(std::size_t object, bool isHidden, Output& output); // the events "Hide" and "Unhide"
  void LetThrough(std::size_t object, Output& output);            // nobody collides with it any more, until it appears again
  const State& Get(std::size_t object) const { return m_objects[object].state; }
  std::size_t HearsFrom() const { return m_hearsFrom; } // the object where a scene listens, or kNone: where Vexx is
  RegionPush PushAt(const Vector& point) const; // wind and currents for Vexx
  std::size_t SmallestRegionAt(const Vector& point) const; // index in m_regions, or kNone (CCreature::Begin with lear)
  bool IsInRegion(std::size_t region, const Vector& point) const;
  float RegionSignedDistance(std::size_t region, const Vector& point) const; // CRegion::SignedDistanceToBoundary (<0 inside)

  // Actor health, radius damage, update distance, passengers, stepping, physics, collisions, and link transfer (level_actors.cpp)
  bool DamageObject(std::size_t object, float amount, Output& output, std::size_t source = kNone);
  void DamageInRadius(const Vector& center, float radius, float amount, Output& output, std::size_t source = kNone);
  Vector UpdateReferencePoint() const;
  bool IsWithinUpdateDistance(std::size_t object) const;
  void AddPassenger(std::size_t carrier, std::size_t passenger);
  void RemovePassenger(std::size_t carrier, std::size_t passenger);
  bool ShouldBeCarriedBy(std::size_t passenger, std::size_t carrier) const;
  bool StepObject(std::size_t object, const Vector& way, float stepHeight, Output& output);
  void NudgeObjects(std::size_t a, std::size_t b, Output& output);
  bool TurnObject(std::size_t object, const Vector& deltaDegrees, Output& output);
  bool ScaleObject(std::size_t object, const Vector& newScale, Output& output);
  float EstimateDepth(std::size_t object) const;
  void TakeLinksFrom(std::size_t target, std::size_t source);
  LinkedLevel::Mode PickMode(const LinkedLevel::Mode& mode);
  std::size_t FingerOf(std::size_t object) const { return m_objects[object].finger; } // to what it points; kNone
  std::size_t SpawnedBy(std::size_t object) const { return m_objects[object].spawned; } // the last one, or kNone
  const std::vector<std::size_t>& CarriedBy(std::size_t object) const { return m_objects[object].carried; }
  const LevelFog& Fog() const { return m_fog; }
  LevelLights Lights() const;
  const SavedValues& Saved() const { return m_history; }
  std::size_t CountActive() const { return m_active.size(); } // objects that have something to do each frame

  // The objects that events can show, make solid or let do something else, although they are not or do not at first
  static std::vector<bool> FindShownLater(const LinkedLevel& level);
  static std::vector<bool> FindModeChanges(const LinkedLevel& level);
  // The files with the texts that its scenes show
  static std::set<std::string> FindTextFiles(const LinkedLevel& level);
  // Whether touching the object can do anything
  static bool FeelsTouch(const LinkedLevel::Object& object);
  // Does an object of these kinds take Vexx along when it moves? `up`: the height of the direction of its surface under his feet
  static bool CarriesVexx(std::uint32_t kinds, float up);
  static bool Carries(std::uint32_t kinds); // anything that comes to rest on it
  static bool FeelsCreatures(const LinkedLevel::Object& object); // when they touch it

private:
  class Host;
  friend class Host;


  struct Change { // of a channel, over some time: CChannelChangeBehaviour
    int channel, kind, curve;
    float value, low, high, duration, bounce;
    float start = 0, applied = 0, time = 0;
  };
  struct Drive { // a channel of another object follows those of this one: CMachineConnection of the kind kChannel
    std::size_t target;
    MachineFormula formula;
    // What changes are measured from. For a formula that sets a position, they stay as they were at the beginning.
    Vector position{}, degrees{}, targetPosition{};
  };
  struct Fixed { // this object is fixed to another, and moves with it
    std::size_t to = kNone;
    bool turns = false, isNew = false; // turns with the other; new: not yet at its place
    Vector offset{};      // in the space of the other
    Matrix turn = kNoChange; // after that of the other
    int point = -1;          // the hot point of the other where they meet
    Vector joint{};          // the point of this one that is there, in its own space
  };
  struct Rod { // two parts of a machine that meet at a pin, see machine_rods.cpp
    std::size_t from, to;
    bool isWheelToRod, isPiston;
    Vector sourcePin{}, targetPin{}; // where they meet, in the space of each
    float length = 0;                // from pin to pin; 0: not yet measured
  };
  struct Motion { // of the events "Move" and "Turn": CMoveBehaviour and CTurnBehaviour
    enum class Kind : std::uint8_t { Position, Start, Follow, SpeedUp }; // Start: where the target was at first
    bool isTurn = false;
    Kind kind = Kind::Position;
    std::size_t target = kNone;
    float duration = 0, speed = 0;
    Vector offset{};
    bool isLocal = false; // the offset goes along the axes of the target
    int hotPoint = -1;
    float time = 0;
    Vector start{}, end{}; // positions, or degrees
    float heading = 0;     // of a turn, from where it stood when the turn began
    Vector wanted{};       // SpeedUp: the speed that it gets first,
    float untilWanted = 0; // and when
    bool isStopped = false; // by what it hits
    float gravity = 0;      // it flies in an arc: the event "Vel."
  };
  struct Object {
    explicit Object(LinkRunner links) : runner(std::move(links)) {}
    LinkRunner runner;
    State state;
    bool isWorking = false; // in m_active
    int loop = 1;           // which round of its animation it is
    float timer = 0;        // seconds; 0: it is off
    std::vector<int> counters;
    std::optional<Vector> walked; // where a creature was in the last step, and
    float walkSpeed = 0;          // how fast it went, once somebody asks
    bool faces = false; // it turns to where it moves
    std::optional<float> faced; // its yaw when FacingSettings turned it last
    float squashed = 1; // the height that MoveCreature gave it
    bool holdsCounters = false;
    std::vector<Change> changes;
    PathFollower follower;
    std::optional<LevelPath> slidePath; // by its length, see LinkedLevel::PathSlide
    float slid = 0;                     // metres along it
    bool hasDropped = false;            // onto the first floor, since it began to slide
    std::vector<Drive> drives;
    std::vector<Motion> motions;
    Fixed fixed;
    std::vector<std::size_t> carried; // objects that are fixed to this one
    bool isPlacing = false;
    bool listens = false; // to a controller
    KeyLock lock;
    LinkedLevel::OwnValue own;
    float gravity = 0;
    std::size_t spawned = kNone; // the last object that it has made
    std::string givenName;       // of the event that has made it
    std::size_t finger = kNone;  // the one to which it points: the event "Finger"
  };
  std::function<bool(const Vector&)> m_isWater;
  struct Region {
    enum class Shape : std::uint8_t { Box, Sphere, Cylinder, Mesh };
    std::size_t object;
    Shape shape;
    Matrix inverse = kNoChange;
    bool isWatched; // it has links for those who come and go
    bool isInside = false, hasCamera = false;
    std::vector<std::size_t> added, removed; // in m_regions: parts of it, and holes in it
    bool isPart = false; // of another one, which does everything for it
    std::shared_ptr<const CollisionMesh> mesh = nullptr; // see SetRegionMesh
  };

  struct Ball {
    std::size_t object;
    int struck = 0; // the number of the last blow
    bool isTouched = false;
  };
  // An object, not Vexx, for which a region waits.
  struct Visit {
    std::size_t region, object; // `region` in m_regions
    bool isInside = false;
  };

  struct Platform {
    std::size_t object;
    const PlatformSettings* settings;
    Sinker sinker;
    float untilEntered = 0, untilLeft = 0; // seconds until it answers; 0: it does not wait
  };

  struct Tilting {
    std::size_t object;
    Tilter tilter;
  };

  // Platforms: see level_platforms.cpp
  Tilting* TiltingOf(std::size_t object); // null if weight does not turn it
  void CarryPassengers(std::size_t carrier, const Matrix& delta);
  void ApplyFloatingPhysics(std::size_t object, float seconds);
  const Tilting* TiltingOf(std::size_t object) const { return const_cast<LevelLinks*>(this)->TiltingOf(object); }
  void ForEachRider(std::size_t ground, const std::function<void(const Vector& place, float mass)>& act) const; // Vexx, too
  void LandOnTilting(Tilting& one);
  void UpdateTilting(float seconds);
  Platform* PlatformOf(std::size_t object); // null if it does nothing
  void EnterPlatform(std::size_t object);
  void LeavePlatform(std::size_t object);
  void SwitchPlatform(std::size_t object, bool isOn);
  void AnswerEntering(Platform& platform);
  void AnswerLeaving(Platform& platform);
  void DropPlatform(const Platform& platform);
  bool LandsPlatform(const Platform& platform, const Vector& way); // it falls this way, and something stops it
  bool BringPlatformBack(const Platform& platform); // false: Vexx is in its place
  bool IsVexxInside(const Platform& platform) const;
  void UpdatePlatforms(float seconds);
  struct Rope {
    std::size_t object;
    RopeBridge bridge;
  };
  void JoinRope(std::size_t plank, std::size_t rope, const LinkParameters& values); // "RegSrng"
  void UpdateRopes(float seconds);

  // Objects that hurt Vexx: see level_harms.cpp
  struct Harm {
    std::size_t object;
    const HarmSettings* settings;
    std::size_t region = kNone; // in m_regions; kNone: something solid
    float untilNext = 0;        // seconds until it can hurt again
    bool isTouched = false;
  };
  // The settings 1 and 2 of CActor::HandleCollisionToActor: they, not "turned on", say whether a bouncer and a damager work.
  bool Bounces(std::size_t object) const;
  static void SwitchWorks(State& state, std::uint32_t on, std::uint32_t off);
  void HurtVexx(Harm& harm, float amount);
  void HurtCreatures(Harm& harm, float amount);
  void HurtObjects(Harm& harm, float amount);
  struct Bounce {
    std::size_t object;
    const BounceSettings* settings;
    float untilNext = 0; // seconds until it can push again
  };
  void UpdateBounces(float seconds);
  struct Sensor {
    std::size_t object;
    const SensorSettings* settings;
    float value = 0;
    std::size_t listener = kNone;
  };
  void UpdateSensors();
  Sensor* SensorOf(std::size_t object); // null if it is none
  void UpdateHarms(float seconds);
  void PushAround(std::size_t self, const LinkParameters& values);

  void Handle(std::size_t object, const LinkTrigger& trigger);
  void Handle(std::size_t object, CauseKind kind);
  LinkTrigger TriggerByVexx(CauseKind kind) const;
  LinkTrigger TriggerBy(std::size_t object, CauseKind kind) const;
  void FindVisits();
  void UpdateVisits();
  void HandleForAll(const LinkTrigger& trigger);
  void Begin();
  void UpdateDay();
  void UpdateRegions();
  void UpdateTouches();
  void UpdateObject(std::size_t object, float seconds);
  void Hold(std::size_t object, float seconds); // 0 releases it
  void Work(std::size_t object); // from now on it is updated each frame, until it has nothing more to do
  bool IsIdle(const Object& object) const;

  std::vector<std::size_t> FindTargets(LinkTarget target, std::uint32_t id, const std::string& name, std::size_t self,
                                       std::uint32_t other) const;
  void Happen(std::size_t self, const LinkEvent& event, std::uint32_t other);
  void Apply(std::size_t self, const LinkEvent& event, std::size_t target, std::uint32_t other);
  std::optional<bool> Holds(std::size_t self, const LinkCondition& condition, std::uint32_t other) const;
  bool Accepts(std::size_t object, const LinkCause& cause, const LinkTrigger& trigger) const;
  void TellSaved();

  void StartEffects(std::size_t self, const LinkEvent& event, std::uint32_t other);
  void ChangeState(std::size_t object, const State& next); // tells the output what is different
  void SetPlace(std::size_t object);
  void Remove(std::size_t object);
  void LeaveBehind(std::size_t object);
  void BringBack();
  void Reset(std::size_t object);
  void SetTimer(std::size_t object, const LinkParameters& parameters);
  void ChangeCounter(std::size_t object, const LinkParameters& parameters);
  void SetCounter(std::size_t object, std::size_t counter, int value);
  void ChangeMode(std::size_t object, const LinkParameters& parameters);
  void ChangeHistory(std::size_t target, const LinkParameters& parameters);
  void ChangeLevel(const LinkParameters& parameters);
  bool m_wantsSave = false;
  void ChangeChannel(std::size_t object, const LinkParameters& parameters);
  void MergeRegion(std::size_t source, std::size_t target, bool isHole);
  void RunCommand(std::size_t self, const LinkEvent& event, std::size_t target, std::uint32_t other);
  bool AdvanceChange(std::size_t object, Change& change, float seconds); // false: it is over
  float GetChannel(std::size_t object, int channel) const;
  Vector FullSize(std::size_t object) const; // what the size 1 means for it
  const LevelLight* LightOf(std::size_t object) const; // null if it is none
  bool CanBeThrown(std::size_t object) const;
  void SetChannel(std::size_t object, int channel, float value);
  void AddToChannel(std::size_t object, int channel, float value, float low, float high);
  std::optional<float> ReadChannel(std::size_t object, int channel) const; // for conditions, which count them differently

  // In level_machines.cpp
  bool Handles(std::size_t self, const LinkEvent& event, std::size_t target, std::uint32_t other); // false: another event
  std::size_t FindSource(std::size_t self, const LinkEvent& event, std::size_t target, std::uint32_t other) const;
  void StartPath(std::size_t object, const LevelPath& path);
  void ChangePath(std::size_t object, const LinkParameters& parameters);
  void PlaceOnPath(std::size_t object);
  void AdvancePath(std::size_t object, float seconds);
  void Damage(std::size_t self, const LinkEvent& event, std::uint32_t other); // an event of something that is no creature
  float SpeedOf(std::size_t object) const; // metres a second
  void Face(std::size_t object, const Vector& movement, float seconds); // see FacingSettings
  void Connect(std::size_t source, std::size_t target, const LinkParameters& parameters);
  void Disconnect(std::size_t source, std::size_t target, const LinkParameters& parameters);
  void Attach(std::size_t source, std::size_t target, const LinkParameters& parameters);
  void Detach(std::size_t object);
  void ReadVexx(); // his place, before the links change it
  void ApplyToVexx(const LinkEvent& event);
  Matrix PointOf(std::size_t object, int point) const;
  void FollowOther(std::size_t object); // takes the place that belongs to it on the object to which it is fixed
  void AdvanceDrives(std::size_t object, float seconds);
  std::optional<MachineFormula::Input> ReadInput(std::size_t object, const Drive& drive, int channel) const;
  void WriteOutput(const Drive& drive, float value);
  void StartMotion(std::size_t self, const LinkEvent& event, std::size_t source, std::size_t target);
  void StartFlight(std::size_t self, const LinkEvent& event, std::size_t source, std::size_t target);
  std::size_t SelectObject(int which, std::size_t self, std::size_t source, std::size_t target) const;
  Vector FindEnd(const Motion& motion) const; // the point where it moves or looks
  bool AdvanceMotion(std::size_t object, Motion& motion, float seconds); // false: it is over
  Vector PositionOf(std::size_t object) const;

  // In pickups.cpp
  void TakePickups();
  float BallRadius(std::size_t object) const;
  void PushBalls();
  void SlideAlongPath(std::size_t object, float seconds);
  void SlideOnWire(std::size_t object, float seconds);
  void Spin(std::size_t object, const Vector& turn);
  void AddRod(std::size_t source, std::size_t target, int sourcePoint, int targetPoint, int type);
  void UpdateRods();
  void PushRod(const Rod& wheel, Rod& rod);
  void TurnBall(std::size_t object, const Vector& speed, float seconds);
  bool IsTouched(std::size_t object, const std::vector<LinkedLevel::Ball>& balls) const; // by Vexx
  void AddTouchedBalls();
  bool IsCollected(std::size_t pickup) const;
  // A small number of each object that stays when Vexx leaves the level or dies, but is not saved, such as "he has taken it".
  // They are kept between the saved values, with the file of the level as their file.
  int InstanceValue(std::size_t object) const;
  void SetInstanceValue(std::size_t object, int value);
  void ForgetInstanceValues();
  void ForgetLeftBehind();
  std::pair<std::string, int> ValueOf(std::size_t object, const std::string& file, int item) const; // without them, its own
  void Spawn(std::size_t self, const LinkEvent& event, std::size_t target);
  void SpawnAtCamera(std::size_t self, const LinkEvent& event);
  void FollowCamera();
  bool HitOnTheWay(std::size_t object, const Vector& before);
  void DropOnVexx(std::size_t fireball);
  bool CanAppear(const std::string& type) const; // whether "SpawnActor" can make one
  std::size_t Appear(const std::string& type, const Vector& position, const Vector& degrees, std::size_t maker); // kNone: there is no spare
  void Fly(std::size_t object, float seconds);
  void Collide(std::size_t object, std::size_t other, std::uint32_t types); // tells both. `other`: see Bump::object
  void Roll(std::size_t object, Vector way, float radius, float seconds);

  // In heart_choice.cpp
  void ChooseHeart(int action, std::size_t source, std::size_t target);
  void ShowHearts(int world, int heart, std::size_t text);
  bool PointAtHeart(int heart); // false: there is none in this menu
  void PointFinger(std::size_t source, std::size_t target, const LinkParameters& parameters);
  bool Feels(std::size_t object, std::uint32_t buttons, int how) const;
  std::size_t FindByName(const std::string& name) const; // the first one, or kNone
  void TellName(std::size_t object, const char* name);

  // In level_menus.cpp
  bool HandlesMenu(const LinkEvent& event, std::size_t target); // false: another event
  void ChangeFocus(std::size_t target, const LinkParameters& parameters);
  void ChangeController(std::size_t target, const LinkParameters& parameters);
  void CopyHistory(const LinkParameters& parameters);
  Vector FirstSpeed(const LinkEvent& event, std::size_t source, std::size_t target, std::size_t made) const;
  void Calculate(std::size_t target, const LinkParameters& parameters);
  void UpdateButtons();
  bool FitsButtons(const LinkParameters& cause) const;
  bool FitsVideoStream(const LinkParameters& cause, std::string_view name) const;
  std::optional<bool> HoldsForConsole(const LinkCondition& condition) const;
  void SetHistory(const std::string& file, int item, int value, bool isQuiet);
  void DoSpecialCase(const LinkParameters& parameters, std::size_t source, std::size_t target);
  void ChangeGroup(const LinkParameters& parameters, std::size_t target);
  void ResetHistory(const std::string& file, int item, bool isQuiet); // item 0: the whole file

  bool Contains(const Region& region, const Vector& point, int depth) const;
  int History(const std::string& file, int item) const;
  float Random(float low, float high);

  const LinkedLevel& m_level;
  std::vector<Object> m_objects;
  std::unordered_map<std::uint32_t, std::size_t> m_byId;
  std::vector<std::size_t> m_active;
  std::size_t m_advancing = kNone; // whose waiting events happen now
  std::vector<Region> m_regions;
  struct Pusher {
    std::size_t region; // in m_regions
    std::optional<LevelPath> path;
  };
  std::vector<Pusher> m_pushers;
  std::vector<Visit> m_visits;
  std::vector<Ball> m_balls;
  std::vector<Rod> m_rods;
  std::vector<std::size_t> m_pickups, m_touchBalls, m_spares, m_atCamera;
  std::size_t m_hearsFrom = kNone;
  std::vector<std::size_t> m_soundObjects, m_dayObjects, m_historyObjects, m_buttonObjects, m_usables, m_carriables;
  std::size_t m_burden = kNone; // what Vexx carries
  Buttons m_buttons;
  Output::VexxOrder m_order; // since the last frame
  std::vector<Platform> m_platforms;
  std::vector<Tilting> m_tilting;
  std::vector<Rope> m_ropes;
  std::vector<Harm> m_harms;
  std::vector<Bounce> m_bounces;
  std::vector<std::size_t> m_damageable, m_bounceable;
  bool m_damageableReady = false, m_bounceableReady = false;
  std::vector<Sensor> m_sensors;
  float m_fallSpeed = 0; // Vexx's speed upwards in the frame before
  std::size_t m_deity = kNone, m_focus = kNone, m_previousFocus = kNone;
  std::size_t m_heartChooser = kNone; // the object whose counters hold the world and the heart
  std::array<std::size_t, 5> m_fingers{kNone, kNone, kNone, kNone, kNone}; // of the level
  int m_language = 2; // British
  const SavedValues* m_firstValues = nullptr;
  std::vector<LeftBehind>* m_leftBehind = nullptr;
  std::function<void()> m_forgetLeftBehind;
  const SavedValues* m_passingValues = nullptr;
  SavedValues m_history;
  LevelFog m_fog = m_level.fog;
  std::vector<std::pair<std::size_t, LevelLight>> m_lights; // with their objects
  LevelTuning m_tuning;
  std::array<float, 10> m_calculator{}; // M1 to M10
  std::minstd_rand m_random;
  int m_updates = 0;
  bool m_comesOutOfRift = false;
  std::array<float, 2> m_stick{};
  std::optional<float> m_newDay;
  float m_day = 0.5f;
  int m_minute = -1; // of the day, at the last update
  bool m_stepsDay = false; // a link has set the time: the clock goes there minute by minute
  std::size_t m_ground = kNone;
  std::vector<Rider> m_riders;
  std::vector<std::pair<std::size_t, std::size_t>> m_passengers; // (carrier, passenger) for loose objects & creatures
  Visitor m_vexx; // kNone if he is not there
  bool m_isTouchedByVexx = false;
  bool m_isVexxHidden = false; // by the event "Hide", until something shows him
  bool m_vexxFalls = true;     // the setting 4
  // What a link orders can lead to another call from outside before the first one is over: a creature strikes with its
  // animation, and is told that it hit Vexx. So each call leaves the output as it found it.
  class OutputInUse {
  public:
    OutputInUse(LevelLinks& links, Output& output) : m_links(links), m_before(std::exchange(links.m_output, &output)) {}
    ~OutputInUse() { m_links.m_output = m_before; }
    OutputInUse(const OutputInUse&) = delete;
    OutputInUse& operator=(const OutputInUse&) = delete;

  private:
    LevelLinks& m_links;
    Output* m_before;
  };
  Output* m_output = nullptr; // only during a function
};

// Where the pin of a driven wheel has to go, seen from the wheel, which turns around its Y axis. `start`: the other end of the rod. `pin`: where
// it is now. `wheels`: from the driving wheel to this one. Nothing: there is no such place.
std::optional<Vector> PlacePin(const Vector& start, const Vector& pin, float rodLength, bool isParallel, const Vector& wheels);

// Tips Vexx's bones and makes them smaller, as links have set his object (the channels 7, 9 and 16). Mostly nothing
void LeanAndSize(const LevelLinks::State& vexx, std::vector<Matrix>& bones);
std::optional<Matrix> TurnAlong(float mass, const Matrix& before, const Matrix& change, float fraction); // see level_vexx_links.cpp
} // namespace vexxed
