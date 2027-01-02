// Shows what the links of a level do: hides, shows and moves its objects, makes them solid or not, and starts their effects.
// LevelLinks decides what happens; this only carries it out with everything that is drawn.
//
//   1. AddModels, AddCharacters and AddSolid tell where the objects are, then LoadEffects reads what can start later.
//   2. Each frame: Animate for the animations, then Update.
#pragma once

#include "animation/pose.hpp"
#include "audio/level_sounds.hpp"
#include "collision/solid_world.hpp"
#include "files/level.hpp"
#include "game/blow_targets.hpp"
#include "game/level_effects.hpp"
#include "game/level_links.hpp"
#include "game/screen_flash.hpp"
#include "particles/lightning.hpp"
#include "player/vexx.hpp"
#include "player/vexx_posture.hpp"
#include "video/character.hpp"
#include "video/model.hpp"
#include "video/particle_effects.hpp"

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

class LevelReactions : private LevelLinks::Output, private ParticleWorld::Surroundings {
public:
  // Everything must stay where it is as long as this exists; the lists may become longer.
  struct Scene {
    const LinkedLevel& level;
    std::vector<PlacedModel>& models;
    std::vector<PlacedCharacter>& characters;
    SolidWorld& solids;
    ParticleEffects& effects;
    ScreenFlashes& flashes;
    // The bones of a character in `characters` as they are now; empty: at rest
    std::function<const std::vector<Matrix>&(std::size_t character)> bones;
    // It does something else from now on. Each object that can do this is alone in its place in `characters`.
    std::function<void(std::size_t character, const LinkedLevel::Mode&)> setMode;
    std::function<void(const std::string& level, const std::string& entrance)> goToLevel; // see LevelLinks::Output
    LevelLinks::SavedValues saved{};
    // The animation of an object strikes. `place`: that of the hot point which the event names
    std::function<void(std::size_t object, const LinkEvent&, const Matrix& place)> strike{};
    // See LevelLinks::Output.
    std::function<void(std::size_t object, const LinkEvent&)> spawn{}, throwIt{};
    std::function<void(std::size_t object, const std::shared_ptr<const LinkedLevel::Type>&)> become{};
    std::function<void(std::size_t object, const std::string& message, std::size_t subject)> say{}; // subject: whom it is about, or kNone
    LevelLinks::Output* menus = nullptr; // gets what only menus can do; must stay where it is
    std::function<void(const LevelLinks::Output::VexxOrder&)> orderVexx{};
    std::function<bool(std::size_t object, float amount, HarmKind)> hurtVexx{};
    std::function<void(std::size_t object, float amount)> hurtCreature{};
    std::function<void(std::size_t object, const Vector& speed)> pushCreature{};
    std::function<void(float health)> heal{};              // Vexx
    std::function<void(const std::string& mode)> changeVexx{}; // he shall do this
    std::function<std::string_view()> vexxMode{}; // what he does now
    std::function<void(std::size_t object, const LinkEvent&)> direct{}; // see LevelLinks::Output
    std::function<LevelLinks::Output::Stuns(std::size_t object)> countStuns{};
    // A particle of the object `owner` makes this object here. It is called while the particles move, so nothing may start yet.
    std::function<void(std::size_t owner, const std::string& file, const Vector& place)> bear{};
    std::function<void(std::size_t object, const Vector& place)> command{};
  };
  struct Vexx {
    const vexxed::Vexx& body;
    Matrix place; // Play::Place
    std::size_t object;
    const Character* character; // how he looks, and his bones as they are now
    const std::vector<Matrix>* bones;
    Matrix eye; // the place of the camera
  };

  explicit LevelReactions(Scene scene);

  // `objects`: their numbers in the level. All of them look like this model. Also says where they are.
  void AddModels(std::size_t model, std::vector<std::size_t> objects) { Add({false, model, std::move(objects)}); }
  void AddCharacters(std::size_t character, std::vector<std::size_t> objects) { Add({true, character, std::move(objects)}); }
  // `solid`: its number in SolidWorld. A ghost never stops anybody.
  void AddSolid(std::size_t object, std::size_t solid, bool isGhost);
  void SetSolid(std::size_t object, bool isSolid) { m_links.SetSolid(object, isSolid, *this); }
  // The solid shapes that move with the bones of a character of the scene
  void PoseSolids(std::size_t character, std::vector<Matrix> bones);
  // For a creature that carries something solid, which stops only Vexx: while it moves itself, that must not be in its way.
  void SetBurdenSolid(std::size_t carrier, bool isSolid);
  // Reads all effects that a link can start. The game would stop for a moment if it did that later.
  void LoadEffects(const ParticleEffects::Files& files);

  // `file`: the animation of this character. It went on from one time to another, in seconds.
  void Animate(std::size_t character, std::string_view file, float from, float to);
  // Whether its animation stands still, because a link stops all objects that look like it
  bool Rests(std::size_t character) const;
  float AnimationSpeed(std::size_t character) const; // times the usual one
  // Vexx strikes: a ball goes from one point to another, and the objects in its way feel it that have links for this. Not
  // creatures: they have rules of their own. `attack`: AttackKind. `number`: each attack is felt only once.
  struct ObjectBlow {
    Vector from{}, to{};
    float radius = 0;
    int attack = 0, number = 0;
    float damage = 0;
    std::uint32_t vexx = 0; // LevelLinks::OtherOf him
    float back = 0, up = 0; // speeds that it gives
    Vector forward{};       // where he looks
    bool isFromPoint = false; // it pushes away from `to`
  };
  void Feel(const ObjectBlow& strike);
  // Whether something solid stops his claws on this way. What has health gives way.
  bool StopsBlow(const Vector& start, const Vector& way, float radius) const;
  // Before the frame is drawn. `day`: 0 is midnight, 0.5 noon
  void Update(float passed, const Vexx* vexx, float day);

  // How the ground on which Vexx stands, or what he holds on to, has moved in the last Update, or nothing if it has not
  const std::optional<Matrix>& Carried() const { return m_carried; }
  std::size_t GroundOfVexx() const { return m_visitor.ground; } // on which object he stands, or kNone
  // The solid that carries him as his ground, in SolidWorld::Objects(); nothing while he holds on to something
  std::optional<std::size_t> CarrierSolid() const;

  // What has moved against Vexx in the last Update, and how far it wants to take him
  struct Shove {
    std::size_t object;
    Vector way;
    // Of something heavy that turns: after the shove it takes him along its turn, whatever is in the way (CActor::Turn)
    std::optional<Matrix> along = {};
  };
  const std::vector<Shove>& Shoves() const { return m_shoves; }

  // Without this, the level is silent. `sounds` must stay where it is.
  void SetSounds(LevelSounds* sounds) { m_sounds = sounds; }
  // The texts and pictures on the screen of a level where Vexx plays. Must stay where it is
  void SetWidgets(LevelLinks::Output* widgets) { m_widgets = widgets; }
  std::vector<int> SoundNumbers() const; // all that a link can play, to load them before
  // After Update
  void UpdateSounds(const Listener& listener);

  std::vector<Interest> Interests() const; // what Vexx can look at now

  const LevelLinks& Links() const { return m_links; }
  // For menus. Nothing else may change through it while an Update runs.
  LevelLinks& Links() { return m_links; }
  LevelLinks::Output& ForLinks() { return *this; }
  void TellAll(const LinkTrigger& trigger) { m_links.TellAll(trigger, *this); }
  void ShareSaved(const LevelLinks::SavedValues& values) { m_links.ShareSaved(values, *this); }

  // See LevelLinks.
  void SetOpacity(std::size_t object, float opacity) { m_links.SetOpacity(object, opacity, *this); }
  void MoveCreature(std::size_t object, const Vector& position, const Vector& degrees, float height, bool isHiding) {
    m_links.MoveCreature(object, position, degrees, height, isHiding, *this);
  }
  // Creatures that stand on something. `ground` is here the number in the solid world.
  void SetRiders(std::vector<LevelLinks::Rider> riders);
  // The body of a creature is here now. What it has begun to touch hears of it.
  void TouchByCreature(std::size_t creature, const Vector& middle, float radius, float passed);
  void SetCreatureMode(std::size_t object, std::string_view mode) { m_links.SetCreatureMode(object, mode, *this); }
  void Tell(std::size_t object, const LinkTrigger& trigger) { m_links.Tell(object, trigger, *this); }
  void Leave(std::uint32_t bits) { m_links.Leave(bits, *this); } // LevelLinks::kLeaves…
  void ChangeVexxMode(std::string_view from, std::string_view to);
  void HappenToVexx(const LinkEvent& event) { m_links.HappenToVexx(event, *this); }
  bool Use(const Vector& position, const Vector& forward) { return m_links.Use(position, forward, *this); }
  bool Lift(const Vector& position, float yaw) { return m_links.Lift(position, yaw, *this); }
  void MoveBurden(const Vector& position, float yaw, float liftTime, const std::optional<Matrix>& hands, float seconds) {
    m_links.MoveBurden(position, yaw, liftTime, hands, seconds, *this);
  }
  void DropBurden(const Vector& position, float yaw, bool isThrown) { m_links.DropBurden(position, yaw, isThrown, *this); }
  void RemoveCreature(std::size_t object) { m_links.RemoveCreature(object, *this); }
  void Renew(std::size_t object) {
    EndEffects(object);
    m_links.Renew(object, *this);
  }
  // Where the hot point with this name is now, or the object itself if it has none
  Matrix PlaceOfHotPoint(std::size_t object, std::string_view name) const;
  void LeaveHeart(std::size_t vexx) { // the hearts that Vexx has taken disappear, with the effects around him
    m_links.RemoveCollected(*this);
    EndEffects(vexx);
  }
  std::size_t Spawn(const std::string& type, const Vector& position, const Vector& speed = {}) { return m_links.Spawn(type, position, *this, speed); }
  void Conceal(std::size_t object, bool isHidden) { m_links.Conceal(object, isHidden, *this); }
  void LetThrough(std::size_t object) { m_links.LetThrough(object, *this); }
  void DamageInRadius(const Vector& center, float radius, float amount, std::size_t source = LevelLinks::kNone) {
    m_links.DamageInRadius(center, radius, amount, *this, source);
  }
  std::optional<std::size_t> CharacterOf(std::size_t object) const;
  void ApplyRootMotion(std::size_t character, const Vector& localDelta);

private:
  struct Group { // objects that are drawn together
    bool isCharacter;
    std::size_t index; // in Scene::models or characters
    std::vector<std::size_t> objects;
  };
  struct Solid {
    std::size_t object, solid;
    bool isGhost, feelsTouch;
    bool hasMoved = false; // it may carry him
    bool feelsStrikes = false;
    int struck = 0; // the number of the last one
    float health = 0; // of an object that is not a creature
    bool feelsCreatures = false;
    std::uint32_t hurts = 0; // the kinds of objects that one of its surfaces hurts
    bool carries = false;    // one of them is a belt
    std::vector<std::size_t> creatures{}; // those that touch it now
  };
  struct Bolt {
    std::size_t from, to;
    std::string fromPoint, toPoint;
    std::size_t effect;
    Lightning line;
  };
  struct Effect {
    EffectStart start;
    ParticleWorld::Handle handle;
    bool isMoving; // must be placed again in each frame
    std::string_view vexxMode{}; // of one on Vexx: what he did when it began
  };
  static constexpr std::size_t kNone = LinkedLevel::kNone;

  // The links of particles
  Vector VelocityOf(std::size_t object) override;
  std::optional<ParticleWorld::Contact> FindContact(const Vector& start, const Vector& way, float radius, std::size_t owner) override;
  void Cause(const LinkEvent& event, ParticleWorld::Handle particle, const Vector& place, std::size_t owner) override;
  void StartFlash(const LinkEvent& event, const Vector& place);

  void ShowChange(std::size_t object) override;
  void Move(std::size_t object) override;
  void ShoveVexx(const Solid& solid, const Matrix& place); // before it moves there
  void Remove(std::size_t object) override;
  void SetMode(std::size_t object, const LinkedLevel::Mode& mode) override;
  void StartEffect(const EffectStart& start) override;
  void EndFollowing(std::size_t object) override { EndEffects(object); }
  void PlaySound(std::size_t object, const LinkEvent& event) override;
  void Lighten(std::size_t from, std::size_t to, const LinkEvent& event) override;
  void DrawBolts(float passed);
  void SetSoundCategory(std::size_t category, float volume) override {
    if (m_sounds && m_visitor.object != LevelLinks::kNone) // in a menu it is the option, which SetVolumes in main.cpp reads
      m_sounds->SetCategory(category, volume);
  }
  float SoundValue(std::size_t object, int slot, bool isPitch) override { return m_sounds ? m_sounds->Value(object, slot, isPitch) : 0; }
  void SetSound(std::size_t object, int slot, bool isPitch, float value) override {
    if (m_sounds)
      m_sounds->Set(object, slot, isPitch, value);
  }
  void StartFlash(std::size_t object, const LinkEvent& event) override;
  void Strike(std::size_t object, const LinkEvent& event) override;
  void Spawn(std::size_t object, const LinkEvent& event) override {
    if (m_scene.spawn)
      m_scene.spawn(object, event);
  }
  void Say(std::size_t object, const std::string& message, std::size_t subject) override {
    if (m_scene.say)
      m_scene.say(object, message, subject);
  }
  void Command(std::size_t object, const Vector& place) override {
    if (m_scene.command)
      m_scene.command(object, place);
  }
  void Become(std::size_t object, const std::shared_ptr<const LinkedLevel::Type>& type) override {
    if (m_scene.become)
      m_scene.become(object, type);
  }
  void Throw(std::size_t object, const LinkEvent& event) override {
    if (m_scene.throwIt)
      m_scene.throwIt(object, event);
  }
  bool HurtVexx(std::size_t by, float amount, HarmKind kind) override { return m_scene.hurtVexx && m_scene.hurtVexx(by, amount, kind); }
  void HurtCreature(std::size_t object, float amount) override {
    if (m_scene.hurtCreature)
      m_scene.hurtCreature(object, amount);
  }
  void PushCreature(std::size_t object, const Vector& speed) override {
    if (m_scene.pushCreature)
      m_scene.pushCreature(object, speed);
  }
  void Heal(float health) override {
    if (m_scene.heal)
      m_scene.heal(health);
  }
  void ChangeVexx(const std::string& mode) override {
    if (m_scene.changeVexx)
      m_scene.changeVexx(mode);
  }
  std::optional<Bump> FindBump(std::size_t object, const Vector& from, const Vector& way, float radius) override;
  std::optional<Vector> FindHotPoint(std::size_t object, int hotPoint) override;
  std::optional<Matrix> PlacePoint(std::size_t object, int hotPoint) override;
  void GoToLevel(const std::string& level, const std::string& entrance) override { m_scene.goToLevel(level, entrance); }
  bool ChangeLevels(const LevelLinks::LevelChange& change) override { return m_scene.menus && m_scene.menus->ChangeLevels(change); }
  void ChangeWidget(std::size_t object, const LinkEvent& event) override {
    if (LevelLinks::Output* widgets = m_widgets ? m_widgets : m_scene.menus)
      widgets->ChangeWidget(object, event);
  }
  std::size_t FindFocus(std::size_t object, LevelLinks::FocusWay way, float tolerance, bool goesAround) override {
    LevelLinks::Output* widgets = m_widgets ? m_widgets : m_scene.menus;
    return widgets ? widgets->FindFocus(object, way, tolerance, goesAround) : kNone;
  }
  void SetFocusable(std::size_t object, bool canHaveFocus) override {
    if (LevelLinks::Output* widgets = m_widgets ? m_widgets : m_scene.menus)
      widgets->SetFocusable(object, canHaveFocus);
  }
  void PlayMovie(std::size_t object, const std::string& name, float volume) override {
    if (m_scene.menus)
      m_scene.menus->PlayMovie(object, name, volume);
  }
  void PauseMovie(bool paused) override {
    if (m_scene.menus)
      m_scene.menus->PauseMovie(paused);
  }
  void SetSoundMode(int mode) override {
    if (m_scene.menus)
      m_scene.menus->SetSoundMode(mode);
  }
  void OrderVexx(const VexxOrder& order) override {
    if (m_scene.orderVexx)
      m_scene.orderVexx(order);
  }
  void Direct(std::size_t object, const LinkEvent& event) override {
    if (m_scene.direct)
      m_scene.direct(object, event);
  }
  std::string AskIterator(std::size_t object, std::size_t from, std::string_view name) override {
    return m_scene.menus ? m_scene.menus->AskIterator(object, from, name) : std::string();
  }
  LevelLinks::Output::Stuns CountStuns(std::size_t object) override { return m_scene.countStuns ? m_scene.countStuns(object) : LevelLinks::Output::Stuns{}; }
  float ReadingTime(std::size_t widget) override { return m_scene.menus ? m_scene.menus->ReadingTime(widget) : 0; }
  void UseMemoryCard(std::size_t object, const LinkEvent& event) override {
    if (m_scene.menus)
      m_scene.menus->UseMemoryCard(object, event);
  }

  // Calls it for each event that can ever happen, also for those of the types.
  void ForEachEvent(const std::function<void(const LinkEvent&)>& use) const;
  void Add(Group group);
  void Place(const Group& group);
  bool IsOnBone(std::size_t object, int hotPoint) const;
  Matrix PlaceOf(std::size_t object) const;
  Matrix PlaceOfHotPoint(std::size_t object, const Matrix& place, int hotPoint) const;
  Matrix PlaceOf(const EffectStart& start) const;
  void EndEffects(std::size_t object);
  void FindTouches(const vexxed::Vexx& vexx, LevelLinks::Visitor& visitor) const;

  Scene m_scene;
  LevelLinks::Output* m_widgets = nullptr;
  LevelLinks m_links;
  std::vector<Group> m_groups;
  std::vector<std::pair<std::size_t, float>> m_interests; // objects, and how near he looks at them
  std::vector<std::size_t> m_groupOf = std::vector<std::size_t>(m_scene.level.objects.size(), kNone); // of each object, in m_groups
  std::vector<std::size_t> m_solidOf = m_groupOf; // in m_solids
  BlowTargets m_targets{m_scene.level};
  std::vector<Solid> m_solids;
  std::vector<bool> m_mustPlace; // groups whose places have changed
  bool m_hasChanges = false;
  std::map<std::string, std::size_t> m_effectNumbers; // of the files
  std::vector<Effect> m_effects;                      // those that belong to an object
  std::vector<Bolt> m_bolts;
  LevelLinks::Visitor m_visitor;
  const Character* m_vexxCharacter = nullptr; // only during Update
  const std::vector<Matrix>* m_vexxBones = nullptr;
  LevelSounds* m_sounds = nullptr;
  std::map<std::size_t, Vector> m_soundingParticles; // where they are, or were when they ended; by their numbers for `m_sounds`
  std::optional<Matrix> m_carried;
  std::vector<Shove> m_shoves;
  std::optional<std::size_t> m_held; // what Vexx holds on to, in SolidWorld::Objects()
};

} // namespace vexxed
