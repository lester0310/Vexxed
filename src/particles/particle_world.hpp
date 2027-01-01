// Lets the particle effects of a level run: emits the particles, moves them and says what must be drawn. Without graphics.
// docs/notes/particles.md has the rules. They follow particle.cpp, emit_emit_step.cpp, emit_spawn_particle.cpp, emit_spawn_update.cpp,
// effect.cpp and particle_system.cpp of Vexx Decompiled.
#pragma once

#include "files/matrix.hpp"
#include "files/particles.hpp"
#include "files/vector.hpp"
#include "game/link_runner.hpp"
#include "particles/emitter_shape.hpp"
#include "particles/particle_library.hpp"
#include "particles/trail.hpp"
#include "video/view_area.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class ParticleWorld {
public:
  // What looks at the particles
  struct Camera {
    Matrix view = kNoChange;      // from the level to the camera, which looks towards smaller z
    Vector position{};            // in the level
    ViewArea area = ViewArea::Everything(); // for things in the level
  };

  // A rectangle with a picture. The corners go around it, starting at the lower left of the picture.
  struct Quad {
    std::array<Vector, 4> corners;
    Particle::Color color;
    float left, top, right, bottom; // the part of the picture
    std::uint32_t picture;          // in ParticleLibrary::Pictures()
    Particle::Blend blend;
    Particle::DrawOrder order;
    float distance; // of the camera
    bool bends = false; // it bends the picture behind it, see hot_air.hpp. These come last.
  };
  // A piece of a trail
  struct TrailQuad {
    Trail::Quad quad;
    std::size_t picture; // in ParticleLibrary::Pictures(), or ParticleLibrary::kNone
    TrailSettings::Blend blend;
  };
  struct Model {
    std::size_t model; // in ParticleLibrary::Models()
    Matrix place;
    float opacity;
  };

  using Handle = std::uint64_t; // 0: nothing
  static constexpr std::size_t kNobody = static_cast<std::size_t>(-1);

  // What a particle meets on its way
  struct Contact {
    float fraction = 1; // how much of the way is free
    Vector normal{0, 1, 0};
    LinkTrigger trigger; // tells the links what it is
  };
  // The level around the particles. Without it they meet nothing, and their links only start other effects.
  class Surroundings {
  public:
    virtual ~Surroundings() = default;
    // `owner`: the object to which the effect belongs, which does not count, or kNobody
    virtual std::optional<Contact> FindContact(const Vector& start, const Vector& way, float radius, std::size_t owner) = 0;
    virtual Vector VelocityOf(std::size_t) { return {}; } // of an object
    // An event that is more than an effect. `particle` can be gone when this returns.
    virtual void Cause(const LinkEvent& event, Handle particle, const Vector& place, std::size_t owner) = 0;
  };
  void SetSurroundings(Surroundings* surroundings) { m_surroundings = surroundings; } // must stay where it is
  void IgnoreLinks(Handle effect); // somebody else does what the links of its particles would do
  std::optional<Vector> PlaceOf(Handle particle) const; // nothing if it is gone

  // The library must stay, but more can be loaded into it.
  explicit ParticleWorld(const ParticleLibrary& library, std::uint32_t seed = 1) : m_library(&library), m_chance(seed) {}

  // Where a hot point of the object of an effect is now. Some trails lie between their particle and such a point.
  using FindPoint = std::function<std::optional<Vector>(const std::string& name)>;

  // Starts an effect of the library. It ends by itself, or with End or Remove.
  // `owner`: the object to which it belongs, for the links of its particles
  // `follows`: its first particle goes with every Move, even if its own settings say that it does not follow its parent.
  Handle Start(std::size_t effect, const Matrix& place, bool follows = false, FindPoint findPoint = {}, std::size_t owner = kNobody);
  void Move(Handle effect, const Matrix& place);
  void End(Handle effect);    // emits nothing more; what exists lives on
  void Remove(Handle effect); // at once
  void Push(Handle effect, const Vector& speed); // what exists of it already begins with this speed too; right after Start
  void Show(Handle effect, bool isShown); // or it stands still and is not drawn
  bool Exists(Handle effect) const { return Find(effect) != kNone; }

  // `passed`: seconds
  void Update(float passed, const Camera& camera);
  // What the camera of the last update sees, in the order in which it must be drawn.
  const std::vector<Quad>& Quads();
  std::vector<Model> Models();
  // For one frame, from the next Update on: the trail of an effect that is a single particle, along a line
  void DrawAlong(std::size_t effect, std::span<const Vector> points);
  const std::vector<TrailQuad>& TrailQuads(); // drawn after the others

  struct Shown {
    Handle handle;
    std::size_t effect; // in ParticleLibrary::Effects()
    Vector position;
  };
  // All effects that are not hidden and have not been ended, wherever the camera looks. Not those that others emit
  void FindShown(std::vector<Shown>& out) const {
    out.clear();
    for (const std::size_t root : m_roots)
      if (const Live& live = m_live[root]; live.alive && !live.hidden && !live.ending)
        out.push_back({MakeHandle(root), live.effect, {live.place[0][3], live.place[1][3], live.place[2][3]}});
  }

  std::size_t Count() const { return m_live.size() - m_free.size(); }

  static constexpr float kGravity = -9.81f; // of every level so far

private:
  static constexpr std::size_t kNone = ParticleLibrary::kNone;
  static constexpr std::size_t kMost = 4096; // the original has a limit too; this one only protects against damaged files
  static constexpr int kDeepest = 8;         // effects inside each other
  using Kind = ParticleLibrary::Kind;

  struct Live {
    bool alive = false;
    bool placed = false;    // it has been moved at least once
    bool ending = false;    // waits for its children
    bool follows = false;   // its parent, or the place of the effect
    bool hidden = false;    // see Show; also for those that it starts
    bool paused = false;    // hidden, too far away or out of view: neither emits nor is drawn
    std::uint32_t version = 0; // to find out that a Handle is old
    std::size_t kind = 0, emitter = kNone, effect = kNone; // the last one only of a whole effect
    std::size_t parent = kNone, firstChild = kNone, next = kNone, previous = kNone;
    int depth = 0;
    int number = 0; // among those of the same parent
    float radius = 0; // of the whole effect
    double born = 0;
    float age = 0, time = 0, lifetime = 0, timeScale = 1;
    Matrix base = kNoChange, local = kNoChange;
    Matrix place = kNoChange; // of a whole effect; it stands for the base of the parent
    Vector scale{1, 1, 1}, moreScale{};
    // With physics
    Vector pushed{}; // a speed from outside, for its start
    Vector position{}, velocity{}, acceleration{}, turn{}, turnSpeed{};
    float mass = 1, gravity = 0, lastTime = 0, roll = 0;
    std::size_t owner = kNobody;
    bool hasLinks = false, ignoresLinks = false;
    // Colors and pictures
    std::array<Vector, 2> colors{};
    std::optional<float> simpleAlpha; // CEmitSimple::Spawn: alpha evaluated once at spawn
    float pulse = 0;
    float pictureStart = 0, picturesPerSecond = 0;
    int lastPicture = -1, shownPicture = 0;
    bool backwards = false;
    Vector direction{}, up{}; // of Align::Direction; 0: not known yet
    std::vector<Matrix> earlier; // the newest first
    float untilEarlier = 0;
    // An emitter
    int emitted = 0, children = 0;
    double lastEmit = 0;
    float delay = 0;
    bool finished = false;
  };

  std::size_t Find(Handle handle) const;
  Handle MakeHandle(std::size_t index) const { return static_cast<Handle>(m_live[index].version) << 32 | (index + 1); }
  struct ActiveTrail;
  void UpdateTrails(float passed);
  void UseFindPoint(ActiveTrail& trail, const FindPoint& findPoint) const;
  std::size_t Add(const ParticleLibrary::Effect::Item& item, std::size_t parent, int number, double born, const Matrix* place);
  std::size_t StartEffect(std::size_t effect, std::size_t parent, int number, double born, const Matrix& place, bool follows = false, std::size_t owner = kNobody);
  void Delete(std::size_t index); // with its children
  bool Kill(std::size_t index);   // or lets it wait for them; true if it is dead
  void Advance(std::size_t index, double now);
  bool AdvanceSelf(std::size_t index, double now); // false: it died
  void Emit(std::size_t index, double now);
  const Matrix& ParentBase(const Live& live) const { return live.parent == kNone ? live.place : m_live[live.parent].base; }
  // The links of a particle: CLinks::Trigger. `contact`: only for Collided. True: an event has bounced it
  bool Trigger(std::size_t index, CauseKind cause, const Contact* contact = nullptr, Vector* way = nullptr);
  void StartFromLink(const LinkEvent& event, const Live& live, const Kind& kind);
  void Collide(std::size_t index, Vector& way, float step, const Vector& force); // SetNewPhyPos, BouncePhysics
  void Touch(std::size_t index, const Vector& before); // CollideNonBounce
  void StartPhysics(Live& live, const Kind& kind);
  void Physics(std::size_t index);
  void UpdateScale(Live& live, const Kind& kind);
  bool UpdatePicture(Live& live, const Kind& kind); // false: the last picture is over
  bool CanSee(const Vector& middle, float radius) const;
  int CountSiblings(const Live& live) const;
  float FadeOut(const Live& live) const; // from 1 to 0 at the end
  float Alpha(const Live& live, const Kind& kind);
  std::array<std::uint8_t, 3> Color(const Live& live, const Kind& kind) const;
  Matrix Aligned(const Live& live, const Kind& kind, const Matrix& base) const;
  bool IsShown(const Live& live, const Kind& kind) const;
  void AddQuad(const Live& live, const Kind& kind, const Matrix& base, Particle::Color color);
  float Calculate(const Formula& formula, const Live& live, const Kind& kind);

  const ParticleLibrary* m_library;
  Chance m_chance;
  Camera m_camera;
  double m_now = 0;
  std::vector<Live> m_live;
  std::vector<std::size_t> m_free;
  std::vector<std::size_t> m_roots; // the effects, the oldest first
  Surroundings* m_surroundings = nullptr;
  struct Wish { // of a link: an effect that starts after the update, because that moves all others in the memory
    std::size_t effect;
    Matrix place;
    std::size_t owner;
    bool isHidden;
  };
  std::vector<Wish> m_wishes;
  std::map<std::size_t, FindPoint> m_findPoints; // of those that have one
  std::vector<Quad> m_quads;
  // They stay for a moment when their particle is gone.
  struct ActiveTrail {
    Trail trail;
    std::size_t kind; // in ParticleLibrary::Trails()
    Handle particle;
    FindPoint findPoint; // null: the trail needs no point, or has no object
  };
  std::vector<ActiveTrail> m_trails;
  std::vector<std::pair<Trail, std::size_t>> m_lines, m_nextLines; // and the kind
  void AddQuads(const Trail& trail, std::size_t kind);
  std::vector<TrailQuad> m_trailQuads;
  std::vector<Trail::Quad> m_onePart; // only to use its memory again
};

} // namespace vexxed
