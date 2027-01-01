#include "particle_world.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

namespace vexxed {

using namespace vector_math;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kRadians = kPi / 180;
constexpr float kEndless = 1e7f; // the lifetime of a particle that has none

Vector Move(const Matrix& m) { return {m[0][3], m[1][3], m[2][3]}; }
void SetMove(Matrix& m, const Vector& move) {
  for (std::size_t i = 0; i < 3; ++i)
    m[i][3] = move[i];
}

// The angles that Turned makes this matrix from
Vector Angles(const Matrix& m) {
  const float x = std::asin(std::clamp(-m[1][2], -1.0f, 1.0f));
  if (std::abs(std::cos(x)) > 0.0001f)
    return {x, std::atan2(m[0][2], m[2][2]), std::atan2(m[1][0], m[1][1])};
  return {x, 0, std::atan2(m[2][0], m[0][0])};
}

Matrix FromAxes(const Vector& x, const Vector& y, const Vector& z, const Vector& move) {
  Matrix out;
  for (std::size_t i = 0; i < 3; ++i)
    out[i] = {x[i], y[i], z[i], move[i]};
  return out;
}

Matrix AlignToSurface(const Vector& normal, const Vector& pos) {
  const Vector z = Direction(normal, {0, 1, 0});
  const Vector x = Direction(Cross(std::abs(z[1]) < 0.9f ? Vector{0, 1, 0} : Vector{1, 0, 0}, z), {1, 0, 0});
  return FromAxes(x, Cross(z, x), z, pos);
}

// How far it is on the way out: 1, then to 0 at the end of the lifetime
float FadeAtEnd(const Particle& settings, float time, float lifetime) {
  return settings.fadeOut > 0 && settings.endsAfterLifetime ? std::clamp((lifetime - time) / settings.fadeOut, 0.0f, 1.0f) : 1;
}

} // namespace

std::size_t ParticleWorld::Find(Handle handle) const {
  const std::size_t index = static_cast<std::size_t>(handle & 0xFFFFFFFF) - 1;
  if (handle == 0 || index >= m_live.size() || !m_live[index].alive || m_live[index].version != handle >> 32)
    return kNone;
  return index;
}

ParticleWorld::Handle ParticleWorld::Start(std::size_t effect, const Matrix& place, bool follows, FindPoint findPoint, std::size_t owner) {
  const std::size_t before = m_trails.size();
  const std::size_t root = StartEffect(effect, kNone, 0, m_now, place, follows, owner);
  if (root == kNone)
    return 0;
  if (findPoint) {
    for (std::size_t i = before; i < m_trails.size(); ++i) // those that began at once
      UseFindPoint(m_trails[i], findPoint);
    m_findPoints[root] = std::move(findPoint);
  }
  m_live[root].effect = effect;
  m_roots.push_back(root);
  return MakeHandle(root);
}

void ParticleWorld::Move(Handle effect, const Matrix& place) {
  if (const std::size_t index = Find(effect); index != kNone)
    m_live[index].place = place;
}

void ParticleWorld::IgnoreLinks(Handle effect) {
  const auto set = [&](const auto& self, std::size_t at) -> void {
    m_live[at].hasLinks = false;
    m_live[at].ignoresLinks = true;
    for (std::size_t child = m_live[at].firstChild; child != kNone; child = m_live[child].next)
      self(self, child);
  };
  if (const std::size_t index = Find(effect); index != kNone)
    set(set, index);
}

std::optional<Vector> ParticleWorld::PlaceOf(Handle particle) const {
  const std::size_t index = Find(particle);
  return index == kNone ? std::nullopt : std::optional(vexxed::Move(m_live[index].base));
}

void ParticleWorld::End(Handle effect) {
  const std::size_t index = Find(effect);
  if (index == kNone) return;
  const auto end = [this](const auto& self, std::size_t at) -> void {
    m_live[at].ending = true;
    for (std::size_t child = m_live[at].firstChild; child != kNone; child = m_live[child].next)
      if (m_live[child].emitter != kNone) self(self, child);
  };
  end(end, index);
}

void ParticleWorld::Remove(Handle effect) {
  const std::size_t index = Find(effect);
  if (index == kNone) return;
  std::erase(m_roots, index);
  m_findPoints.erase(index);
  Delete(index);
}

// CEmit::AddVelocity
void ParticleWorld::Push(Handle effect, const Vector& speed) {
  const std::size_t index = Find(effect);
  if (index == kNone) return;
  const auto push = [&](const auto& self, std::size_t at) -> void {
    Live& live = m_live[at];
    if (live.placed)
      live.velocity = live.velocity + Rotate(m_library->Kinds()[live.kind].settings.simple ? Turned(Angles(ParentBase(live))) : live.local, speed);
    else
      live.pushed = live.pushed + speed;
    for (std::size_t child = m_live[at].firstChild; child != kNone; child = m_live[child].next) self(self, child);
  };
  push(push, index);
}

void ParticleWorld::Show(Handle effect, bool isShown) {
  const std::size_t index = Find(effect);
  if (index == kNone || m_live[index].hidden == !isShown) return;
  const auto show = [&](const auto& self, std::size_t at) -> void {
    m_live[at].hidden = !isShown;
    for (std::size_t child = m_live[at].firstChild; child != kNone; child = m_live[child].next) self(self, child);
  };
  show(show, index);
}

float ParticleWorld::Calculate(const Formula& formula, const Live& live, const Kind& kind) {
  const int count = CountSiblings(live);
  const Formula::Variables variables{live.time, live.age, kind.settings.lifetime, static_cast<float>(live.number),
                                     count > 1 ? static_cast<float>(live.number) / static_cast<float>(count - 1) : 0, static_cast<float>(count)};
  return formula.Calculate(variables, [this] { return m_chance.Unit(); });
}

int ParticleWorld::CountSiblings(const Live& live) const {
  if (live.parent == kNone)
    return 0;
  const Live& parent = m_live[live.parent];
  if (parent.emitter != kNone) {
    if (const int total = m_library->Emitters()[parent.emitter].settings.total)
      return total;
  }
  return parent.emitted > 0 ? parent.emitted : parent.children;
}

// `place`: from the emitter; null for the particles that stand in an effect
std::size_t ParticleWorld::Add(const ParticleLibrary::Effect::Item& item, std::size_t parent, int number, double born, const Matrix* place) {
  if (Count() >= kMost)
    return kNone;
  if (item.emitter != kNone) {
    const float none = m_library->Emitters()[item.emitter].settings.chanceOfNone;
    if (none > 0 && m_chance.Unit() <= none)
      return kNone;
  }
  std::size_t index = m_live.size();
  if (m_free.empty()) {
    m_live.emplace_back();
  } else {
    index = m_free.back();
    m_free.pop_back();
    const std::uint32_t version = m_live[index].version;
    m_live[index] = {};
    m_live[index].version = version;
  }
  Live& live = m_live[index];
  const Kind& kind = m_library->Kinds()[item.kind];
  const Particle& settings = kind.settings;
  live.alive = true;
  live.kind = item.kind;
  live.emitter = item.emitter;
  live.parent = parent;
  live.number = number;
  live.born = born;
  if (parent != kNone) {
    Live& above = m_live[parent];
    live.depth = above.depth + 1;
    live.hidden = above.hidden;
    live.owner = above.owner;
    live.ignoresLinks = above.ignoresLinks;
    live.next = above.firstChild;
    if (live.next != kNone)
      m_live[live.next].previous = index;
    above.firstChild = index;
    ++above.children;
  }
  for (const std::optional<Matrix>& matrix : {kind.first, item.offset}) {
    if (matrix)
      live.local = Multiply(*matrix, live.local);
  }
  if (place != nullptr)
    live.local = Multiply(*place, live.local);
  live.follows = settings.followsParent;
  live.hasLinks = !kind.links.Empty() && !live.ignoresLinks;
  live.timeScale = settings.speed + m_chance.Around(settings.randomSpeed);
  live.lifetime = settings.endsAfterLifetime ? settings.lifetime + m_chance.Around(settings.randomLifetime) : kEndless;
  live.scale = settings.scale;
  for (std::size_t i = 0; i < 3; ++i) {
    live.moreScale[i] = m_chance.Around(settings.randomScale[i]);
    live.scale[i] += live.moreScale[i];
  }
  live.mass = std::max(settings.mass + m_chance.Around(settings.randomMass), 0.0f);
  live.gravity = kGravity * (settings.gravity + m_chance.Around(std::abs(settings.randomGravity))) * live.mass;

  // Colors: see Color
  const float mix = settings.colorPick == Particle::ColorPick::Four ? m_chance.Unit() : 0;
  for (std::size_t i = 0; i < 2; ++i) {
    for (std::size_t c = 0; c < 3; ++c) {
      const float first = settings.colors[i * 2][c], second = settings.colors[i * 2 + 1][c];
      live.colors[i][c] = first + (second - first) * mix;
    }
  }
  if (settings.pulse == Particle::Pulse::None || settings.pulse == Particle::Pulse::RandomHold) {
    live.pulse = m_chance.Unit();
  } else { // a part of one pulse
    live.pulse = settings.renderPositionOnly ? 0 : m_chance.Unit();
    if (settings.pulse == Particle::Pulse::LoopRandom || settings.pulse == Particle::Pulse::PingPongRandom)
      live.pulse += m_chance.Unit();
  }

  // Pictures: SetupAnimation in particle.cpp
  using Play = Particle::Play;
  const int pictures = settings.frames;
  live.pictureStart = settings.synchronized ? 0 : m_chance.Unit();
  if (pictures > 1) {
    const auto below = [&](int count) { return static_cast<float>(m_chance.Below(static_cast<std::uint32_t>(count))); };
    if (settings.play == Play::LoopRandom || settings.play == Play::OnceRandom || settings.play == Play::ToEndRandom || settings.play == Play::LifeRandom)
      live.pictureStart += below(pictures);
    else if (settings.play == Play::PingPongRandom)
      live.pictureStart += below(pictures - 1) * 2;
  }
  if (settings.play == Play::Life || settings.play == Play::LifeRandom) {
    live.picturesPerSecond = (static_cast<float>(pictures) - live.pictureStart) / std::max(live.lifetime, 0.0001f);
    live.backwards = settings.picturesPerSecond < 0;
  } else {
    live.picturesPerSecond = settings.picturesPerSecond + m_chance.Around(settings.randomPicturesPerSecond);
    live.backwards = live.picturesPerSecond < 0;
    live.picturesPerSecond = std::abs(live.picturesPerSecond);
  }
  // The original takes the random picture for a time. So at 15 pictures a second, it begins near the first. The lighter kind of
  // particle does not do so, but it stays at one picture if each has its own file (UpdateSimpleParticle).
  if (!settings.simple)
    live.pictureStart /= std::max(live.picturesPerSecond, 0.0001f);
  else if (settings.sheetSide <= 1)
    live.picturesPerSecond = 0;
  live.shownPicture = settings.firstFrame;

  if (settings.simple && kind.alpha)
    live.simpleAlpha = std::clamp(Calculate(*kind.alpha, live, kind), 0.0f, 1.0f);
  if (item.emitter != kNone) {
    live.delay = m_library->Emitters()[item.emitter].settings.firstDelay;
    live.lastEmit = born;
  }
  return index;
}

// The first particle of an effect is the parent of the others.
std::size_t ParticleWorld::StartEffect(std::size_t effect, std::size_t parent, int number, double born, const Matrix& place, bool follows, std::size_t owner) {
  if (effect >= m_library->Effects().size() || (parent != kNone && m_live[parent].depth >= kDeepest))
    return kNone;
  const auto& [items, radius, file] = m_library->Effects()[effect];
  std::size_t root = kNone;
  int others = 0;
  for (const auto& item : items) {
    if (root == kNone) {
      root = Add(item, parent, number, born, parent == kNone ? nullptr : &place);
      if (root == kNone)
        return kNone;
      m_live[root].place = place;
      m_live[root].follows |= follows;
      if (parent == kNone)
        m_live[root].owner = owner;
      m_live[root].radius = radius;
      // CEmitSimple draws such particles without an object for each, so they have no links either.
      if (parent != kNone && items.size() == 1 && m_library->Kinds()[item.kind].settings.simple)
        m_live[root].hasLinks = false;
    } else if (Add(item, root, others++, born, nullptr) == kNone) {
      break;
    }
  }
  if (root != kNone)
    Advance(root, born);
  return root;
}

void ParticleWorld::Delete(std::size_t index) {
  while (m_live[index].firstChild != kNone)
    Delete(m_live[index].firstChild);
  Live& live = m_live[index];
  if (std::exchange(live.alive, false) && live.hasLinks)
    Trigger(index, CauseKind::Died);
  if (live.parent != kNone) {
    Live& parent = m_live[live.parent];
    --parent.children;
    if (parent.firstChild == index)
      parent.firstChild = live.next;
  }
  if (live.next != kNone)
    m_live[live.next].previous = live.previous;
  if (live.previous != kNone)
    m_live[live.previous].next = live.next;
  live.alive = false;
  ++live.version;
  m_free.push_back(index);
}

// The names of these two switches are those that the loader of the original prints, but its code does something else: with
// endsWithoutChildren a particle waits until its children are gone, and with waitsForChildren it does not end before it has emitted.
bool ParticleWorld::Kill(std::size_t index) {
  Live& live = m_live[index];
  if (live.children > 0 && (live.ending || m_library->Kinds()[live.kind].settings.endsWithoutChildren)) {
    live.ending = true;
    for (std::size_t child = live.firstChild; child != kNone; child = m_live[child].next)
      if (m_live[child].emitter != kNone && !m_live[child].ending) Kill(child);
    return false;
  }
  live.alive = false;
  if (live.hasLinks) Trigger(index, CauseKind::Died);
  return true;
}

bool ParticleWorld::Trigger(std::size_t index, CauseKind cause, const Contact* contact, Vector* way) {
  const Kind& kind = m_library->Kinds()[m_live[index].kind];
  const auto [first, end] = kind.links.Range(cause);
  bool hasBounced = false;
  for (std::size_t i = first; i < end; ++i) {
    const Link& link = kind.links.All()[i];
    if (contact && !CollisionFits(link.cause, contact->trigger))
      continue;
    // Particles do not know the delay, the chance or the repeats of an event.
    for (const LinkEvent& event : link.events) {
      Live& live = m_live[index];
      if (event.kind == EventKind::SpawnParticle) {
        StartFromLink(event, live, kind);
      } else if (event.kind == EventKind::Remove) {
        if (cause == CauseKind::Died) // it is dead already
          continue;
        if ((event.parameters.Bits("f") & 1) == 0) {
          Kill(index);
        } else if (live.alive) {
          live.alive = false;
          Trigger(index, CauseKind::Died);
        }
      } else if (event.kind == EventKind::ParticleBounce) {
        if (!contact || !way || hasBounced)
          continue;
        // Bounce in particle_types.hpp, and the end of BouncePhysics
        const auto back = static_cast<float>(event.parameters.Number("normm")), along = static_cast<float>(event.parameters.Number("tangm"));
        const auto bounce = [&](const Vector& speed) {
          const Vector across = contact->normal * Dot(speed, contact->normal);
          return across * -back + (speed - across) * along;
        };
        live.velocity = bounce(live.velocity);
        *way = bounce(*way);
        live.turnSpeed = live.turnSpeed * std::abs(back);
        constexpr float kResting = 0.5f; // meters per second
        if ((back < 1 || along < 1) && std::all_of(live.velocity.begin(), live.velocity.end(), [](float one) { return std::abs(one) < kResting; })) {
          live.velocity = live.turnSpeed = *way = {};
        }
        hasBounced = true;
      } else if (m_surroundings) {
        m_surroundings->Cause(event, MakeHandle(index), vexxed::Move(live.base), live.owner);
      }
    }
  }
  return hasBounced;
}

// CLinkEventToSpawnParticle::Apply for a particle
void ParticleWorld::StartFromLink(const LinkEvent& event, const Live& live, const Kind& kind) {
  const LinkParameters& values = event.parameters;
  const auto found = kind.starts.find(values.Text("name"));
  if (found == kind.starts.end() || found->second == kNone)
    return;
  const auto isTrue = [&](const char* name) { return SameName(values.Text(name), "true"); };
  const auto number = [&](const char* name) { return static_cast<float>(values.Number(name)); };
  Matrix place = kNoChange;
  if (isTrue("offsetrelative"))
    place = live.base;
  else
    SetMove(place, vexxed::Move(live.base));
  if (isTrue("useoffset")) // no file on the disc gives an angle
    SetMove(place, vexxed::Move(place) + Vector{number("offsetx"), number("offsety"), number("offsetz")});
  constexpr int kNoOwner = 1;
  m_wishes.push_back({found->second, place, values.Integer("ar") == kNoOwner ? kNobody : live.owner, live.hidden});
}

// The way of a particle until something stops it. Without an event that says otherwise it goes on through what it met.
void ParticleWorld::Collide(std::size_t index, Vector& way, float step, const Vector& force) {
  if (!m_surroundings || !m_library->Kinds()[m_live[index].kind].links.Has(CauseKind::Collided))
    return;
  constexpr int kMostHits = 5;
  for (int i = 0; i < kMostHits && Dot(way, way) > 0; ++i) {
    Live& live = m_live[index];
    const Particle& settings = m_library->Kinds()[live.kind].settings;
    const Matrix parent = live.follows ? ParentBase(live) : kNoChange;
    const auto contact = m_surroundings->FindContact(Transform(parent, live.position), Rotate(parent, way), settings.collisionRadius * live.scale[2], live.owner);
    if (!contact)
      return;
    const Vector before = live.position, free = way * contact->fraction;
    live.position = live.position + free;
    way = way - free;
    SetMove(live.base, Transform(parent, live.position));
    if (settings.align == Particle::Align::Collide)
      live.local = live.base = AlignToSurface(contact->normal, Transform(parent, live.position));
    const bool hasBounced = Trigger(index, CauseKind::Collided, &*contact, &way);
    if (!m_live[index].alive || m_live[index].ending)
      return;
    if (!hasBounced) {
      const Vector little = way * 0.001f;
      m_live[index].position = m_live[index].position + little;
      way = way - little;
      if (contact->fraction <= 0 && Dot(before - m_live[index].position, before - m_live[index].position) < 1e-9f)
        return;
    } else {
      m_live[index].position = m_live[index].position + contact->normal * 0.001f;
      step *= 1.0f - contact->fraction;
      if (step > 0 && Dot(m_live[index].velocity, m_live[index].velocity) > 0) {
        way = m_live[index].velocity * step + force * (step * step / 2);
        m_live[index].velocity = m_live[index].velocity + force * step;
      }
    }
  }
}

// A particle whose place is calculated goes through everything, but its links hear what it met on the way from `before`.
void ParticleWorld::Touch(std::size_t index, const Vector& before) {
  if (!m_surroundings || !m_library->Kinds()[m_live[index].kind].links.Has(CauseKind::Collided))
    return;
  constexpr int kMostHits = 5;
  const Vector end = vexxed::Move(m_live[index].base);
  Vector start = before;
  std::optional<std::uint32_t> last; // the same object does not count twice in a row
  for (int i = 0; i < kMostHits; ++i) {
    Live& live = m_live[index];
    const Vector way = end - start;
    if (Dot(way, way) < 1e-10f)
      break;
    const float radius = m_library->Kinds()[live.kind].settings.collisionRadius * live.scale[2];
    const auto contact = m_surroundings->FindContact(start, way, radius, live.owner);
    if (!contact)
      break;
    start = start + way * std::min(contact->fraction + 0.001f, 1.0f);
    if (last == contact->trigger.other)
      continue;
    last = contact->trigger.other;
    if (m_library->Kinds()[live.kind].settings.align == Particle::Align::Collide)
      live.local = live.base = AlignToSurface(contact->normal, start);
    else
      SetMove(live.base, start);
    Trigger(index, CauseKind::Collided, &*contact);
    if (!m_live[index].alive || m_live[index].ending)
      return;
    if (m_library->Kinds()[m_live[index].kind].settings.align != Particle::Align::Collide)
      SetMove(m_live[index].base, end);
  }
}

void ParticleWorld::Update(float passed, const Camera& camera) {
  m_lines = std::exchange(m_nextLines, {});
  m_camera = camera;
  m_now += passed;
  // Effects that start meanwhile are at the end.
  for (std::size_t i = 0, count = m_roots.size(); i < count; ++i) {
    if (m_live[m_roots[i]].alive)
      Advance(m_roots[i], m_now);
  }
  std::erase_if(m_roots, [this](std::size_t root) {
    if (m_live[root].alive)
      return false;
    m_findPoints.erase(root);
    Delete(root);
    return true;
  });
  UpdateTrails(passed);
  for (const Wish& wish : std::exchange(m_wishes, {})) { // what these cause themselves comes with the next update
    if (const Handle handle = Start(wish.effect, wish.place, false, {}, wish.owner); handle != 0)
      Show(handle, !wish.isHidden);
  }
}

void ParticleWorld::UseFindPoint(ActiveTrail& trail, const FindPoint& findPoint) const {
  if (!m_library->Trails()[trail.kind].settings.hotPoint.empty())
    trail.findPoint = findPoint;
}

void ParticleWorld::UpdateTrails(float passed) {
  std::erase_if(m_trails, [&](ActiveTrail& one) {
    const std::size_t index = Find(one.particle);
    if (index == kNone || m_live[index].ending) {
      one.trail.Update(passed, nullptr);
    } else {
      const Live& live = m_live[index];
      const Trail::Source source{vexxed::Move(live.base), live.roll, live.scale,
                                 one.findPoint ? one.findPoint(m_library->Trails()[one.kind].settings.hotPoint) : std::nullopt};
      one.trail.Update(passed, &source);
    }
    return one.trail.IsOver();
  });
}

const std::vector<ParticleWorld::TrailQuad>& ParticleWorld::TrailQuads() {
  m_trailQuads.clear();
  for (const ActiveTrail& one : m_trails) {
    if (const std::size_t particle = Find(one.particle); particle != kNone && m_live[particle].hidden)
      continue;
    AddQuads(one.trail, one.kind);
  }
  for (const auto& [trail, kind] : m_lines)
    AddQuads(trail, kind);
  return m_trailQuads;
}

void ParticleWorld::AddQuads(const Trail& trail, std::size_t kind) {
  const auto& [settings, firstPicture] = m_library->Trails()[kind];
  m_onePart.clear();
  trail.AddQuads(m_camera.position, m_onePart);
  const std::size_t picture = firstPicture == kNone ? kNone : firstPicture + static_cast<std::size_t>(trail.Picture());
  for (const Trail::Quad& quad : m_onePart)
    m_trailQuads.push_back({quad, picture, settings.blend});
}

void ParticleWorld::DrawAlong(std::size_t effect, std::span<const Vector> points) {
  if (effect >= m_library->Effects().size() || m_library->Effects()[effect].items.empty())
    return;
  const std::size_t kind = m_library->Kinds()[m_library->Effects()[effect].items[0].kind].trail;
  if (kind != kNone)
    m_nextLines.emplace_back(Trail::Along(m_library->Trails()[kind].settings, m_chance, points), kind);
}

bool ParticleWorld::CanSee(const Vector& middle, float radius) const {
  const Vector size = {radius, radius, radius};
  return m_camera.area.CanSee(middle - size, middle + size);
}

// Adding a particle can move all others in the memory, so no reference may be kept over StartEffect.
void ParticleWorld::Advance(std::size_t index, double now) {
  if (m_live[index].placed && m_live[index].radius > 0 && !CanSee(vexxed::Move(m_live[index].base), m_live[index].radius)) {
    m_live[index].paused = true;
    m_live[index].lastEmit = now;
    return;
  }
  if (!AdvanceSelf(index, now))
    return;
  for (std::size_t child = m_live[index].firstChild; child != kNone;) {
    Advance(child, now);
    const std::size_t next = m_live[child].next;
    if (!m_live[child].alive)
      Delete(child);
    child = next;
  }
  if (m_live[index].emitter != kNone && !m_live[index].ending)
    Emit(index, now);
  // The original keeps particles that can do nothing any more until the level ends.
  Live& live = m_live[index];
  const Particle& settings = m_library->Kinds()[live.kind].settings;
  if (settings.invisible && live.children == 0 && (live.emitter == kNone || live.finished) && !settings.endsAfterLifetime &&
      m_library->Kinds()[live.kind].trail == kNone)
    live.alive = false;
}

bool ParticleWorld::AdvanceSelf(std::size_t index, double now) {
  Live& live = m_live[index];
  const Kind& kind = m_library->Kinds()[live.kind];
  const Particle& settings = kind.settings;
  if (live.placed && !settings.alwaysUpdate && !settings.isModel) {
    const Vector place = vexxed::Move(live.base);
    if (!IsShown(live, kind) || !CanSee(place, std::max(live.scale[0], live.scale[1]) * live.scale[2] * 1.4142f)) {
      live.paused = true;
      return true;
    }
  }
  live.paused = false;
  live.age = std::max(static_cast<float>(now - live.born), 0.0f);
  live.time = live.age * live.timeScale;
  if (kind.time)
    live.time = Calculate(*kind.time, live, kind);
  live.time = std::max(live.time, 0.0f);
  const bool mustEmit = live.emitter != kNone && settings.waitsForChildren && live.emitted == 0;
  const bool isOver = !mustEmit && settings.endsAfterLifetime && (settings.lifetimeUsesSpeed ? live.time : live.age) > live.lifetime;
  if (live.placed && (live.ending || isOver))
    return !Kill(index);

  const Vector before = vexxed::Move(live.base);
  const bool wasPlaced = live.placed;
  if (!live.placed) {
    live.placed = true;
    if (!live.follows) // it stays where its parent is now
      live.local = Multiply(ParentBase(live), live.local);
    if (settings.physics)
      StartPhysics(live, kind);
    if (kind.trail != kNone) {
      m_trails.push_back({Trail(m_library->Trails()[kind.trail].settings, m_chance), kind.trail, MakeHandle(index), {}});
      std::size_t root = index;
      while (m_live[root].parent != kNone)
        root = m_live[root].parent;
      if (const auto found = m_findPoints.find(root); found != m_findPoints.end())
        UseFindPoint(m_trails.back(), found->second);
    }
  }
  if (settings.align == Particle::Align::Collide) {
    live.base = live.follows ? Multiply(ParentBase(live), live.local) : live.local;
  } else if (settings.physics) {
    Physics(index);
    if (!live.alive || live.ending)
      return live.alive;
  } else {
    Vector move{}, turn{};
    for (std::size_t i = 0; i < 3; ++i) {
      if (kind.position[i])
        move[i] = Calculate(*kind.position[i], live, kind);
      if (kind.turn[i])
        turn[i] = Calculate(*kind.turn[i], live, kind) * kRadians;
    }
    live.roll = turn[2];
    Matrix own = kind.turn[0] || kind.turn[1] || kind.turn[2] ? Turned(turn) : kNoChange;
    SetMove(own, move);
    live.base = Multiply(live.local, own);
    if (live.follows)
      live.base = Multiply(ParentBase(live), live.base);
    live.base[1][3] += live.gravity / 2 * live.time * live.time;
  }
  UpdateScale(live, kind);
  if (wasPlaced && live.hasLinks && !settings.physics) {
    Touch(index, before);
    if (!live.alive || live.ending)
      return live.alive;
  }
  if (wasPlaced && settings.align == Particle::Align::Direction) {
    // AlignDirection in particle.cpp
    const Vector way = vexxed::Move(live.base) - before;
    if (Length(way) > 0) {
      live.direction = Direction(way, {0, 0, 1});
      Vector other = live.up;
      if (Length(other) == 0) {
        const Vector size = {std::abs(live.direction[0]), std::abs(live.direction[1]), std::abs(live.direction[2])};
        const std::size_t smallest = size[0] < size[1] && size[0] < size[2] ? 0 : size[1] < size[2] ? 1 : 2;
        other[smallest] = 1;
      }
      live.up = Cross(Direction(Cross(live.direction, other), {1, 0, 0}), live.direction);
    }
  }
  if (settings.previousCount > 0 && !settings.isModel) {
    // The original counts frames. 60 a second is an assumption.
    const float between = static_cast<float>(std::max(settings.previousStep, 1)) / 60;
    if (live.earlier.empty() || live.time - live.untilEarlier >= between) {
      live.untilEarlier = live.time;
      if (live.earlier.size() >= static_cast<std::size_t>(std::min(settings.previousCount, 32)))
        live.earlier.pop_back();
      live.earlier.insert(live.earlier.begin(), live.base);
    }
  }
  if (!wasPlaced && live.hasLinks) {
    Trigger(index, CauseKind::Setup);
    if (!live.alive || live.ending)
      return live.alive;
  }
  if (!settings.invisible && !settings.isModel && !UpdatePicture(live, kind))
    return !Kill(index);
  return true;
}

void ParticleWorld::StartPhysics(Live& live, const Kind& kind) {
  const Particle& settings = kind.settings;
  const auto random = [&](const Vector& middle, const Vector& range) {
    return Vector{middle[0] + m_chance.Around(range[0]), middle[1] + m_chance.Around(range[1]), middle[2] + m_chance.Around(range[2])};
  };
  live.position = vexxed::Move(live.local);
  live.turnSpeed = random(settings.turnSpeed, settings.randomTurnSpeed);
  live.turn = random(settings.turn, settings.randomTurn);
  live.velocity = random(settings.velocity, settings.randomVelocity) + live.pushed;
  live.lastTime = live.time;
  if (settings.simple) { // it takes the direction of the emitter, not that of the place on its shape
    live.velocity = Rotate(Turned(Angles(ParentBase(live))), live.velocity);
    return;
  }
  live.velocity = Rotate(live.local, live.velocity);
  live.acceleration = Rotate(live.local, settings.acceleration);
  live.turn = live.turn + Angles(live.local);
  // What follows something moves with it already (IsHeld in Particle.cpp).
  if (!settings.addSourceVelocity || live.follows)
    return;
  if (live.parent != kNone && m_library->Kinds()[m_live[live.parent].kind].settings.physics)
    live.velocity = live.velocity + m_live[live.parent].velocity;
  if (live.parent == kNone && m_surroundings && live.owner != kNobody)
    live.velocity = live.velocity + m_surroundings->VelocityOf(live.owner);
}

// AdvancePhysics in particle.cpp
void ParticleWorld::Physics(std::size_t index) {
  Live& live = m_live[index]; // links do not add particles at once, so it stays where it is
  const Kind& kind = m_library->Kinds()[live.kind];
  const Particle& settings = kind.settings;
  const float step = live.time - live.lastTime;
  live.lastTime = live.time;
  Vector force = live.acceleration;
  force[1] += live.gravity;
  if (settings.drag != 0 && live.mass > 0)
    force = force - live.velocity * (settings.drag / live.mass);
  Vector way = live.velocity * step + force * (step * step / 2);
  live.velocity = live.velocity + force * step;
  if (live.hasLinks && !live.follows) { // SetNewPhyPos: what follows something hits nothing
    Collide(index, way, step, force);
    if (!live.alive || live.ending)
      return;
  }
  live.position = live.position + way;
  if (settings.maxVelocity >= 0) {
    if (const float speed = Length(live.velocity); speed > settings.maxVelocity)
      live.velocity = live.velocity * (settings.maxVelocity / speed);
  }
  const Vector& faster = settings.turnAcceleration;
  live.turn = live.turn + live.turnSpeed * step + faster * (step * step / 2);
  live.turnSpeed = live.turnSpeed + faster * step;
  for (std::size_t i = 0; i < 3; ++i) {
    if (settings.maxTurnSpeed >= 0 && Length(faster) > 0)
      live.turnSpeed[i] = std::clamp(live.turnSpeed[i], -settings.maxTurnSpeed, settings.maxTurnSpeed);
    live.turn[i] = std::remainder(live.turn[i], 2 * kPi);
  }
  live.roll = settings.align == Particle::Align::Screen ? live.turn[2] : 0;
  const bool seesTurn = settings.align != Particle::Align::Screen || live.firstChild != kNone || live.emitter != kNone;
  live.base = seesTurn ? Turned(live.turn) : kNoChange;
  SetMove(live.base, live.position);
  if (live.follows)
    live.base = Multiply(ParentBase(live), live.base);
}

void ParticleWorld::UpdateScale(Live& live, const Kind& kind) {
  const Particle& settings = kind.settings;
  for (std::size_t i = 0; i < 3; ++i) {
    if (kind.scale[i])
      live.scale[i] = Calculate(*kind.scale[i], live, kind) + live.moreScale[i];
    else if (settings.endScale[i] != -1)
      live.scale[i] = std::max(settings.scale[i] + live.time / live.lifetime * (settings.endScale[i] - settings.scale[i]) + live.moreScale[i], 0.0f);
  }
}

// UpdateAnimation in particle.cpp
bool ParticleWorld::UpdatePicture(Live& live, const Kind& kind) {
  using Play = Particle::Play;
  const Particle& settings = kind.settings;
  const int count = settings.frames;
  if (count <= 1)
    return true;
  bool goesOn = true;
  int picture = static_cast<int>(std::min(live.age * live.picturesPerSecond + live.pictureStart, 1e9f));
  switch (settings.play) {
  case Play::Once:
  case Play::OnceRandom:
    goesOn = picture < count;
    [[fallthrough]];
  case Play::ToEnd:
  case Play::ToEndRandom:
  case Play::Life:
  case Play::LifeRandom:
    picture = std::min(picture, count - 1);
    break;
  case Play::Loop:
  case Play::LoopRandom:
    picture %= count;
    break;
  case Play::PingPong:
  case Play::PingPongRandom:
    picture %= (count - 1) * 2;
    if (picture >= count)
      picture = (count - 1) * 2 - picture;
    break;
  case Play::Random:
    if (picture == live.lastPicture)
      return true;
    live.lastPicture = picture;
    picture = static_cast<int>(m_chance.Below(static_cast<std::uint32_t>(count)));
    break;
  }
  live.shownPicture = settings.firstFrame + (live.backwards ? count - 1 - picture : picture);
  return goesOn;
}

// CheckEmit and EmitSome in emit_emit_step.cpp, EmitOne in emit_spawn_particle.cpp
void ParticleWorld::Emit(std::size_t index, double now) {
  const ParticleLibrary::Emitter& emitter = m_library->Emitters()[m_live[index].emitter];
  const ParticleEmitter& settings = emitter.settings;
  constexpr float kAtOnce = 0.00001f;
  int count = 0;
  float interval = 0;
  {
    Live& live = m_live[index];
    if (live.finished)
      return;
    if (emitter.effect == kNone || (settings.total > 0 && live.emitted >= settings.total)) {
      live.finished = true;
      return;
    }
    const Vector away = m_camera.position - vexxed::Move(live.base);
    const float distance = Dot(away, away);
    if (live.paused || (settings.alive > 0 && live.children >= settings.alive) || distance < settings.nearestSquared ||
        (settings.farthestSquared > 0 && distance > settings.farthestSquared)) {
      live.lastEmit = now;
      return;
    }
    const auto nextDelay = [&] { return settings.delay + m_chance.Around(settings.randomDelay); };
    float waited = static_cast<float>(now - live.lastEmit);
    if (live.emitted == 0) {
      if (waited < live.delay)
        return;
      waited -= live.delay;
      count = 1;
      live.delay = nextDelay();
      live.lastEmit = now - live.delay;
    }
    interval = live.delay;
    int most = static_cast<int>(kMost - std::min(Count(), kMost));
    const bool hasLimit = settings.total > 0 || settings.alive > 0;
    if (settings.total > 0)
      most = std::min(most, settings.total - live.emitted);
    if (settings.alive > 0)
      most = std::min(most, settings.alive - live.children);
    if (interval < kAtOnce) {
      count = settings.newDelayEachTime && settings.randomDelay != 0 ? 1 : hasLimit ? most : 0;
      interval = 0;
    } else {
      count += static_cast<int>(std::min(waited / interval, 1e6f));
    }
    count = std::min(count, most);
    if (count <= 0)
      return;
    if (!settings.evenOutOfView) {
      const float radius = m_library->Kinds()[live.kind].settings.collisionRadius * live.scale[2];
      const Vector place = vexxed::Move(live.base) + settings.offset.move * (settings.offset.used ? 1.0f : 0.0f);
      if (!CanSee(place, radius)) {
        live.lastEmit = now;
        return;
      }
    }
    if (settings.newDelayEachTime)
      live.delay = nextDelay();
  }
  double moment = interval > 0 ? m_live[index].lastEmit : now;
  for (int i = 0; i < count; ++i) {
    moment += interval;
    if (settings.chance > 0 && m_chance.Unit() > settings.chance)
      continue;
    Matrix place = PlaceOnShape(settings, static_cast<std::uint32_t>(m_live[index].emitted), m_chance);
    if (std::abs(settings.randomAngle) >= 0.0001f) {
      const Matrix turn = Multiply(AroundY(m_chance.Between(-kPi, kPi)), AroundZ(m_chance.Around(settings.randomAngle)));
      place = Multiply(place, turn);
    }
    if (emitter.offset)
      place = Multiply(*emitter.offset, place);
    if (StartEffect(emitter.effect, index, m_live[index].emitted, moment, place) == kNone)
      break;
    ++m_live[index].emitted;
  }
  m_live[index].lastEmit = std::max(moment, now - interval);
}

float ParticleWorld::FadeOut(const Live& live) const {
  const Particle& settings = m_library->Kinds()[live.kind].settings;
  const float own = FadeAtEnd(settings, live.age * (settings.speedChangesPictures ? settings.speed : 1), live.lifetime);
  return own * (settings.fadesWithParent && live.parent != kNone ? FadeOut(m_live[live.parent]) : 1);
}

float ParticleWorld::Alpha(const Live& live, const Kind& kind) {
  const Particle& settings = kind.settings;
  float alpha = live.simpleAlpha ? *live.simpleAlpha : kind.alpha ? std::clamp(Calculate(*kind.alpha, live, kind), 0.0f, 1.0f) : 1;
  if (settings.fadeIn > 0)
    alpha *= std::min(live.time / settings.fadeIn, 1.0f);
  alpha *= FadeAtEnd(settings, live.time, live.lifetime);
  if (settings.fadesWithParent && live.parent != kNone)
    alpha *= FadeOut(m_live[live.parent]);
  return alpha;
}

// UpdateColor and AdvanceColorSingle in particle.cpp
std::array<std::uint8_t, 3> ParticleWorld::Color(const Live& live, const Kind& kind) const {
  using Pick = Particle::ColorPick;
  using Pulse = Particle::Pulse;
  const Particle& settings = kind.settings;
  const auto& colors = settings.colors;
  if (settings.colorPick == Pick::None || settings.colorPick == Pick::Formula)
    return {255, 255, 255};
  if (settings.colorPick == Pick::One || (settings.pulse == Pulse::None && !settings.endsAfterLifetime))
    return {colors[0][0], colors[0][1], colors[0][2]};
  const float time = settings.speedChangesPictures ? live.time : live.age;
  float part = live.pulse;
  if (settings.pulse == Pulse::None) {
    if (settings.renderPositionOnly)
      part = time / std::max(live.lifetime, 0.0001f);
  } else if (settings.pulse != Pulse::RandomHold) {
    float rate = settings.pulsesPerSecond;
    if (rate == 0 && settings.frames > 1)
      rate = settings.picturesPerSecond / static_cast<float>(settings.frames);
    const float pulses = time * std::max(rate, 0.0001f) + live.pulse;
    part = pulses - std::floor(pulses);
    if ((settings.pulse == Pulse::PingPong || settings.pulse == Pulse::PingPongRandom) && std::fmod(std::floor(pulses), 2.0f) != 0)
      part = 1 - part;
  }
  const auto stored = [&](std::size_t i) { return Vector{float(colors[i][0]), float(colors[i][1]), float(colors[i][2])}; };
  Vector from = stored(0), to = stored(1);
  bool secondHalf = false;
  if (settings.colorPick == Pick::Four) {
    from = live.colors[0];
    to = live.colors[1];
  } else if (settings.colorPick == Pick::Three) {
    const float middle = settings.pulseMiddle / 100;
    secondHalf = part >= middle;
    if (secondHalf) {
      part = middle < 1 ? (part - middle) / (1 - middle) : 1;
      from = to;
      to = stored(2);
    } else {
      part /= middle;
    }
  }
  if (settings.colorRamp != Particle::ColorRamp::Linear) {
    const bool startsSlowly = (settings.colorRamp == Particle::ColorRamp::Accelerate) != secondHalf;
    part = startsSlowly ? 1 - std::cos(part * kPi / 2) : std::sin(part * kPi / 2);
  }
  std::array<std::uint8_t, 3> out;
  for (std::size_t i = 0; i < 3; ++i)
    out[i] = static_cast<std::uint8_t>(std::clamp(from[i] + part * (to[i] - from[i]), 0.0f, 255.0f));
  return out;
}

// The matrix of the rectangle: its width, its height and its front. The functions Align... in particle.cpp
Matrix ParticleWorld::Aligned(const Live& live, const Kind& kind, const Matrix& base) const {
  using Align = Particle::Align;
  const Vector place = vexxed::Move(base);
  const Vector toCamera = m_camera.position - place;
  Matrix out = base;
  if (kind.settings.align == Particle::Align::Screen)
    return FromAxes({m_camera.view[0][0], m_camera.view[0][1], m_camera.view[0][2]}, {m_camera.view[1][0], m_camera.view[1][1], m_camera.view[1][2]},
                    {m_camera.view[2][0], m_camera.view[2][1], m_camera.view[2][2]}, place);
  if (kind.settings.align == Particle::Align::ScreenExact) {
    const Vector front = Direction(toCamera, {0, 0, 1}), up = Direction(Vector{0, 1, 0} - front * front[1], {0, 0, 1});
    return FromAxes(Cross(up, front), up, front, place);
  }
  if (kind.settings.align == Particle::Align::Direction)
    return FromAxes(Cross(live.direction, live.up), live.up, live.direction, place);
  if (kind.settings.align == Particle::Align::GlobalY) out = AroundY(std::atan2(toCamera[0], toCamera[2]));
  else if (kind.settings.align == Particle::Align::GlobalUp || kind.settings.align == Particle::Align::GlobalDown)
    out = Turned({kind.settings.align == Align::GlobalUp ? -kPi / 2 : kPi / 2, Angles(base)[1], live.roll});
  else if (kind.settings.align == Particle::Align::Position) out = kNoChange;
  else return base;
  SetMove(out, place);
  return out;
}

bool ParticleWorld::IsShown(const Live& live, const Kind& kind) const {
  if (live.hidden)
    return false;
  const Vector away = m_camera.position - vexxed::Move(live.base);
  const float distance = Dot(away, away);
  const float farthest = kind.settings.visibleFarSquared < 0 ? 99999 : kind.settings.visibleFarSquared;
  return distance >= kind.settings.visibleNearSquared && (farthest == 0 || distance <= farthest);
}

// RenderParticle in particle.cpp
void ParticleWorld::AddQuad(const Live& live, const Kind& kind, const Matrix& base, Particle::Color color) {
  const Particle& settings = kind.settings;
  const float distance = Length(m_camera.position - vexxed::Move(base));
  float scale = live.scale[2];
  const float range = settings.farDistance - settings.nearDistance;
  if ((settings.nearScale != 1 || settings.farScale != 1) && range > 0)
    scale *= settings.nearScale + (settings.farScale - settings.nearScale) * std::clamp((distance - settings.nearDistance) / range, 0.0f, 1.0f);
  const float width = live.scale[0] * scale, height = live.scale[1] * scale;
  if (!CanSee(vexxed::Move(base), std::hypot(width, height)))
    return;
  // Where the lower left corner is, seen from the anchor
  const auto anchor = static_cast<int>(settings.anchor);
  const float left = static_cast<float>(anchor % 3) * -0.5f * width;
  const float bottom = (static_cast<float>(anchor / 3) * 0.5f - 1) * height;
  const float s = std::sin(live.roll), c = std::cos(live.roll);
  const Matrix matrix = Aligned(live, kind, base);
  const auto corner = [&](float x, float y) { return Transform(matrix, {c * x - s * y, c * y + s * x, 0}); };
  Quad quad{{corner(left, bottom), corner(left + width, bottom), corner(left + width, bottom + height), corner(left, bottom + height)},
            color, 0, 0, 1, 1, 0, settings.blend, settings.drawOrder, distance, settings.postEffect};
  const int side = std::max(settings.sheetSide, 1);
  const int picture = std::max(live.shownPicture, 0);
  const int cell = picture % (side * side);
  const float size = 1 / static_cast<float>(side);
  quad.left = static_cast<float>(cell % side) * size;
  quad.top = static_cast<float>(cell / side) * size;
  quad.right = quad.left + size;
  quad.bottom = quad.top + size;
  if (settings.mirrorWidth)
    std::swap(quad.left, quad.right);
  if (settings.mirrorHeight)
    std::swap(quad.top, quad.bottom);
  quad.picture = static_cast<std::uint32_t>(kind.firstPicture + std::min(static_cast<std::size_t>(picture / (side * side)), kind.pictures - 1));
  m_quads.push_back(quad);
}

const std::vector<ParticleWorld::Quad>& ParticleWorld::Quads() {
  m_quads.clear();
  for (const Live& live : m_live) {
    const Kind& kind = m_library->Kinds()[live.kind];
    if (!live.alive || !live.placed || live.ending || live.paused || kind.pictures == 0 || !IsShown(live, kind))
      continue;
    if (kind.settings.align == Particle::Align::Direction && Length(live.up) == 0)
      continue; // it has not moved yet
    const auto alpha = static_cast<std::uint8_t>(Alpha(live, kind) * 255);
    if (alpha == 0)
      continue;
    const auto [red, green, blue] = Color(live, kind);
    const Particle::Color color = {red, green, blue, alpha};
    AddQuad(live, kind, live.base, color);
    for (const Matrix& earlier : live.earlier)
      AddQuad(live, kind, earlier, color);
  }
  std::stable_sort(m_quads.begin(), m_quads.end(), [](const Quad& a, const Quad& b) {
    const auto far = [](const Quad& quad) { return quad.order == Particle::DrawOrder::Sorted ? -quad.distance : 0; };
    return std::tuple(a.bends, a.order, far(a), a.picture, a.blend) < std::tuple(b.bends, b.order, far(b), b.picture, b.blend);
  });
  return m_quads;
}

std::vector<ParticleWorld::Model> ParticleWorld::Models() {
  std::vector<Model> out;
  for (const Live& live : m_live) {
    const Kind& kind = m_library->Kinds()[live.kind];
    if (!live.alive || !live.placed || live.ending || live.paused || kind.model == kNone || kind.settings.invisible || !IsShown(live, kind))
      continue;
    const float opacity = Alpha(live, kind);
    if (opacity <= 0)
      continue;
    Matrix place = Aligned(live, kind, live.base);
    for (auto& row : place) {
      for (std::size_t i = 0; i < 3; ++i)
        row[i] *= live.scale[i];
    }
    out.push_back({kind.model, place, opacity});
  }
  return out;
}

} // namespace vexxed
