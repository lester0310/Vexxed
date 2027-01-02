#include "level_effects.hpp"

#include "animation/pose.hpp"
#include "creatures/creature.hpp"
#include "files/tree_archive.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>

namespace vexxed {
namespace {

using Vector = std::array<float, 3>;

constexpr int kMostLevels = 8; // of objects that belong to objects

// The names are those of the developers' computers: Y:\Data\... or $\Data\...
std::string FileName(const std::string& name) {
  const std::string clean = CleanFileName(name);
  const std::size_t root = clean.find("data\\");
  return root == std::string::npos ? clean : clean.substr(root);
}

float Real(double value) { return std::isfinite(value) && std::fabs(value) < 1e30 ? static_cast<float>(value) : 0; }

// Three numbers, or one for all three.
Vector ReadVector(const TextPart& part, const char* name, Vector other) {
  const TextPart* found = part.Find(name);
  if (!found || found->numbers.empty())
    return other;
  for (std::size_t i = 0; i < 3; ++i)
    other[i] = Real(found->numbers[found->numbers.size() == 3 ? i : 0]);
  return other;
}
double ReadNumber(const TextPart& part, const char* name, double other) {
  const TextPart* found = part.Find(name);
  return found ? found->Number(other) : other;
}

// Hidden and invisible objects do not show their effects. The setting A_SOFF 64 also makes an object invisible, but leaves
// the effects.
struct Showing {
  float hiddenFor = 0;
  bool isInvisible = false, isRendered = true, isSolid = true, isOn = true, isUpdated = true, crushes = false, spinsOnOwnAxes = false, bounces = true, harms = true;
  std::optional<bool> entersRegions;
  float opacity = 1;
  Vector turnSeconds{}; // for one turn around each axis; 0: none

  void Apply(const TextPart& settings) {
    for (const TextPart& part : settings.parts) {
      if (part.name == "spinx" || part.name == "spiny" || part.name == "spinz")
        turnSeconds[static_cast<std::size_t>(part.name.back() - 'x')] = Real(part.Number());
      else if (part.name == "hide")
        hiddenFor = Real(part.Number());
      else if (part.name == "relrot")
        spinsOnOwnAxes = part.Number() != 0;
      else if (part.name == "turnon")
        isOn = part.Number() != 0;
      else if (part.name == "invisible") {
        isInvisible = part.Number() != 0;
        isRendered = !isInvisible;
      } else if (part.name == "a_son" || part.name == "a_soff") {
        const auto bits = static_cast<std::int64_t>(std::clamp(part.Number(), -4294967296.0, 4294967296.0));
        isRendered = (bits & 64) != 0 ? part.name == "a_son" : isRendered;
        isSolid = (bits & 128) != 0 ? part.name == "a_son" : isSolid;
        isUpdated = (bits & 16384) != 0 ? part.name != "a_son" : isUpdated; // this one forbids something
        crushes = (bits & 2048) != 0 ? part.name == "a_son" : crushes;
        bounces = (bits & 1) != 0 ? part.name == "a_son" : bounces;
        harms = (bits & 2) != 0 ? part.name == "a_son" : harms;
        entersRegions = (bits & 32) != 0 ? part.name == "a_son" : entersRegions;
      } else if (part.name == "a_alp")
        opacity = Real(part.Number());
    }
  }
  bool ShowsEffects() const { return hiddenFor == 0 && !isInvisible; }
  Vector Spin() const { // degrees a second
    Vector spin{};
    for (std::size_t i = 0; i < 3; ++i)
      spin[i] = std::fabs(turnSeconds[i]) > 1e-3f ? 360 / turnSeconds[i] : 0;
    return spin;
  }
};

void Apply(const TextPart& settings, RegionSettings& region) {
  region.density = Real(ReadNumber(settings, "density", region.density));
  region.drag = Real(ReadNumber(settings, "drag", region.drag));
  region.types = static_cast<std::uint32_t>(std::clamp(ReadNumber(settings, "a_mt", region.types), 0.0, 4294967295.0));
  region.isOn = ReadNumber(settings, "turnon", region.isOn ? 1 : 0) != 0;
  region.appliesTo = static_cast<std::uint32_t>(std::clamp(ReadNumber(settings, "r_at", region.appliesTo), 0.0, 4294967295.0));
  region.triggerTypes = static_cast<std::uint32_t>(std::clamp(ReadNumber(settings, "r_tt", region.triggerTypes), 0.0, 4294967295.0));
  // CRegion::MemberProperties in Region.cpp
  const auto effect = [&](const std::string& name, RegionSettings::Effect& out) {
    out = static_cast<RegionSettings::Effect>(std::clamp(static_cast<int>(Real(ReadNumber(settings, (name + "effect").c_str(), static_cast<int>(out)))), 0, 4));
  };
  const auto number = [&](const std::string& name, float& out) { out = Real(ReadNumber(settings, name.c_str(), out)); };
  const auto axes = [&](const std::string& name, std::array<float, 3>& out) {
    for (std::size_t i = 0; i < 3; ++i)
      number(name + "xyz"[i], out[i]);
  };
  const auto field = [&](const std::string& name, RegionSettings::Field& out) {
    effect(name, out.effect);
    out.isRelative = ReadNumber(settings, (name + "isrelative").c_str(), out.isRelative ? 1 : 0) != 0;
    axes(name + "field", out.strength);
    axes(name + "ramp", out.ramp);
  };
  field("linear", region.linear);
  field("axial", region.axial);
  field("planar", region.planar);
  field("circular", region.circular);
  effect("point", region.point.effect);
  number("pointfield", region.point.strength);
  number("pointramp", region.point.ramp);
  effect("path", region.path.effect);
  number("pathfield", region.path.strength);
  number("pathramp", region.path.ramp);
  number("pathinfield", region.path.inward);
  number("pathinramp", region.path.inwardRamp);
  region.path.isFlat = ReadNumber(settings, "pathinish", region.path.isFlat ? 1 : 0) != 0;
}

void Apply(const TextPart& settings, SensorSettings& sensor) {
  sensor.leastRadius = std::max(Real(ReadNumber(settings, "minradius", sensor.leastRadius)), 0.0f);
  sensor.ignoresHeight = ReadNumber(settings, "ignoreheightdelta", sensor.ignoresHeight ? 1 : 0) != 0;
  sensor.isInverted = ReadNumber(settings, "invert", sensor.isInverted ? 1 : 0) != 0;
}

struct PathSettings {
  std::uint32_t id = 0;
  float heldFor = 0;
  bool slides = false, isHeightFree = false;
  LinkedLevel::PathSlide slide;

  void Apply(const TextPart& settings) {
    if (const double number = ReadNumber(settings, "pathid", 0); number > 0 && number < 4294967296.0)
      id = static_cast<std::uint32_t>(number);
    slides = ReadNumber(settings, "slidesonpath", slides ? 1 : 0) != 0;
    isHeightFree = ReadNumber(settings, "freepathy", isHeightFree ? 1 : 0) != 0;
    slide.push = Real(ReadNumber(settings, "pathpush", slide.push));
    slide.warpsBack = ReadNumber(settings, "pathslidewarpsback", slide.warpsBack ? 1 : 0) != 0;
    slide.gravity = Real(ReadNumber(settings, "gravity", slide.gravity));
    heldFor = Real(ReadNumber(settings, "hold", heldFor));
  }
  std::uint32_t Id() const { return slides ? 0 : id; }
};

void Apply(const TextPart& settings, LinkedLevel::OwnValue& own) {
  if (const TextPart* file = settings.Find("a_hif"); file && !file->text.empty())
    own.file = FileName(file->text);
  own.item = static_cast<int>(std::clamp(ReadNumber(settings, "a_hii", own.item), -1e6, 1e6));
}

// Those that only show where something is, or that others use, have the bit 1 in FLAG.
// `needed`: only those that do one of these things, in the order of the file.
void ReadBalls(const TextPart& shapes, std::vector<LinkedLevel::Ball>& balls, std::uint8_t needed) {
  for (const TextPart& shape : shapes.parts) {
    const TextPart *kind = shape.Find("type"), *settings = shape.Find("prps");
    if (shape.name != "coll" || !kind || !SameName(kind->text, "S"))
      continue;
    const int given = static_cast<int>(Real(ReadNumber(settings && settings->Find("flag") ? *settings : shape, "flag", 0)));
    if (const std::uint8_t flags = LinkedLevel::ShapeFlags(given); (flags & needed) != 0)
      balls.push_back({ReadVector(shape, "pos", {}), ReadVector(shape, "size", {})[0] / 2, flags});
  }
}

class Loader {
public:
  Loader(LinkedLevel& level, const Level::ReadFile& read) : m_level(level), m_read(read) {}

  struct Type {
    std::shared_ptr<LinkedLevel::Type> shared;
    std::vector<std::string> lists; // of objects that belong to it
    Vector scale{1, 1, 1};
    Showing showing;
    RegionSettings region;
    PlatformSettings platform;
    TiltSettings tilt;
    FacingSettings facing;
    RopeSettings rope;
    HarmSettings harm;
    std::optional<GeneratorSettings> generator;
    SensorSettings sensor;
    BounceSettings bounce;
    PathSettings path;
    LevelFog fog;
    std::optional<LevelLight> light;
    SpotShadow shadow;
    LinkedLevel::OwnValue own;
  };
  struct Origin {
    Vector position{}, degrees{}, scale{1, 1, 1};
  };

  const Type* FindType(const std::string& name, std::string& error) {
    const auto [found, isNew] = m_types.try_emplace(name);
    if (isNew)
      found->second = ReadType(name, error);
    return found->second.shared ? &found->second : nullptr;
  }

  // Those that the creatures of the level can become, and what these can become
  void AddLaterTypes() {
    std::vector<std::shared_ptr<const LinkedLevel::Type>> next;
    for (const auto& object : m_level.objects)
      if (object.type->creature)
        next.push_back(object.type);
    std::set<const LinkedLevel::Type*> known;
    while (!next.empty()) {
      const auto type = next.back();
      next.pop_back();
      if (!known.insert(type.get()).second)
        continue;
      for (const Link& link : type->links.links.All())
        for (const LinkEvent& event : link.events) {
          if (event.kind != EventKind::RespawnGame || event.parameters.Text("r").empty())
            continue;
          const std::string name = FileName(event.parameters.Text("r"));
          std::string error;
          const Type* other = FindType(name, error);
          if (other && other->shared->creature && m_level.laterTypes.emplace(name, other->shared).second)
            next.push_back(other->shared);
        }
    }
  }

  bool AddList(const std::string& name, const Origin* origin, int depth, std::string& error) {
    auto [list, isNew] = m_lists.try_emplace(name);
    if (isNew) {
      const auto data = m_read(name, error);
      list->second = data ? ParseCompiledText(*data, error) : std::nullopt;
      if (list->second)
        for (const TextPart& part : *list->second)
          if (part.name == "path")
            if (auto path = LevelPath::Read(part))
              m_level.paths.push_back(std::move(*path));
      if (list->second)
        for (const TextPart& part : *list->second)
          if (part.name == "navdata")
            m_level.ways = WayPoints::Read(part);
    }
    if (!list->second)
      return false;
    for (const TextPart& part : *list->second)
      if ((part.name == "actor" || part.name == "fragment") && !AddObject(part, origin, depth, error))
        return false;
    return true;
  }

  void AddSpares(const std::string& name, int count) {
    std::string error;
    const Type* type = FindType(name, error);
    for (int i = 0; type && i < count; ++i) {
      LinkedLevel::Object& object = m_level.objects.emplace_back();
      object.type = type->shared;
      object.scale = type->scale;
      object.region = type->region;
      object.facing = type->facing;
      object.harm = type->harm;
      object.bounce = type->bounce;
      object.shadow = type->shadow;
      object.own = type->own;
      object.opacity = type->showing.opacity;
      object.isRendered = type->showing.isRendered;
      object.isSolid = type->showing.isSolid;
      object.isUpdated = type->showing.isUpdated;
      object.crushes = type->showing.crushes;
      object.entersRegions = type->showing.entersRegions.value_or(type->shared->EntersRegions());
      object.bounces = type->showing.bounces, object.harms = type->showing.harms;
      object.spinsOnOwnAxes = type->showing.spinsOnOwnAxes;
      object.spin = type->showing.Spin();
      object.showsEffects = type->showing.ShowsEffects(), object.heldFor = type->path.heldFor;
      object.isSpare = true;
      object.spareType = object.type;
    }
  }

private:
  Type ReadType(const std::string& name, std::string& error) {
    Type type;
    const auto data = m_read(name, error);
    const auto file = data ? ParseCompiledText(*data, error) : std::nullopt;
    if (!file)
      return type;
    const auto actor = std::find_if(file->begin(), file->end(), [](const TextPart& part) { return part.name == "actor"; });
    if (actor == file->end()) {
      error = "this file does not describe an object: " + name;
      return type;
    }
    type.shared = std::make_shared<LinkedLevel::Type>();
    LinkedLevel::Type& out = *type.shared;
    out.file = name;
    out.links = ReadTypeLinks(*file);
    out.expressions = ExpressionNames::Files(*actor);
    if (const TextPart* code = actor->Find("actor_code"))
      out.code = code->text;
    if (const std::string kind = CleanFileName(out.code); kind.starts_with("creature:") || kind.starts_with("bosses:"))
      out.creature = *actor;
    type.light = LevelLight::OfKind(out.code);
    type.sensor.kind = SameName(out.code, "ProximityMonitor") ? SensorSettings::Kind::Near : SameName(out.code, "LineMonitor") ? SensorSettings::Kind::Along : SensorSettings::Kind::None;
    if (SameName(out.code, "Widget") || SameName(out.code, "Astani text") || SameName(out.code, "Text Iterator"))
      out.widget = *actor;
    if (const TextPart* settings = actor->Find("actor_variables"); settings && (SameName(out.code, "CameraAttractor") || SameName(out.code, "CameraCircle") || SameName(out.code, "CameraPath") || SameName(out.code, "CameraVector")))
      out.camera = *settings;
    if (const TextPart* settings = actor->Find("actor_variables"); settings && SameName(out.code, "Portal"))
      out.portal = *settings;
    if (const TextPart* settings = actor->Find("actor_variables"); settings && SameName(out.code, "MiniGame: RingsReferee"))
      out.referee = *settings;
    if (const TextPart* box = actor->Find("actor_mesh_bounds"); box && box->numbers.size() >= 6)
      for (std::size_t i = 0; i < 3; ++i) {
        out.middle[i] = Real(box->numbers[i]);
        out.size[i] = Real(box->numbers[i + 3]);
      }
    if (const TextPart* model = actor->Find("actor_mesh"); model && !model->text.empty())
      out.model = FileName(model->text);
    out.isCharacter = out.model.ends_with(".atf");
    out.ground = Real(ReadNumber(*actor, "grnd_y", 0));
    if (const TextPart* modes = actor->Find("modes"))
      ReadModes(*modes, out.modes);
    // ParseUserModes: what an object without a class of its own can do. Most of these modes have no animation.
    if (const TextPart* modes = actor->Find("usermodes"); modes && !out.creature)
      for (const std::string& mode : modes->texts)
        if (std::none_of(out.modes.begin(), out.modes.end(), [&](const auto& one) { return SameName(one.name, mode); }))
          out.modes.push_back({mode, {}});
    type.scale = out.scale = ReadVector(*actor, "scale", type.scale);
    if (const TextPart* bounds = actor->Find("actor_mesh_bounds"); bounds && bounds->numbers.size() >= 6)
      for (std::size_t i = 0; i < 3; ++i) {
        type.platform.middle[i] = Real(bounds->numbers[i]);
        type.platform.size[i] = Real(bounds->numbers[i + 3]);
      }
    if (const TextPart* points = actor->Find("hotps"))
      for (const TextPart& point : points->parts)
        if (point.name == "hotp") {
          const TextPart* bone = point.Find("link");
          out.hotPoints.push_back({point.text, bone ? bone->text : "", static_cast<int>(Real(ReadNumber(point, "bone", -1))),
                                   ReadVector(point, "pos", {})});
        }
    std::uint32_t collides = 0, touches = 0; // which kinds of objects
    for (const TextPart& part : actor->parts) {
      if (part.name == "actorinstances" && !part.text.empty())
        type.lists.push_back(FileName(part.text));
      else if (part.name == "actor_variables") {
        type.showing.Apply(part);
        Apply(part, type.region);
        type.platform.Apply(part);
        type.tilt.Apply(part);
        type.facing.Apply(part);
        type.rope.Apply(part);
        type.harm.Apply(part);
        Apply(part, type.sensor);
        type.bounce.Apply(part);
        Apply(part, type.own);
        // A region has no body, so it stays, whatever its file says. The one that makes the heart for 100 shards would fall into the ground.
        out.gravity = out.code.ends_with("Region") ? 0 : Real(ReadNumber(part, "gravity", 0));
        out.elasticity = std::clamp(Real(ReadNumber(part, "elasticity", 1)), 0.0f, 1.0f);
        out.friction = std::max(Real(ReadNumber(part, "friction", 0)), 0.0f);
        // CBasicPhysics::ResetMass: a file that gives no weight means that nothing moves the thing, as with the weight 0.
        out.mass = LinkedLevel::MassFrom(ReadNumber(part, "mass", 0));
        if (SameName(out.code, GeneratorSettings::kCode))
          type.generator.emplace().Apply(part);
        type.path.Apply(part);
        type.fog.Apply(part);
        type.shadow.Apply(part);
        if (type.light)
          type.light->Apply(part);
        out.kinds = static_cast<std::uint32_t>(std::clamp(ReadNumber(part, "type", 0), 0.0, 4294967295.0));
        out.flags = static_cast<std::uint32_t>(std::clamp(ReadNumber(part, "a_fl", 0), 0.0, 4294967295.0));
        constexpr std::uint32_t kWorld = 2;
        collides = static_cast<std::uint32_t>(std::clamp(ReadNumber(part, "collides", 0), 0.0, 4294967295.0));
        touches = static_cast<std::uint32_t>(std::clamp(ReadNumber(part, "touches", 0), 0.0, 4294967295.0));
        if (ReadNumber(part, "isworld", 0) != 0)
          out.kinds = kWorld;
        out.isWorld = (out.kinds & kWorld) != 0;
        out.counters = static_cast<int>(std::clamp(ReadNumber(part, "counters", 0), 0.0, 1000.0));
        out.health = static_cast<float>(std::clamp(ReadNumber(part, "health", 0), 0.0, 1e6));
        out.maxHealth = static_cast<float>(std::clamp(ReadNumber(part, "maxhealth", out.health), 0.0, 1e6));
        out.minDamage = static_cast<float>(std::clamp(ReadNumber(part, "mindamage", 0), 0.0, 1e6));
        out.renderFlags = static_cast<std::uint32_t>(std::clamp(ReadNumber(part, "a_rnf", 0), 0.0, 4294967295.0));
        out.updateDistance = Real(ReadNumber(part, "au_d", -1));
        out.updateFlags = static_cast<std::uint32_t>(std::clamp(ReadNumber(part, "au_f", 0), 0.0, 4294967295.0));
        out.updateArea = Real(ReadNumber(part, "au_a", 0));
        out.density = Real(ReadNumber(part, "density", 0));
        out.interest = Real(ReadNumber(part, "inte", 0));
      }
    }
    // Those that stop at the level, for its own way, and those that meet others, which Vexx touches (IsTouched asks which)
    constexpr std::uint8_t kTouches = LinkedLevel::kStopsAtLevel | LinkedLevel::kMeetsObjects;
    if (const TextPart* shapes = actor->Find("cols"); shapes && ((out.kinds & LinkedLevel::kPickup) != 0 || LinkedLevel::IsFire(out)))
      ReadBalls(*shapes, out.balls, kTouches);
    else if (shapes && out.model.empty() && out.health > 0 && SameName(out.code, "Creature"))
      ReadBalls(*shapes, out.targets, LinkedLevel::kFeelsBlows);
    else if (shapes && out.model.empty() && SameName(out.code, "Actor"))
      ReadBalls(*shapes, out.touchBalls, kTouches);
    else if (std::vector<LinkedLevel::Ball> balls; shapes && !out.model.empty() && !out.isCharacter && out.gravity > 0 && out.elasticity < 1) {
      ReadBalls(*shapes, balls, LinkedLevel::kStopsAtLevel);
      out.fallRadius = balls.empty() ? 0 : balls[0].radius;
      out.isBall = out.fallRadius > 0 && SameName(out.code, "Creature");
    } else if (shapes && !out.isCharacter && SameName(out.code, "Actor"))
      ReadBalls(*shapes, out.touchBalls, kTouches);
    constexpr std::uint32_t kObjects = 1;
    if (!out.touchBalls.empty() && !out.model.empty() && (collides & kObjects) != 0)
      out.flyRadius = out.touchBalls[0].radius;
    constexpr std::uint32_t kGround = 2;
    if (!out.touchBalls.empty() && ((collides | touches) & kGround) != 0) {
      out.hitRadius = out.touchBalls[0].radius;
      out.goesOn = (collides & kGround) == 0;
    }
    return type;
  }

  static void ReadModes(const TextPart& modes, std::vector<LinkedLevel::Mode>& out) {
    for (const TextPart& part : modes.parts) {
      if (part.name != "mode")
        continue;
      LinkedLevel::Mode& mode = out.emplace_back(LinkedLevel::Mode{part.text, {}});
      if (const TextPart* properties = part.Find("prop"))
        mode.carried = static_cast<std::uint32_t>(std::clamp(ReadNumber(*properties, "mf", mode.carried), 0.0, 255.0));
      for (const TextPart& anim : part.parts) {
        const TextPart* file = anim.name == "anim" ? anim.Find("anim_file") : nullptr;
        if (!file || file->text.empty())
          continue;
        const TextPart* expr = anim.Find("morph_file");
        const int play = static_cast<int>(ReadNumber(anim, "play", 0));
        mode.clips.push_back({FileName(file->text), expr ? FileName(expr->text) : "", std::max(Real(ReadNumber(anim, "scal", 1)), 0.0f),
                              std::max(Real(ReadNumber(anim, "freq", 100)), 0.0f), play == 0, play == 3});
      }
      if (!mode.clips.empty()) {
        const auto& c = mode.clips[0];
        mode.animation = c.animation, mode.expressions = c.expressions, mode.speed = c.speed, mode.repeats = c.repeats, mode.backwards = c.backwards;
      }
    }
  }

  bool AddObject(const TextPart& part, const Origin* origin, int depth, std::string& error) {
    Origin place{ReadVector(part, "pos", {}), ReadVector(part, "rot", {}), ReadVector(part, "scale", {1, 1, 1})};
    if (origin) {
      place.position = Transform(PlaceObject(origin->position, origin->degrees, origin->scale), place.position);
      for (std::size_t i = 0; i < 3; ++i) {
        place.degrees[i] += origin->degrees[i];
        place.scale[i] *= origin->scale[i];
      }
    }
    std::string typeError;
    const Type* type = FindType(FileName(part.text), typeError);
    if (!type)
      return true;
    LinkedLevel::Object object;
    object.id = static_cast<std::uint32_t>(std::clamp(ReadNumber(part, "id", 0), 0.0, 4294967295.0));
    if (const TextPart* name = part.Find("name"))
      object.name = name->text;
    object.type = type->shared;
    object.position = place.position;
    object.degrees = place.degrees;
    object.scale = {place.scale[0] * type->scale[0], place.scale[1] * type->scale[1], place.scale[2] * type->scale[2]};
    object.place = PlaceObject(object.position, object.degrees, object.scale);
    object.links = ReadLinks(part);
    Showing showing = type->showing;
    object.region = type->region;
    object.platform = type->platform;
    object.tilt = type->tilt;
    object.facing = type->facing;
    if (SameName(object.type->code, "Spring Manager"))
      object.rope = type->rope;
    object.harm = type->harm;
    object.sensor = type->sensor;
    object.bounce = type->bounce;
    object.shadow = type->shadow;
    object.own = type->own;
    object.generator = type->generator;
    PathSettings path = type->path;
    path.Apply(part);
    if (const TextPart* settings = part.Find("actor_variables")) {
      showing.Apply(*settings);
      Apply(*settings, object.region);
      object.platform.Apply(*settings);
      object.tilt.Apply(*settings);
      object.facing.Apply(*settings);
      if (object.rope)
        object.rope->Apply(*settings);
      object.harm.Apply(*settings);
      Apply(*settings, object.sensor);
      object.bounce.Apply(*settings);
      if (object.generator)
        object.generator->Apply(*settings);
      object.lock.Apply(*settings);
      constexpr std::uint32_t kUsable = 2;
      if (const double flags = ReadNumber(*settings, "a_fl", -1); flags >= 0)
        object.flags = static_cast<std::uint32_t>(std::min(flags, 4294967295.0));
      object.isUsable = (object.flags.value_or(0) & kUsable) != 0;
      Apply(*settings, object.own);
      if (settings->Find("mass"))
        object.mass = LinkedLevel::MassFrom(ReadNumber(*settings, "mass", 0));
      if (settings->Find("gravity") && !type->shared->code.ends_with("Region")) // as for the type: a region has no body
        object.gravity = Real(ReadNumber(*settings, "gravity", 0));
      if (settings->Find("friction"))
        object.friction = std::max(Real(ReadNumber(*settings, "friction", 0)), 0.0f);
      if (settings->Find("elasticity"))
        object.elasticity = std::clamp(Real(ReadNumber(*settings, "elasticity", 1)), 0.0f, 1.0f);
      path.Apply(*settings);
      object.shadow.Apply(*settings);
      if (type->shared->creature)
        object.creature = *settings;
      if (type->shared->widget)
        object.widget = *settings;
      if (type->shared->camera)
        object.camera = *settings;
      if (type->shared->portal)
        object.portal = *settings;
      if (settings->Find("type"))
        object.kinds = static_cast<std::uint32_t>(std::clamp(ReadNumber(*settings, "type", 0), 0.0, 4294967295.0));
      object.group = static_cast<int>(std::clamp(ReadNumber(*settings, "a_gn", 0), 0.0, 255.0));
      if (settings->Find("counters"))
        object.counters = static_cast<int>(std::clamp(ReadNumber(*settings, "counters", 0), 0.0, 1000.0));
      if (settings->Find("inte"))
        object.interest = Real(ReadNumber(*settings, "inte", 0));
      if (settings->Find("health"))
        object.health = static_cast<float>(std::clamp(ReadNumber(*settings, "health", 0), 0.0, 1e6));
      if (settings->Find("maxhealth"))
        object.maxHealth = static_cast<float>(std::clamp(ReadNumber(*settings, "maxhealth", 0), 0.0, 1e6));
      if (settings->Find("mindamage"))
        object.minDamage = static_cast<float>(std::clamp(ReadNumber(*settings, "mindamage", 0), 0.0, 1e6));
      if (settings->Find("a_rnf"))
        object.renderFlags = static_cast<std::uint32_t>(std::clamp(ReadNumber(*settings, "a_rnf", 0), 0.0, 4294967295.0));
      if (settings->Find("au_d"))
        object.updateDistance = Real(ReadNumber(*settings, "au_d", -1));
      if (settings->Find("au_f"))
        object.updateFlags = static_cast<std::uint32_t>(std::clamp(ReadNumber(*settings, "au_f", 0), 0.0, 4294967295.0));
    }
    if (type->shared->code == "Deity") {
      m_level.fog = type->fog;
      if (const TextPart* settings = part.Find("actor_variables")) {
        m_level.fog.Apply(*settings);
        m_level.gravity = Real(ReadNumber(*settings, "gravity", m_level.gravity));
        m_level.wind = {Real(ReadNumber(*settings, "windx", m_level.wind[0])), Real(ReadNumber(*settings, "windy", m_level.wind[1])),
                        Real(ReadNumber(*settings, "windz", m_level.wind[2]))};
      }
    }
    if ((object.light = type->light))
      if (const TextPart* settings = part.Find("actor_variables"))
        object.light->Apply(*settings);
    object.pathId = path.Id(); // CRegion::SetupPath: for a current, this is its way, and it stays where it is
    if (path.slides && (SameName(type->shared->code, "CameraPath") || !path.isHeightFree || type->shared->fallRadius > 0)) {
      object.slide = path.slide;
      object.slide.isWire = !path.isHeightFree;
      object.slide.pathId = path.id;
    }
    object.heldFor = path.heldFor;
    object.showsEffects = showing.ShowsEffects();
    object.hiddenFor = showing.hiddenFor;
    object.isRendered = showing.isRendered;
    object.isSolid = showing.isSolid;
    object.isUpdated = showing.isUpdated;
    object.crushes = showing.crushes;
    object.entersRegions = showing.entersRegions.value_or(type->shared->EntersRegions());
    object.bounces = showing.bounces, object.harms = showing.harms;
    object.spinsOnOwnAxes = showing.spinsOnOwnAxes;
    object.spin = showing.Spin();
    object.isOn = showing.isOn;
    object.opacity = showing.opacity;
    m_level.objects.push_back(std::move(object));
    if (depth == kMostLevels) {
      error = "the objects of this level contain each other";
      return false;
    }
    const std::vector<std::string> lists = type->lists;
    for (const std::string& list : lists)
      if (!AddList(list, &place, depth + 1, error))
        return false;
    return true;
  }

  LinkedLevel& m_level;
  const Level::ReadFile& m_read;
  std::map<std::string, Type> m_types;
  std::map<std::string, std::optional<std::vector<TextPart>>> m_lists;
};

// Creatures, tools and lights that events make are not supported yet: only what is in this table, and what Vexx can take.
// `makers`: how many objects of the level can make one
int CountSpares(const std::string& file, int makers) {
  struct Kind {
    const char* folder;
    int count;
  };
  static constexpr Kind kKinds[] = { // the first that fits
      {"\\shard_picked\\", 12},      // each is there for a second
      {"\\pickups\\health\\", 6},
      {"\\level3\\sumo\\", 2},      // the rocks of the Sumo: each flies for 3 seconds
      {"\\shadowwraith\\", 14},     // Yabu makes ten more when fewer than four are left
      {"\\shadowwraith2\\", 20},
      {"\\goobeast\\", 12},          // see Creatures::kMostExtra
      {"\\climbingobstacle\\", 4},  // boulders that fall down a climbing wall: one each 3 seconds, gone after one or two
      {"\\bigfireballs\\big1\\", 2},
      {"\\monsteryabubigfireball\\", 3}, // each flies for a moment
      {"\\mummyball\\", 1},
      {"\\mummycursor\\", 1},
      {"\\smfireball\\", 8},
      {"\\crosshair\\", 8},
      {"\\firedamage\\", 8},
      {"\\warpfireball\\", 1},      // carries him along a path; it has no model, only links and effects
      {"\\vexxfireball\\", 12},     // each flies for up to 4 seconds
      {"\\gauntletcharged\\", 2},   // the fire on both claws
      {"\\jinx\\powerups\\", 1},    // the rock that closes around him, and his wings
      {"\\heartcameraposition\\", 1}, // the camera that goes around Vexx when he takes a heart,
      {"\\devices\\dummyactor\\", 1}, // and what turns it
      {"\\cinema_actors\\", 1},   // the Vexx of the scene in the hub, who throws the power of the first heart
      {"\\pickups\\power\\", 8},    // one for each blow; each is there for a moment
      {"\\multiplayer_ring\\", 64}, // some lie there when the next 20 come, and blows shake more out of the players
      {"\\tracking_fireball\\", 4}, // balls of fire or ice that follow Vexx for up to 8 seconds
      {"\\deathicecube\\", 1},      // the ice around Vexx after such a ball
      {"\\ghost_ship\\cannon_ball\\", 24}, // 9 each 17 seconds, and they roll on until they hit something
      {"\\smashedasteroid\\", 24},  // 8 of each asteroid, for 7 seconds
      {"\\asteroid_smashing\\", 7},
      {"\\w4_boulder_lg_broken\\", 10}, // the pieces of a broken boulder: gone after one or two seconds
      {"\\w4_boulder_md_broken\\", 10},
      {"\\catacombs\\window_", 2},
      {LinkedLevel::kRubble, 36},   // half of each block that Vexx has broken in the Block Puzzle stays in the wall
      {"\\wall_block_pieces\\", 12}, // the other pieces: gone after half a second
      {LinkedLevel::kRottenTile, 64}, // one for each tile of the small game: each is there for 3 seconds
      {"\\screeneffects\\", 1},     // rain, snow and sand before the camera
  };
  for (const Kind& kind : kKinds)
    if (file.find(kind.folder) != std::string::npos)
      return kind.count;
  const auto isIn = [&](const char* folder) { return file.find(folder) != std::string::npos; };
  constexpr int kMost = 128; // the first level makes 100 shards at once
  return isIn("\\pickups\\") || isIn("\\shardheartget\\") || isIn("\\shards_newdefaults\\") ? std::clamp(makers, 1, kMost) : 0;
}

// What the event "SpawnActor" needs while the game runs
void AddSpares(LinkedLevel& level, Loader& loader) {
  using Files = std::set<std::string>;
  const auto look = [](const LinkSet& links, Files& files) {
    for (const Link& link : links.All())
      for (const LinkEvent& event : link.events)
        if (event.kind == EventKind::SpawnActor)
          files.insert(LinkedLevel::SpawnedFile(event));
  };
  std::map<const LinkedLevel::Type*, Files> byType;
  std::map<std::string, int> makers; // how many there are for each file
  Files added;
  std::map<std::string, int> generated;
  for (const LinkedLevel::Object& object : level.objects)
    if (object.generator)
      generated[object.generator->file] += object.generator->CountSpares();
  constexpr int kMostGenerated = 64;
  for (const auto& [file, count] : generated)
    if (count > 0 && added.insert(file).second)
      loader.AddSpares(file, std::min(count, kMostGenerated));
  const auto find = [&](std::size_t object) {
    const LinkedLevel::Type& type = *level.objects[object].type;
    const auto [found, isNew] = byType.try_emplace(&type);
    if (isNew) {
      look(type.links.links, found->second);
      for (const auto& timed : type.links.timed)
        look(timed.links, found->second);
      if (type.creature)
        found->second.insert(LinkedLevel::kHealth);
      if (SameName(type.code, "Bosses: NormalYabu1") || SameName(type.code, "Bosses: NormalYabu2"))
        for (const std::string_view file : {Creature::kWraithFile, Creature::kLegionFile})
          found->second.emplace(file);
      if (SameName(type.code, "Creature: GooBeast"))
        for (const std::string_view file : {Creature::kSmallGooFile, Creature::kGooFile})
          found->second.emplace(file);
      if (SameName(type.code, "Bosses: Mummy"))
        found->second.emplace(Creature::kBallFile);
      if (SameFileName(type.file, "data/actors/jinx/jinx.atr"))
        found->second.emplace(LinkedLevel::kClawFire);
      if (SameName(type.code, "Bosses: MonsterYabu"))
        found->second.emplace(Creature::kFireballFile);
      if (const std::string rings = LinkedLevel::RingFile(type); !rings.empty())
        found->second.insert(rings);
    }
    Files files = found->second;
    look(level.objects[object].links, files);
    return files;
  };
  for (std::size_t i = 0; i < level.objects.size(); ++i)
    for (const std::string& file : find(i))
      ++makers[file];
  for (std::size_t i = 0; i < level.objects.size(); ++i) // also those that are added meanwhile
    for (const std::string& file : find(i))
      if (const int count = CountSpares(file, makers[file]); count > 0 && added.insert(file).second)
        loader.AddSpares(file, count);
}

} // namespace

std::optional<LinkedLevel> LinkedLevel::Load(const std::string& name, const Level::ReadFile& read, std::string& error) {
  LinkedLevel level;
  Loader loader(level, read);
  const Loader::Type* type = loader.FindType(CleanFileName(name), error);
  if (!type)
    return std::nullopt;
  level.objects.emplace_back().type = type->shared;
  for (const std::string& list : type->lists)
    if (!loader.AddList(list, nullptr, 0, error))
      return std::nullopt;
  AddSpares(level, loader);
  loader.AddLaterTypes();
  return level;
}

std::vector<Level::Object> LinkedLevel::Spares() const {
  std::vector<Level::Object> spares;
  for (std::size_t i = 0; i < objects.size(); ++i) {
    const Type& type = *objects[i].type;
    if (!objects[i].isSpare || type.model.empty())
      continue;
    Level::Object& object = spares.emplace_back();
    object.model = type.model;
    object.place = kNoChange;
    object.number = i;
    if (type.isCharacter && !type.modes.empty()) {
      object.animation = type.modes[0].animation;
      object.animationSpeed = type.modes[0].speed;
      object.repeats = type.modes[0].repeats, object.backwards = type.modes[0].backwards;
      object.carried = type.modes[0].carried;
    }
  }
  return spares;
}

std::vector<Level::Solid> LinkedLevel::SolidSpares() const {
  std::vector<Level::Solid> solids;
  for (std::size_t i = 0; i < objects.size(); ++i)
    if (const Type& type = *objects[i].type; objects[i].isSpare && (type.file.find(kRubble) != std::string::npos || type.file.find(kRottenTile) != std::string::npos))
      solids.push_back({type.model, kNoChange, objects[i].Friction(), 0, i});
  return solids;
}

std::string LinkedLevel::RingFile(const Type& type) {
  const TextPart* file = type.referee ? type.referee->Find("pkup") : nullptr;
  return file ? FileName(file->text) : std::string();
}

bool LinkedLevel::Type::EntersRegions() const { return density > 0 || SameName(code, "Bosses: Mummy") || SameName(code, "Bosses: MummyBall"); }
bool LinkedLevel::IsFire(const Type& type) { return SameName(type.code, kFireball) || type.file == Creature::kFireballFile; }

std::string LinkedLevel::SpawnedFile(const LinkEvent& event) {
  const std::string name = FileName(event.parameters.Text("actor"));
  return name.starts_with("actors\\") ? "data\\" + name : name;
}

std::shared_ptr<const LinkedLevel::Type> LinkedLevel::NextTypeOf(const LinkEvent& event) const {
  const auto found = event.kind == EventKind::RespawnGame ? laterTypes.find(FileName(event.parameters.Text("r"))) : laterTypes.end();
  return found == laterTypes.end() ? nullptr : found->second;
}

std::size_t LinkedLevel::FindById(std::uint32_t id) const {
  // Of several with the same number, the original keeps the last.
  for (std::size_t i = id == 0 ? 0 : objects.size(); i > 0; --i)
    if (objects[i - 1].id == id)
      return i - 1;
  return kNone;
}

const LevelPath* LinkedLevel::FindPath(std::uint32_t id) const {
  const auto found = std::find_if(paths.begin(), paths.end(), [&](const LevelPath& path) { return id != 0 && path.Id() == id; });
  return found == paths.end() ? nullptr : &*found;
}

const LevelPath* LinkedLevel::FindPath(std::string_view name) const {
  const auto found = std::find_if(paths.begin(), paths.end(), [&](const LevelPath& path) { return SameName(path.Name(), name); });
  return found == paths.end() ? nullptr : &*found;
}

const LevelPath* LinkedLevel::RouteOf(std::size_t object) const {
  const LevelPath* const path = objects[object].type->creature ? FindPath(objects[object].pathId) : nullptr;
  return path && path->IsAbsolute() ? path : nullptr;
}

std::vector<std::size_t> LinkedLevel::FindTargets(LinkTarget target, std::uint32_t id, const std::string& name, std::size_t self) const {
  std::vector<std::size_t> found;
  if (target == LinkTarget::Object || target == LinkTarget::FingerChain) { // nothing has a finger yet
    if (id == 0 || (self < objects.size() && objects[self].id == id))
      found.push_back(self);
    else if (const std::size_t index = FindById(id); index != kNone)
      found.push_back(index);
  } else if (target == LinkTarget::Named && !name.empty()) {
    for (std::size_t i = 0; i < objects.size(); ++i)
      if (SameName(objects[i].name, name))
        found.push_back(i);
  }
  return found;
}

std::vector<EffectStart> MakeEffects(const LinkedLevel& level, std::size_t self, const LinkEvent& event) {
  std::vector<EffectStart> starts;
  const LinkParameters& parameters = event.parameters;
  if (event.kind != EventKind::SpawnParticle || parameters.Text("name").empty())
    return starts;

  EffectStart start;
  start.file = FileName(parameters.Text("name"));
  start.source = self;
  start.targetKind = event.target;
  start.delay = event.delay;
  start.delayRange = event.delayRange;
  start.repeats = event.repeats;
  start.chance = event.chance;
  start.hotPoint = event.hotPoint;
  start.follows = parameters.Integer("followactor") != 0;
  start.isRelative = parameters.Integer("offsetrelative") != 0;
  start.usesOffset = parameters.Integer("useoffset") != 0;
  start.offset = {Real(parameters.Number("offsetx")), Real(parameters.Number("offsety")), Real(parameters.Number("offsetz"))};
  start.degrees = {Real(parameters.Number("offsetpitch")), Real(parameters.Number("offsetyaw")), Real(parameters.Number("offsetroll"))};
  start.atEnd = static_cast<EffectStart::AtEnd>(std::clamp(parameters.Integer("ar"), 0, 3));
  start.atContact = (parameters.Bits("f") & 1) != 0;
  start.endsWithMode = (parameters.Bits("f") & 2) != 0;
  start.isAtSource = parameters.Integer("mimmicsource") != 0;
  start.takesSpeed = parameters.Integer("addsourcevelocity") != 0;

  std::vector<std::size_t> targets = level.FindTargets(event.target, event.id, event.targetName, self);
  if (targets.empty()) {
    if (event.target == LinkTarget::Object || event.target == LinkTarget::FingerChain || event.target == LinkTarget::Named)
      return starts; // the object does not exist: then nothing happens
    targets.push_back(LinkedLevel::kNone);
  }
  for (const std::size_t target : targets) {
    start.target = target;
    start.hotPoint = event.hotPoint;
    if (start.hotPoint == -1 && target != LinkedLevel::kNone) {
      const std::string& name = parameters.Text("hpname");
      const auto& points = level.objects[target].type->hotPoints;
      const auto point = std::find_if(points.begin(), points.end(), [&](const auto& other) { return SameName(other.name, name); });
      if (!name.empty() && point != points.end())
        start.hotPoint = static_cast<int>(point - points.begin());
    }
    starts.push_back(start);
  }
  return starts;
}

std::vector<EffectStart> SetupEffects(const LinkedLevel& level) {
  std::vector<EffectStart> starts;
  for (std::size_t self = 0; self < level.objects.size(); ++self) {
    const LinkedLevel::Object& object = level.objects[self];
    for (const LinkSet* links : {&object.links, &object.type->links.links}) { // in the order of HandleCause
      const auto [begin, end] = links->Range(CauseKind::Setup);
      for (std::size_t i = begin; i < end; ++i) {
        const Link& link = links->All()[i];
        for (const LinkEvent& event : link.events) {
          for (EffectStart& start : MakeEffects(level, self, event)) {
            start.conditions = link.conditions;
            start.rule = link.cause.rule;
            starts.push_back(std::move(start));
          }
        }
      }
    }
  }
  return starts;
}

} // namespace vexxed
