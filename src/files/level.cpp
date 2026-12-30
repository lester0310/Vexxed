#include "level.hpp"

#include "compiled_text.hpp"
#include "tree_archive.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <string_view>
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

// The settings that decide whether an object is drawn and whether it is solid. Those of the object come after
// those of its type.
struct Settings {
  bool isRendered = true;
  bool isHidden = false;
  double opacity = 1;
  std::uint32_t kinds = 0, collides = 0, touches = 0, ignores = 0;
  bool hasCollision = true;
  std::uint32_t types = 0;
  float friction = 0; // an object has none unless its settings say so
  bool isPicture = false; // of a "Portal": it shows its own model, with a picture of another place in it
  Vector turnSeconds{};
  Level::Object::Water water;
  Level::Backdrop::Orbit orbit;

  void Apply(const TextPart& settings) {
    constexpr std::uint32_t kIsRendered = 64, kHasCollision = 128;
    const auto bits = [](const TextPart& part) { return static_cast<std::uint32_t>(static_cast<std::int64_t>(part.Number())); };
    const std::pair<std::string_view, float*> numbers[] = {
        {"spinx", &turnSeconds[0]}, {"spiny", &turnSeconds[1]}, {"spinz", &turnSeconds[2]}, {"suno", &orbit.period}, {"sunt", &orbit.phase},
        {"sunx", &orbit.radiusX}, {"sunz", &orbit.radiusZ}, {"supi", &orbit.tilt[0]}, {"suya", &orbit.tilt[1]}, {"suro", &orbit.tilt[2]},
        {"tesselation", &water.tesselation}, {"viscosity", &water.viscosity}, {"perturbation", &water.height}};
    for (const TextPart& part : settings.parts) {
      for (const auto& [name, number] : numbers) {
        if (part.name == name)
          *number = std::isfinite(part.Number()) ? static_cast<float>(part.Number()) : 0;
      }
      if (part.name == "type")
        kinds = bits(part);
      else if (part.name == "collides")
        collides = bits(part);
      else if (part.name == "touches")
        touches = bits(part);
      else if (part.name == "ignores")
        ignores = bits(part);
      else if (part.name == "a_mt")
        types = bits(part);
      else if (part.name == "snapshot")
        isPicture = part.Number() != 0;
      else if (part.name == "friction")
        friction = std::isfinite(part.Number()) ? static_cast<float>(part.Number()) : 0;
      else if (part.name == "isworld" && part.Number() != 0) {
        kinds = 2;
        collides |= 1;
      }
      if (part.name == "a_son" && (bits(part) & kHasCollision))
        hasCollision = true;
      else if (part.name == "a_soff" && (bits(part) & kHasCollision))
        hasCollision = false;
      if (part.name == "a_son" && (bits(part) & kIsRendered))
        isRendered = true;
      else if (part.name == "a_soff" && (bits(part) & kIsRendered))
        isRendered = false;
      else if (part.name == "invisible")
        isRendered = part.Number() == 0;
      else if (part.name == "hide")
        isHidden = part.Number() != 0; // seconds, or less than 0 for ever
      else if (part.name == "a_alp")
        opacity = part.Number();
    }
  }
  bool IsVisible() const { return isRendered && !isHidden && opacity > 0; }
  // Objects of the kind 2 belong to the world. They have the friction of the level: that is 1 in all of the game's levels.
  float Friction() const { return (kinds & 2) != 0 ? 1 : friction; }
  // Vexx's own settings, from data\actors\jinx\jinx.atr
  static constexpr std::uint32_t kVexx = 9, kVexxCollides = 3, kVexxTouches = 67072;
  // Whether it stops him while it is there and its collision is on
  bool CanStopVexx() const {
    return (collides | touches) != 0 && (kinds & kVexxCollides) != 0 && (kinds & kVexxTouches) == 0 && ((touches | ignores) & kVexx) == 0;
  }
  bool CanTouchVexx() const { return (ignores & kVexx) == 0 && ((touches & kVexx) != 0 || (kinds & kVexxTouches) != 0); }
  bool IsSolid() const { return hasCollision && !isHidden; }
};

// Kinds of objects (ACTOR_CODE) that switch off their own drawing when they start. Their models, such as yellow boxes, are for the
// level editor. From the classes of the original: CCameraBehavior, CPlayerProximityMonitor, CDeity, CSpringManager, CTextIterator.
bool IsHelper(std::string_view kind) {
  constexpr std::string_view kKinds[] = {"CameraAttractor", "CameraCircle", "CameraPath", "CameraVector", "ProximityMonitor",
                                         "LineMonitor", "Deity", "Spring Manager", "Text Iterator"};
  return std::find(std::begin(kKinds), std::end(kKinds), kind) != std::end(kKinds);
}

std::optional<Level::Backdrop::Kind> FindBackdrop(std::string_view kind) {
  using Kind = Level::Backdrop::Kind;
  return kind == "StarField" ? std::optional(Kind::AtCamera) : kind == "SkyColorSphere" ? std::optional(Kind::ColorSphere) :
         kind == "Sun" ? std::optional(Kind::Sun) : kind == "Clouds" ? std::optional(Kind::WithOffset) : std::nullopt;
}

struct Type {
  std::string model;
  std::shared_ptr<const std::vector<CollisionMesh::Shape>> shapes;
  bool hasSurface = true;
  std::vector<std::string> lists;
  Settings settings;
  std::string animation;
  float animationSpeed = 1;
  bool repeats = true;
  bool backwards = false;
  std::uint32_t carried = 4;
  ExpressionNames expressions;
  std::optional<BlinkNames> blink;
  Vector scale{1, 1, 1};
  float ground = 0; // height of the ground below the position of a character, less than 0
  std::optional<float> lowest; // see Level::lowest
  Level::Extras extras;
  bool isVexx = false;
  std::optional<Level::Backdrop::Kind> backdrop; // it is a part of the sky
  bool isHelper = false; // has a model for the level editor, but the game never draws it
  bool isPortal = false; // its model is only the surface of the opening. The game never draws it either (CPortal::Update), except for a picture
    bool isWater = false; // see game/water_surface.hpp
};

// CActorTypeInfo::ParseCollisionParts, CPartInfo::New, and AddComplexCollisionGeometry in Actor.cpp: the triangles of the model count only
// without such shapes, or if one of them stands for the model. Cylinders exist too, but no solid object has one.
void ReadShapes(const TextPart& parts, Type& type) {
  constexpr int kOnlyFelt = 2, kIsModel = 4;
  std::vector<CollisionMesh::Shape> shapes;
  bool hasModel = false;
  for (const TextPart& part : parts.parts) {
    const TextPart *const kind = part.Find("type"), *const more = part.Find("prps");
    if (part.name != "coll" || !kind || kind->text.size() != 1)
      continue;
    const auto number = [&](const char* name, double other) {
      const TextPart* const own = part.Find(name) || !more ? part.Find(name) : more->Find(name);
      return own ? static_cast<int>(std::clamp(own->Number(), -1.0, 65535.0)) : static_cast<int>(other);
    };
    const int flags = number("flag", 0);
    if ((flags & kIsModel) != 0) {
      hasModel = true;
      continue;
    }
    CollisionMesh::Shape shape;
    const char letter = kind->text[0];
    if (letter != 'S' && letter != 's' && letter != 'B' && letter != 'b')
      continue;
    shape.kind = letter == 'S' || letter == 's' ? CollisionMesh::Shape::Kind::Ball : CollisionMesh::Shape::Kind::Box;
    const auto read = [&](const char* name, Vector& out) {
      if (const TextPart* const own = part.Find(name); own && own->numbers.size() == 3)
        for (std::size_t i = 0; i < 3; ++i)
          out[i] = std::isfinite(own->numbers[i]) ? static_cast<float>(own->numbers[i]) : 0;
    };
    read("pos", shape.middle);
    read("size", shape.half);
    for (std::size_t i = 3; i-- > 0;) // backwards, because all of a ball come from the first
      shape.half[i] = shape.half[shape.kind == CollisionMesh::Shape::Kind::Ball ? 0 : i] / 2;
    shape.bone = number("bone", -1);
    shape.isSolid = (flags & kOnlyFelt) == 0;
    shapes.push_back(shape);
  }
  if (shapes.empty())
    return;
  type.hasSurface = hasModel;
  type.shapes = std::make_shared<const std::vector<CollisionMesh::Shape>>(std::move(shapes));
}

// Chooses the animation that a character shows at first. In the game this is up to the code of each kind of
// character: nearly all begin with "idle", the flying ones with "patrol". The others show their first one.
void ChooseAnimation(const TextPart& actor, const TextPart& modes, Type& type) {
  const TextPart* best = nullptr;
  int bestRank = 0;
  for (const TextPart& mode : modes.parts) {
    const TextPart* animation = mode.Find("anim");
    const TextPart* file = animation ? animation->Find("anim_file") : nullptr;
    if (!file || file->text.empty())
      continue;
    const std::string name = CleanFileName(mode.text); // small letters
    const int rank = name == "idle" ? 3 : name == "patrol" ? 2 : 1;
    if (rank > bestRank) {
      best = animation;
      bestRank = rank;
      const TextPart* properties = mode.Find("prop");
      const TextPart* carried = properties ? properties->Find("mf") : nullptr;
      type.carried = carried ? static_cast<std::uint32_t>(std::clamp(carried->Number(), 0.0, 255.0)) : 4;
    }
  }
  if (!best)
    return;
  type.animation = FileName(best->Find("anim_file")->text);
  const TextPart* speed = best->Find("scal");
  const TextPart* play = best->Find("play");
  type.animationSpeed = speed ? static_cast<float>(speed->Number(1)) : 1;
  if (!std::isfinite(type.animationSpeed) || type.animationSpeed < 0)
    type.animationSpeed = 1;
  type.repeats = !play || play->Number() == 0;
  type.backwards = play && static_cast<int>(play->Number()) == 3;
  type.expressions = ExpressionNames::Read(actor, *best);
}

struct Origin {
  Vector position{}, degrees{}, scale{1, 1, 1};
};

class Loader {
public:
  Loader(Level& level, const Level::ReadFile& read, std::string entrance) : m_level(level), m_read(read), m_entranceName(std::move(entrance)) {}

  // Returns null if the type cannot be read.
  const Type* FindType(const std::string& name, std::string& error) {
    const auto [found, isNew] = m_types.try_emplace(name);
    if (isNew)
      found->second = ReadType(name, error);
    return found->second ? &*found->second : nullptr;
  }

  bool AddList(const std::string& name, const Origin* origin, int depth, std::string& error) {
    const auto parts = ReadParts(name, error);
    if (!parts)
      return false;
    for (const TextPart& part : *parts) {
      if ((part.name == "actor" || part.name == "fragment") && !AddObject(part, origin, depth, error))
        return false;
    }
    return true;
  }

  // Where he arrives, or else where he stands in the level's list
  const std::optional<Level::Start>& Vexx() const { return m_entrance ? m_entrance : m_vexx; }

private:
  const std::vector<TextPart>* ReadParts(const std::string& name, std::string& error) {
    auto& parts = m_files[name];
    if (!parts) {
      const auto data = m_read(name, error);
      if (data)
        parts = ParseCompiledText(*data, error);
    }
    return parts ? &*parts : nullptr;
  }

  std::optional<Type> ReadType(const std::string& name, std::string& error) {
    const auto parts = ReadParts(name, error);
    if (!parts)
      return std::nullopt;
    Type type;
    for (const TextPart& part : *parts) {
      if (part.name != "actor")
        continue;
      for (const TextPart& property : part.parts) {
        if (property.name == "actor_mesh" && !property.text.empty())
          type.model = FileName(property.text);
        else if (property.name == "grnd_y") {
          const float ground = static_cast<float>(property.Number());
          type.ground = std::isfinite(ground) ? ground : 0;
        } else if (property.name == "actor_code") {
          type.backdrop = FindBackdrop(property.text);
          type.isVexx = property.text == "Player";
          type.isHelper = IsHelper(property.text);
          type.isPortal = property.text == "Portal";
          type.isWater = property.text == "Water";
        } else if (property.name == "modes")
          ChooseAnimation(part, property, type);
        else if (property.name == "cols")
          ReadShapes(property, type);
        else if (property.name == "scale" && !property.numbers.empty()) {
          for (std::size_t i = 0; i < 3; ++i) {
            const double size = property.numbers[property.numbers.size() == 3 ? i : 0];
            type.scale[i] = std::isfinite(size) ? static_cast<float>(size) : 1;
          }
        }
        if (property.name == "actorinstances" && !property.text.empty())
          type.lists.push_back(FileName(property.text));
        else if (property.name == "actor_variables") {
          type.settings.Apply(property);
          if (const TextPart* const lowest = property.Find("vexxed_lowest"); lowest && std::isfinite(lowest->Number()))
            type.lowest = static_cast<float>(lowest->Number());
          for (const auto& [setting, value, most] : {std::tuple("vexxed_hour", &type.extras.hour, 24.0), std::tuple("vexxed_day", &type.extras.daySeconds, 1e6)})
            if (const TextPart* const part = property.Find(setting); part && part->Number() >= 0 && part->Number() <= most)
              *value = static_cast<float>(part->Number());
          if (const TextPart* const music = property.Find("vexxed_music"))
            type.extras.music = CleanFileName(music->text);
        }
      }
      type.blink = BlinkNames::Read(part);
      return type;
    }
    error = "this file does not describe an object: " + name;
    return std::nullopt;
  }

  // The objects are counted like those of LinkedLevel, where the first one is the level itself.
  bool AddObject(const TextPart& part, const Origin* origin, int depth, std::string& error) {
    Origin place;
    const auto read = [&](const char* name, Vector& out) {
      const TextPart* property = part.Find(name);
      if (!property)
        return true;
      if (property->numbers.size() != 3)
        return false;
      for (std::size_t i = 0; i < 3; ++i) {
        out[i] = static_cast<float>(property->numbers[i]);
        if (!std::isfinite(out[i]))
          return false;
      }
      return true;
    };
    if (!read("pos", place.position) || !read("rot", place.degrees) || !read("scale", place.scale)) {
      error = "an object has no valid place";
      return false;
    }
    if (origin) {
      place.position = Transform(PlaceObject(origin->position, origin->degrees, origin->scale), place.position);
      for (std::size_t i = 0; i < 3; ++i) {
        place.degrees[i] += origin->degrees[i];
        place.scale[i] *= origin->scale[i];
      }
    }
    const TextPart* ownName = part.Find("name");
    if (!m_entrance && !m_entranceName.empty() && ownName && ownName->text == m_entranceName)
      m_entrance = Level::Start{place.position, place.degrees[1]};
    const std::string typeName = FileName(part.text);
    if (typeName.ends_with("\\jinxstartpoint.atr") && !m_level.start)
      m_level.start = Level::Start{place.position, place.degrees[1]};

    std::string typeError;
    const Type* type = FindType(typeName, typeError);
    if (!type) {
      ++m_level.unknown; // the disc lacks a few that the developers no longer used
      return true;
    }
    const std::size_t number = ++m_count;
    if (type->isVexx && !m_vexx)
      m_vexx = Level::Start{place.position, place.degrees[1]};
    Settings settings = type->settings;
    if (const TextPart* own = part.Find("actor_variables"))
      settings.Apply(*own);
    if (!type->model.empty()) {
      Matrix matrix = PlaceObject(place.position, place.degrees,
                                        {place.scale[0] * type->scale[0], place.scale[1] * type->scale[1],
                                         place.scale[2] * type->scale[2]});
      if (!type->isVexx && (settings.CanStopVexx() || settings.CanTouchVexx())) {
        const bool isGhost = !settings.CanStopVexx();
        (settings.IsSolid() && !isGhost ? m_level.solids : m_level.laterSolids)
            .push_back({type->model, matrix, settings.Friction(), settings.types, number, isGhost});
        constexpr std::uint32_t kCreature = 32 | 64; // these have shapes of their own, see creature_settings.cpp
        if (type->shapes && (settings.kinds & kCreature) == 0) {
          auto& solid = (settings.IsSolid() && !isGhost ? m_level.solids : m_level.laterSolids).back();
          solid.shapes = type->shapes;
          solid.hasSurface = type->hasSurface;
        }
      }
      // The position of a character is in the middle of its body, but its model stands on height 0.
      if (type->model.ends_with(".atf"))
        matrix = Multiply(matrix, {{{1, 0, 0, 0}, {0, 1, 0, type->ground}, {0, 0, 1, 0}}});
      if (settings.IsVisible() && type->backdrop) {
        constexpr float kColorSphere = 195; // its size, whatever the files say
        if (type->backdrop == Level::Backdrop::Kind::ColorSphere)
          matrix = PlaceObject({}, place.degrees, {kColorSphere, kColorSphere, kColorSphere});
        m_level.backdrops.push_back({*type->backdrop, type->model, matrix, settings.turnSeconds, settings.orbit, number});
      } else {
        const bool isNeverDrawn = type->isHelper || (type->isPortal && !settings.isPicture);
        m_level.hidden += settings.IsVisible() && !isNeverDrawn ? 0 : 1;
        if (!isNeverDrawn && !type->backdrop)
          (settings.IsVisible() ? m_level.objects : m_level.laterObjects)
              .push_back({type->model, matrix, type->animation, type->animationSpeed, type->repeats, type->isVexx, type->expressions,
                          type->blink, number, type->carried,
                          type->isWater ? std::optional(settings.water) : std::nullopt, type->backwards});
      }
    }
    if (depth == kMostLevels) {
      error = "the objects of this level contain each other";
      return false;
    }
    for (const std::string& list : type->lists) {
      if (!AddList(list, &place, depth + 1, error))
        return false;
    }
    return true;
  }

  Level& m_level;
  const Level::ReadFile& m_read;
  std::optional<Level::Start> m_vexx, m_entrance;
  std::string m_entranceName;
  std::size_t m_count = 0;
  std::map<std::string, std::optional<Type>> m_types;
  std::map<std::string, std::optional<std::vector<TextPart>>> m_files;
};

} // namespace

Matrix PlaceObject(const Vector& position, const Vector& degrees, const Vector& scale) {
  constexpr float kRadians = 3.14159265f / 180;
  const float sx = std::sin(degrees[0] * kRadians), cx = std::cos(degrees[0] * kRadians);
  const float sy = std::sin(degrees[1] * kRadians), cy = std::cos(degrees[1] * kRadians);
  const float sz = std::sin(degrees[2] * kRadians), cz = std::cos(degrees[2] * kRadians);
  Matrix m = {{{cy * cz + sy * sx * sz, sy * sx * cz - cy * sz, sy * cx, position[0]},
               {cx * sz, cx * cz, -sx, position[1]},
               {cy * sx * sz - sy * cz, sy * sz + cy * sx * cz, cy * cx, position[2]}}};
  for (auto& row : m) {
    for (std::size_t i = 0; i < 3; ++i)
      row[i] *= scale[i];
  }
  return m;
}

// CSchizoRotation::BuildAngles
Vector DegreesOf(const Matrix& turn) {
  constexpr float kDegrees = 180 / 3.14159265f, kAlmost = 0.0001f;
  const float x = std::asin(std::clamp(-turn[1][2], -1.0f, 1.0f));
  if (std::cos(x) > kAlmost)
    return {x * kDegrees, std::atan2(turn[0][2], turn[2][2]) * kDegrees, std::atan2(turn[1][0], turn[1][1]) * kDegrees};
  return {x * kDegrees, 0, std::atan2(-turn[0][1], turn[0][0]) * kDegrees}; // straight up or down
}

std::optional<Level> Level::Load(const std::string& name, const ReadFile& read, std::string& error, const std::string& entrance) {
  Level level;
  Loader loader(level, read, entrance);
  const Type* type = loader.FindType(CleanFileName(name), error);
  if (!type)
    return std::nullopt;
  level.lowest = type->lowest;
  level.extras = type->extras;
  if (!type->model.empty()) {
    level.objects.push_back({type->model, kNoChange, {}, 1, true, false, {}, {}});
    level.solids.push_back({type->model, kNoChange, 1});
  }
  for (const std::string& list : type->lists) {
    if (!loader.AddList(list, nullptr, 0, error))
      return std::nullopt;
  }
  if (loader.Vexx())
    level.start = loader.Vexx();
  std::stable_sort(level.backdrops.begin(), level.backdrops.end(), [](const auto& a, const auto& b) { return a.kind < b.kind; });
  return level;
}

} // namespace vexxed
