#include "creature_things.hpp"

#include "files/tree_archive.hpp"
#include "video/level_reactions.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace vexxed {

using namespace vector_math;

namespace {

constexpr char kScream[] = "scream"; // the mode

std::string FileName(const std::string& name) {
  const std::string clean = CleanFileName(name);
  const std::size_t root = clean.find("data\\");
  return root == std::string::npos ? clean : clean.substr(root);
}

Vector PlaceOf(const Matrix& m) { return {m[0][3], m[1][3], m[2][3]}; }
Matrix At(const Vector& place) {
  Matrix out = kNoChange;
  for (std::size_t i = 0; i < 3; ++i)
    out[i][3] = place[i];
  return out;
}
Matrix Scaled(float scale) {
  Matrix out = kNoChange;
  for (std::size_t i = 0; i < 3; ++i)
    out[i][i] = scale;
  return out;
}
// The same directions, but without its size
Matrix WithoutScale(Matrix m) {
  for (std::size_t column = 0; column < 3; ++column) {
    const float length = std::max(Length({m[0][column], m[1][column], m[2][column]}), 1e-6f);
    for (std::size_t row = 0; row < 3; ++row)
      m[row][column] /= length;
  }
  return m;
}

// Turns back what `turn` turns, without its place
Matrix Opposite(const Matrix& turn) {
  Matrix out = kNoChange;
  for (std::size_t i = 0; i < 3; ++i)
    for (std::size_t j = 0; j < 3; ++j)
      out[i][j] = turn[j][i];
  return out;
}

// A throwing star flies on its edge, and rolls forward.
Matrix PlaceStar(const FlyingThing& thing) {
  constexpr float kTurn = -4 * 3.14159265f; // a second
  const float yaw = std::atan2(-thing.velocity[0], -thing.velocity[2]), roll = thing.age * kTurn;
  const float s = std::sin(yaw), c = std::cos(yaw), t = std::sin(roll), d = std::cos(roll);
  const Matrix turn = {{{c, 0, s, 0}, {0, 1, 0, 0}, {-s, 0, c, 0}}}, rolled = {{{1, 0, 0, 0}, {0, d, -t, 0}, {0, t, d, 0}}};
  return Multiply(At(thing.position), Multiply(turn, rolled));
}

} // namespace

std::optional<CreatureThings::Kind> CreatureThings::Read(const std::string& name, const ParticleEffects::Files& files, std::string& error) {
  const auto data = files.read(name, error);
  const auto file = data ? ParseCompiledText(*data, error) : std::nullopt;
  if (!file)
    return std::nullopt;
  const auto actor = std::find_if(file->begin(), file->end(), [](const TextPart& part) { return part.name == "actor"; });
  if (actor == file->end())
    return std::nullopt;
  Kind out;
  if (const TextPart* const scale = actor->Find("scale"); scale && !scale->numbers.empty())
    out.scale = static_cast<float>(scale->numbers[0]);
  if (const TextPart* const variables = actor->Find("actor_variables"))
    if (const TextPart* const gravity = variables->Find("gravity"))
      out.gravity = static_cast<float>(gravity->Number());
  if (const TextPart* const points = actor->Find("hotps"); points && !points->parts.empty()) {
    out.grip = points->parts[0].text;
    if (const TextPart* const place = points->parts[0].Find("pos"); place && place->numbers.size() == 3)
      for (std::size_t i = 0; i < 3; ++i)
        out.gripPlace[i] = static_cast<float>(place->numbers[i]);
  }
  if (const TextPart* const shapes = actor->Find("cols")) { // the first one is for Vexx, the second for what is solid
    std::size_t number = 0;
    for (const TextPart& shape : shapes->parts) {
      const TextPart *const size = shape.Find("size"), *const place = shape.Find("pos");
      if (!size || !(size->Number() > 0) || number >= 2)
        continue;
      if (number == 0 && place && place->numbers.size() == 3)
        for (std::size_t i = 0; i < 3; ++i)
          out.blade[i] = static_cast<float>(place->numbers[i]);
      (number++ == 0 ? out.radius : out.solid) = static_cast<float>(size->Number()) * out.scale / 2;
    }
  }
  const TypeLinks links = ReadTypeLinks(*file);
  for (const Link& link : links.links.All()) {
    if (link.cause.kind != CauseKind::Setup && link.cause.kind != CauseKind::Collided)
      continue;
    for (const LinkEvent& event : link.events) {
      if (event.kind == EventKind::Damage)
        out.damage = static_cast<float>(event.parameters.Number("damage"));
      if (event.kind != EventKind::SpawnParticle)
        continue;
      const std::size_t effect = m_effects.Load(FileName(event.parameters.Text("name")), files, error);
      if (effect != ParticleLibrary::kNone)
        (link.cause.kind == CauseKind::Setup ? out.effects : out.endEffects).push_back(effect);
    }
  }
  if (const TextPart* const mesh = actor->Find("actor_mesh"); mesh && !mesh->text.empty())
    if (auto model = files.model(FileName(mesh->text), error)) {
      out.model = m_models.size();
      m_models.push_back(std::move(*model));
    }
  return out;
}

void CreatureThings::LoadBolt(const std::string& type, const LinkEvent& event, const ParticleEffects::Files& files) {
  const auto number = [&](const char* name, float usual) {
    const auto value = static_cast<float>(event.parameters.Number(name));
    return value > 0 ? value : usual;
  };
  // Yabu has two: one holds Vexx, and one goes from hand to hand. Those that only end one do not count.
  const std::string key = SameName(event.parameters.Text("mode"), kScream) ? type + kScream : type;
  if (event.parameters.Text("shpn").empty() && m_boltKinds.contains(key))
    return;
  std::string error;
  const std::size_t effect = m_effects.Load(FileName(event.parameters.Text("pfn")), files, error);
  if (effect == ParticleLibrary::kNone)
    return;
  LightningSettings settings;
  settings.wave = number("sws", settings.wave);
  settings.spread = number("sv", settings.spread);
  settings.length = number("sl", settings.length);
  settings.lengthSpread = number("slv", 0);
  settings.leastSteps = static_cast<int>(number("mbf", 5));
  settings.hasBranches = event.parameters.Integer("sb") != 0;
  settings.leastBranchLifetime = static_cast<int>(number("minsbl", static_cast<float>(settings.leastBranchLifetime)));
  settings.mostBranchLifetime = static_cast<int>(number("maxsbl", static_cast<float>(settings.mostBranchLifetime)));
  settings.leastBranchPieces = static_cast<int>(number("minsbns", static_cast<float>(settings.leastBranchPieces)));
  settings.mostBranchPieces = static_cast<int>(number("maxsbns", static_cast<float>(settings.mostBranchPieces)));
  m_boltKinds[key] = {settings, event.parameters.Text("shpn"), event.parameters.Text("thpn"), effect};
}

void CreatureThings::Strike(std::size_t object, const LevelReactions& reactions, std::optional<std::size_t> to, const Vector& target, float passed, bool screams) {
  const auto kind = m_boltKinds.find(m_level.objects[object].type->file + (screams ? kScream : ""));
  if (kind == m_boltKinds.end())
    return;
  auto bolt = std::find_if(m_bolts.begin(), m_bolts.end(), [&](const Bolt& one) { return one.owner == object; });
  if (bolt == m_bolts.end())
    bolt = m_bolts.insert(m_bolts.end(), {object, Lightning(kind->second.settings, static_cast<std::uint32_t>(object + 1))});
  bolt->isUsed = true;
  bolt->line.Update(PlaceOf(reactions.PlaceOfHotPoint(object, kind->second.from)), to ? PlaceOf(reactions.PlaceOfHotPoint(*to, kind->second.to)) : target, passed);
  m_effects.World().DrawAlong(kind->second.effect, bolt->line.Points());
  for (const auto& branch : bolt->line.Branches())
    m_effects.World().DrawAlong(kind->second.effect, branch.points);
}

void CreatureThings::LoadFor(const LinkedLevel::Type& type, const ParticleEffects::Files& files) {
  const auto look = [&](const LinkSet& links) {
    for (const Link& link : links.All())
      for (const LinkEvent& event : link.events) {
        if (event.kind == EventKind::Lightning)
          LoadBolt(type.file, event, files);
        if (event.kind != EventKind::SpawnActor)
          continue;
        const std::string name = FileName(event.parameters.Text("actor"));
        if (m_numbers.contains(name))
          continue;
        std::string error;
        auto kind = Read(name, files, error);
        if (!kind) {
          std::fprintf(stderr, "WARNING: %s is missing: %s\n", name.c_str(), error.c_str());
          continue;
        }
        // MachConn, right after it, tells where it is fixed: the medallions of Yabu
        for (const LinkEvent& other : link.events)
          if (other.kind == EventKind::MachineConnect && other.target == LinkTarget::SpawnedByThis && SameName(other.parameters.Text("thp"), kind->grip))
            kind->hand = other.parameters.Text("shp");
        m_numbers.emplace(name, m_kinds.size());
        m_kinds.push_back(std::move(*kind));
      }
  };
  look(type.links.links);
  for (const auto& timed : type.links.timed)
    look(timed.links);
}

void CreatureThings::Load(const std::vector<std::size_t>& objects, const ParticleEffects::Files& files) {
  for (const std::size_t object : objects)
    LoadFor(*m_level.objects[object].type, files);
  for (const auto& [name, type] : m_level.laterTypes)
    LoadFor(*type, files);
}

void CreatureThings::Drop(std::size_t object) {
  std::erase_if(m_held, [&](const Held& one) { return one.owner == object; });
}

void CreatureThings::Spawn(const Owner& owner, const LinkEvent& event, const Matrix& place, const Vector& target) {
  const auto found = m_numbers.find(FileName(event.parameters.Text("actor")));
  if (found == m_numbers.end())
    return;
  const Kind& kind = m_kinds[found->second];
  if (!kind.grip.empty()) { // it takes it into its hand
    std::erase_if(m_held, [&](const Held& one) { return one.owner == owner.object && m_kinds[one.kind].grip == kind.grip; });
    m_held.push_back({owner.object, found->second});
    return;
  }
  if (owner.species == Species::Whisper || owner.species == Species::Snicker) {
    Glow glow{owner.object, {}};
    for (const std::size_t effect : kind.effects)
      glow.effects.push_back(m_effects.Start(effect, At(owner.position), true));
    m_glows.push_back(std::move(glow));
    return;
  }
  // HandleSpawnedActor of the Flemblossoms
  FlyingThing thing;
  thing.kind = found->second;
  thing.owner = owner.object;
  thing.radius = 0.28f; // the original finds it from the effect
  thing.solid = 0.1f;
  if (owner.species == Species::Flemblossom2) {
    constexpr float kSpeed = 15, kHeight = 0.75f;
    Vector way = target - owner.position;
    way[1] = 0;
    way = Direction(way, {0, 0, -1});
    thing.position = owner.position + way + Vector{0, kHeight, 0};
    thing.velocity = way * kSpeed;
  } else {
    constexpr float kTime = 0.75f, kHeight = 4, kGravity = 9.8f;
    thing.gravity = kind.gravity * kGravity;
    thing.position = PlaceOf(place);
    const Vector way = target - owner.position;
    thing.velocity = SpeedToReach(way, kTime, thing.gravity);
    thing.velocity[1] = SpeedToRise(way, kHeight, thing.gravity);
  }
  Fly(thing);
}

void CreatureThings::Throw(const Owner& owner, const LinkEvent& event, const Vector& target) {
  const auto held = std::find_if(m_held.begin(), m_held.end(), [&](const Held& one) { return one.owner == owner.object && SameName(m_kinds[one.kind].grip, "swordgrip"); });
  if (held == m_held.end())
    return;
  const Kind& kind = m_kinds[held->kind];
  FlyingThing thing;
  thing.kind = held->kind;
  thing.owner = owner.object;
  thing.radius = kind.radius;
  thing.solid = kind.solid;
  thing.staysInWall = 0.1f;
  thing.position = PlaceOf(held->place);
  const double seconds = event.parameters.Number("t");
  thing.velocity = SpeedToReach(target - thing.position, seconds > 0 ? static_cast<float>(seconds) : 0.5f, 0);
  m_held.erase(held);
  Fly(thing);
}

void CreatureThings::Fly(FlyingThing thing) {
  Flight flight{m_flying.Add(thing), {}};
  for (const std::size_t effect : m_kinds[thing.kind].effects)
    flight.effects.push_back(m_effects.Start(effect, At(thing.position), true));
  m_flights.push_back(std::move(flight));
}

const std::vector<CreatureThings::Hit>& CreatureThings::Update(float passed, const LevelReactions& reactions, const SolidWorld& solids, const Prey* prey,
                                                       const std::function<std::optional<Owner>(std::size_t object)>& findOwner) {
  m_hits.clear();
  std::erase_if(m_bolts, [](Bolt& bolt) { return !std::exchange(bolt.isUsed, false); });
  for (const auto& [event, thing] : m_flying.Update(passed, solids, prey)) {
    if (event == FlyingThings::Event::Kind::HitVexx)
      m_hits.push_back({thing.owner, thing.position - thing.velocity, thing.damage});
    if (event != FlyingThings::Event::Kind::Over)
      for (const std::size_t effect : m_kinds[thing.kind].endEffects)
        m_effects.Start(effect, At(thing.position));
    if (event != FlyingThings::Event::Kind::Over)
      continue;
    const auto flight = std::find_if(m_flights.begin(), m_flights.end(), [&](const Flight& one) { return one.number == thing.number; });
    if (flight == m_flights.end())
      continue;
    for (const auto effect : flight->effects)
      m_effects.World().End(effect);
    m_flights.erase(flight);
  }

  for (const Kind& kind : m_kinds)
    if (kind.model != kNone)
      m_models[kind.model].places.clear();
  for (const FlyingThing& thing : m_flying.All()) {
    for (const Flight& flight : m_flights)
      if (flight.number == thing.number)
        for (const auto effect : flight.effects)
          m_effects.World().Move(effect, At(thing.position));
    if (const Kind& kind = m_kinds[thing.kind]; kind.model != kNone)
      m_models[kind.model].places.push_back(Multiply(PlaceStar(thing), Scaled(kind.scale)));
  }
  std::erase_if(m_glows, [&](const Glow& glow) {
    const auto owner = findOwner(glow.owner);
    const bool isShown = owner && owner->isShown;
    for (const auto effect : glow.effects)
      if (isShown)
        m_effects.World().Move(effect, WithoutScale(reactions.PlaceOfHotPoint(glow.owner, "Trail")));
      else
        m_effects.World().End(effect);
    return !isShown;
  });
  std::erase_if(m_held, [&](Held& held) {
    const auto owner = findOwner(held.owner);
    if (!owner)
      return true;
    const Kind& kind = m_kinds[held.kind];
    Matrix hand = WithoutScale(reactions.PlaceOfHotPoint(held.owner, kind.hand.empty() ? kind.grip : kind.hand));
    if (!kind.hand.empty()) { // CMachineConnection::ConnectMachineParts: it first stands like its owner, and turns with the bone from then on
      if (!held.turn)
        held.turn = Multiply(Opposite(hand), WithoutScale(reactions.PlaceOfHotPoint(held.owner, "")));
      const Vector place = PlaceOf(hand);
      hand = Multiply(hand, *held.turn);
      for (std::size_t i = 0; i < 3; ++i)
        hand[i][3] = place[i];
    }
    held.place = Multiply(Multiply(hand, Scaled(kind.scale)), At(kind.gripPlace * -1));
    if (owner->isShown && kind.model != kNone)
      m_models[kind.model].places.push_back(held.place);
    if (owner->isStriking && kind.damage > 0 && prey && prey->isThere && DistanceToPrey(*prey, Transform(held.place, kind.blade)) < kind.radius)
      m_hits.push_back({held.owner, owner->position, kind.damage});
    return false;
  });
  return m_hits;
}

} // namespace vexxed
