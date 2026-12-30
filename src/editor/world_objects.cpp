#include "world_objects.hpp"

#include "handles.hpp"
#include "kinds.hpp"

#include "files/custom_worlds.hpp"
#include "files/links.hpp" // SameName
#include "files/tree_archive.hpp"
#include "files/vector.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;

constexpr char kGameValues[] = "$\\Data\\History\\Game.hst", kHeartValues[] = "$\\Data\\History\\Hearts.hst", kWorldValues[] = "$\\Data\\History\\World1.hst";
constexpr int kJarsItem = 8, kMusicItem = 109; // of game.hst
constexpr int kJarHeart = 9;                   // of hearts.hst, in the saved game of the world
constexpr int kEntered = 1024, kUsual = 512;   // moments of the cause "Level.", see files/level_music.cpp

void SetParts(TextNode& group, std::vector<TextNode> parts) { group = TextNode::Group(group.name, std::move(parts), group.depth); }

// Sets a part of the settings of an object, and adds it if there is none.
void SetSetting(TextNode& object, TextNode part) {
  TextNode* settings = object.Find("actor_variables");
  if (!settings) {
    object.parts.push_back(TextNode::Group("ACTOR_VARIABLES", {}, static_cast<std::uint8_t>(object.depth + 1)));
    settings = &object.parts.back();
  }
  part.depth = static_cast<std::uint8_t>(settings->depth + 1);
  if (TextNode* const old = settings->Find(part.name)) {
    *old = std::move(part);
    return;
  }
  auto parts = std::move(settings->parts);
  parts.push_back(std::move(part));
  SetParts(*settings, std::move(parts));
}

double Setting(const TextNode& object, const char* name, double other) {
  const TextNode* const settings = object.Find("actor_variables");
  const TextNode* const part = settings ? settings->Find(name) : nullptr;
  return part ? part->Number(other) : other;
}

TextNode Named(const char* name, const char* text, std::vector<TextNode> parts, std::uint8_t depth) {
  TextNode out = TextNode::Group(name, std::move(parts), depth);
  out.head = static_cast<std::uint8_t>((out.head & ~0x1F) | TextNode::kNamedGroup);
  out.text = text;
  return out;
}

// The parts that all causes and all events have
std::vector<TextNode> CauseParts() {
  return {TextNode::Words("CM", "", 3), TextNode::Whole("CR", 0, 3), TextNode::Floats("CP", {0}, 3), TextNode::Floats("CC", {0}, 3)};
}
std::vector<TextNode> EventParts(long long target, float delay = 0) {
  return {TextNode::Whole("TARGETID", target, 4), TextNode::Whole("EF", 0, 4), TextNode::Floats("ED", {delay}, 4), TextNode::Whole("EX", 0, 4),
          TextNode::Floats("EP", {0}, 4), TextNode::Floats("ER", {0}, 4), TextNode::Floats("EL", {0}, 4), TextNode::Whole("EE", 0, 4),
          TextNode::Whole("ES", 0, 4), TextNode::Words("EA", "", 4)};
}
TextNode Link(const char* cause, std::vector<TextNode> more, std::vector<TextNode> events) {
  auto parts = CauseParts();
  std::move(more.begin(), more.end(), std::back_inserter(parts));
  return TextNode::Group("LINK", {Named("CAUSE", cause, std::move(parts), 2), TextNode::Group("EVENTS", std::move(events), 2)}, 1);
}

const TextNode* CauseOf(const TextNode& link, const char* kind) {
  const TextNode* const cause = SameName(link.name, "link") ? link.Find("cause") : nullptr;
  return cause && SameName(cause->text, kind) ? cause : nullptr;
}

double NumberOf(const TextNode& node, const char* name) {
  const TextNode* const part = node.Find(name);
  return part ? part->Number() : 0;
}

bool IsItem(const TextNode& node, int item) {
  const TextNode* const file = node.Find("hstf");
  return file && CleanFileName(file->Text()).ends_with("\\game.hst") && NumberOf(node, "itm") == item;
}

bool IsSky(const TextNode& node) {
  const std::string type = IsObject(node) ? TypeOf(node) : "";
  return type.starts_with("data\\actors\\atmosphere_sky\\") || type.starts_with("data\\actors\\lights\\");
}

// Whether this link shows the heart of the jars, and which object that is
std::optional<long long> ShownByJars(const TextNode& link) {
  const TextNode *const cause = CauseOf(link, "History"), *const events = link.Find("events");
  if (!cause || !events || !IsItem(*cause, kJarsItem))
    return std::nullopt;
  for (const TextNode& event : events->parts)
    if (SameName(event.text, "Unhide"))
      return static_cast<long long>(NumberOf(event, "targetid"));
  return std::nullopt;
}

bool IsMusicLink(const TextNode& link) {
  const TextNode *const cause = CauseOf(link, "Level."), *const events = link.Find("events");
  const TextNode* const comment = link.Find("comment");
  return cause && events && comment && comment->Text() == "Music";
}

// The music of a level of the game: either the number of its place, or the sounds that it starts at its beginning
std::vector<TextNode> MusicEvents(const LevelDocument& from, long long target, bool& startsWithLevel) {
  std::vector<TextNode> sounds;
  startsWithLevel = false;
  for (const Entry& entry : from.All()) {
    for (const TextNode& link : entry.node->parts) {
      const TextNode *const cause = CauseOf(link, "Level."), *const events = link.Find("events");
      if (!cause || !events || !IsObject(*entry.node))
        continue;
      const int moments = static_cast<int>(NumberOf(*cause, "an"));
      for (const TextNode& event : events->parts) {
        if (SameName(event.text, "Hist") && IsItem(event, kMusicItem) && (moments & 2 * kEntered) == 0 && NumberOf(event, "val") > 0) {
          auto parts = EventParts(target);
          for (TextNode& part : std::vector<TextNode>{TextNode::Words("HSTF", kGameValues, 4), TextNode::Whole("ITM", kMusicItem, 4),
                                                      TextNode::Floats("VAL", {NumberOf(event, "val")}, 4), TextNode::Whole("FNC", 0, 4), TextNode::Whole("F", 0, 4)})
            parts.push_back(std::move(part));
          return {Named("EVENT", "Hist", std::move(parts), 3)};
        }
        const TextNode* const file = event.Find("soundfile");
        if ((moments & kEntered) == 0 || !SameName(event.text, "Play sound") || NumberOf(event, "a") != 1 || !file || !file->Text().starts_with("S="))
          continue;
        TextNode copy = event;
        if (TextNode* const goal = copy.Find("targetid"))
          goal->SetNumbers({static_cast<double>(target)});
        sounds.push_back(std::move(copy));
      }
    }
  }
  startsWithLevel = true;
  return sounds;
}

void ChangeLinks(LevelDocument& document, Key deity, const std::function<bool(const TextNode&)>& isOld, std::optional<TextNode> link,
                 const std::string& label, unsigned gesture) {
  document.Change({deity}, [&](TextNode& node) {
    std::erase_if(node.parts, isOld);
    if (link)
      node.parts.push_back(*link);
  }, label, gesture);
}

} // namespace

std::optional<Key> FindType(const LevelDocument& document, const char* type) {
  for (const Entry& entry : document.All())
    if (IsObject(*entry.node) && TypeOf(*entry.node) == type)
      return entry.key;
  return std::nullopt;
}

std::size_t CountType(const LevelDocument& document, const char* type) {
  return static_cast<std::size_t>(std::count_if(document.All().begin(), document.All().end(), [&](const Entry& entry) {
    return IsObject(*entry.node) && TypeOf(*entry.node) == type;
  }));
}

TextNode NewWorldObject(const std::string& type, const std::string& name, const Vector& position) {
  TextNode out = NewObject(type, name, position);
  const auto set = [&](TextNode part) { SetSetting(out, std::move(part)); };
  if (type == kJar || type == kShard) {
    set(TextNode::Words("A_HIF", type == kJar ? kGameValues : kWorldValues, 2));
    set(TextNode::Whole("A_HII", type == kJar ? kJarsItem : 2, 2));
  }
  if (type == kShard) {
    for (const auto& [setting, value] : {std::pair("A_NDD", 40.0), std::pair("A_MDD", 50.0), std::pair("A_SHS", 0.0), std::pair("AU_D", 50.0), std::pair("AU_F", 1.0),
                                         std::pair("MASS", 0.0)})
      set(TextNode::Floats(setting, {value}, 2));
  }
  if (type == kHeart) {
    set(TextNode::Words("A_HIF", kHeartValues, 2));
    for (const char* const none : {"A_NDD", "A_SHL", "A_SHW", "A_SHH", "A_SHS", "INTE"})
      set(TextNode::Floats(none, {0}, 2));
  }
  return out;
}

Key NeedDeity(LevelDocument& document, unsigned gesture) {
  if (const auto known = FindType(document, kDeity))
    return *known;
  TextNode deity = NewObject(kDeity, "Deity", {});
  SetSetting(deity, TextNode::Whole("TYPE", 1, 2));
  SetSetting(deity, TextNode::Whole("COLLIDES", 3, 2));
  SetSetting(deity, TextNode::Whole("TOUCHES", 1024, 2));
  SetSetting(deity, TextNode::Floats("AU_D", {-1}, 2));
  return document.Add(std::move(deity), "World settings", gesture);
}

Fog FogOf(const LevelDocument& document) {
  Fog out;
  const auto deity = FindType(document, kDeity);
  if (!deity)
    return out;
  const NodePtr node = document.Find(*deity);
  out.isOn = (static_cast<int>(Setting(*node, "f_f", 0)) & 1) != 0;
  out.begin = static_cast<float>(Setting(*node, "f_bd", out.begin));
  out.end = static_cast<float>(Setting(*node, "f_ed", out.end));
  out.strength = static_cast<float>(Setting(*node, "f_t", 1));
  if (const double color = Setting(*node, "f_c", -1); color >= 0 && color < 16777216)
    for (std::size_t i = 0; i < 3; ++i)
      out.color[i] = static_cast<float>(static_cast<std::uint32_t>(color) >> (8 * i) & 0xFF) / 255;
  return out;
}

void SetFog(LevelDocument& document, const Fog& fog, unsigned gesture) {
  const Key deity = NeedDeity(document, gesture);
  std::uint32_t color = 0;
  for (std::size_t i = 0; i < 3; ++i)
    color |= static_cast<std::uint32_t>(std::lround(std::clamp(fog.color[i], 0.0f, 1.0f) * 255)) << (8 * i);
  document.Change({deity}, [&](TextNode& node) {
    SetSetting(node, TextNode::Whole("F_F", fog.isOn, 2));
    SetSetting(node, TextNode::Floats("F_BD", {fog.begin}, 2));
    SetSetting(node, TextNode::Floats("F_ED", {fog.end}, 2));
    SetSetting(node, TextNode::Floats("F_T", {fog.strength}, 2));
    SetSetting(node, TextNode::Floats("F_C", {static_cast<double>(color)}, 2)); // up to 2^24 it is exact
  }, "Fog", gesture);
}

void CopySky(LevelDocument& document, const LevelDocument& from, unsigned gesture) {
  std::vector<Key> old;
  for (const Entry& entry : document.All())
    if (IsSky(*entry.node))
      old.push_back(entry.key);
  if (!old.empty())
    document.Remove(old, "Sky and light", gesture);
  for (const Entry& entry : from.All()) {
    if (!IsSky(*entry.node))
      continue;
    TextNode copy = *entry.node;
    // What they are linked to stays behind.
    std::erase_if(copy.parts, [](const TextNode& part) { return SameName(part.name, "link") || SameName(part.name, "pathid"); });
    document.Add(std::move(copy), "Sky and light", gesture);
  }
  SetFog(document, FogOf(from), gesture);
}

bool CopyMusic(LevelDocument& document, const LevelDocument& from, unsigned gesture) {
  const Key deity = NeedDeity(document, gesture);
  bool startsWithLevel = false;
  auto events = MusicEvents(from, IdOf(*document.Find(deity)), startsWithLevel);
  const bool hasMusic = !events.empty();
  std::optional<TextNode> link;
  if (hasMusic) {
    link = Link("Level.", {TextNode::Whole("AN", startsWithLevel ? kEntered : kUsual, 3), TextNode::Whole("ON", 0, 3)}, std::move(events));
    link->parts.insert(link->parts.begin(), TextNode::Words("COMMENT", "Music", 2));
  }
  ChangeLinks(document, deity, IsMusicLink, std::move(link), "Music", gesture);
  return hasMusic;
}

void NumberHearts(LevelDocument& document, const std::string& level) {
  constexpr int kFirst = 11, kCount = 71;           // of a world: 11 to 81
  constexpr int kFirstOwn = 101, kOwnCount = 899;   // of a level of the game, see menu/saved_games.cpp
  const bool isWorld = IsCustomWorld(level);
  const int first = isWorld ? kFirst : kFirstOwn, count = isWorld ? kCount : kOwnCount;
  const auto jarHeart = isWorld ? FindJarHeart(document) : std::nullopt;
  const auto itemOf = [](const TextNode& node) { return static_cast<int>(Setting(node, "a_hii", 0)); };
  std::set<int> used{kShardHeart};
  std::vector<Key> wanted;
  for (const Entry& entry : document.All()) {
    if (!IsObject(*entry.node) || TypeOf(*entry.node) != kHeart)
      continue;
    if (entry.key == jarHeart || entry.key < document.Originals().size())
      used.insert(itemOf(*entry.node));
    else
      wanted.push_back(entry.key);
  }
  for (const Key key : wanted) {
    const NodePtr node = document.Find(key);
    const int now = itemOf(*node);
    int item = now;
    if (now <= 0 || used.contains(now) || (!isWorld && now < kFirstOwn)) {
      const auto id = static_cast<std::uint32_t>(IdOf(*node));
      auto place = static_cast<int>((isWorld ? id : Crc32(level.data(), level.size()) + id) % static_cast<std::uint32_t>(count));
      for (int tries = 0; used.contains(first + place) && tries < count; ++tries)
        place = (place + 1) % count;
      item = first + place;
    }
    used.insert(item);
    document.Change({key}, [&](TextNode& heart) {
      SetSetting(heart, TextNode::Words("A_HIF", kHeartValues, 2));
      SetSetting(heart, TextNode::Whole("A_HII", item, 2));
    }, "");
  }
}

std::optional<Key> FindJarHeart(const LevelDocument& document) {
  for (const Entry& entry : document.All()) {
    if (!IsObject(*entry.node))
      continue;
    for (const TextNode& link : entry.node->parts)
      if (const auto id = ShownByJars(link))
        if (const auto key = document.FindId(*id); key && IsObject(*document.Find(*key)))
          return key;
  }
  return std::nullopt;
}

Key PutJarHeart(LevelDocument& document, const Vector& position, unsigned gesture) {
  if (const auto known = FindJarHeart(document)) {
    document.Change({*known}, [&](TextNode& node) { SetVector(node, "POS", position); }, "Move the heart", gesture);
    return *known;
  }
  const Key deity = NeedDeity(document, gesture);
  TextNode heart = NewWorldObject(kHeart, "Heart for the soul jars", position);
  SetSetting(heart, TextNode::Whole("A_HII", kJarHeart, 2));
  SetSetting(heart, TextNode::Floats("HIDE", {-1}, 2)); // until the link shows it
  const Key key = document.Add(std::move(heart), "Heart for six jars", gesture);
  auto when = std::vector<TextNode>{TextNode::Words("HSTF", kGameValues, 3), TextNode::Whole("ITM", kJarsItem, 3), TextNode::Whole("COMP", 0, 3),
                                    TextNode::Floats("VAL", {kJars}, 3), TextNode::Whole("IOS", 0, 3)};
  TextNode link = Link("History", std::move(when), {Named("EVENT", "Unhide", EventParts(IdOf(*document.Find(key)), 1), 3)});
  ChangeLinks(document, deity, [](const TextNode& old) { return ShownByJars(old).has_value(); }, std::move(link), "Heart for six jars", gesture);
  return key;
}

Vector FindFloor(const MapFile& map, const World& world) {
  constexpr float kFlat = 0.9f, kLeast = 0.01f, kRoom = 2.5f; // how level, square meters, and height
  const Matrix place = world.Place();
  const Vector middle = Transform(place, (map.low + map.high) * 0.5f);
  std::vector<std::array<Vector, 3>> faces;
  for (const MapFile::Face& face : map.faces)
    faces.push_back({Transform(place, face.corners[0]), Transform(place, face.corners[1]), Transform(place, face.corners[2])});
  std::vector<std::pair<float, std::size_t>> floors;
  for (std::size_t i = 0; i < faces.size(); ++i) {
    const Vector across = Cross(faces[i][1] - faces[i][0], faces[i][2] - faces[i][0]);
    const Vector center = (faces[i][0] + faces[i][1] + faces[i][2]) * (1.0f / 3);
    if (across[1] > kFlat * Length(across) && Length(across) / 2 > kLeast)
      floors.emplace_back(std::hypot(center[0] - middle[0], center[2] - middle[2]), i);
  }
  std::sort(floors.begin(), floors.end());
  for (std::size_t n = 0; n < std::min<std::size_t>(floors.size(), 200); ++n) {
    const auto& face = faces[floors[n].second];
    const Vector center = (face[0] + face[1] + face[2]) * (1.0f / 3);
    const Ray up{center + Vector{0, 0.05f, 0}, {0, 1, 0}};
    if (std::none_of(faces.begin(), faces.end(), [&](const auto& other) {
          const auto distance = HitTriangle(up, other[0], other[1], other[2]);
          return distance && *distance < kRoom;
        }))
      return center;
  }
  return {middle[0], Transform(place, map.high)[1], middle[2]};
}

float GuessScale(const MapFile& map) {
  constexpr float kSmall = 15, kLarge = 1500, kGood = 200; // meters
  float size = 0;
  for (std::size_t i = 0; i < 3; ++i)
    size = std::max(size, map.high[i] - map.low[i]);
  if ((size >= kSmall && size <= kLarge) || size <= 0)
    return 1;
  // One of 1, 2 or 5 with zeros, which is easier to remember for the next map of the same kind
  float best = 1;
  for (int power = -6; power <= 6; ++power)
    for (const float digit : {1.0f, 2.0f, 5.0f})
      if (const float scale = digit * std::pow(10.0f, static_cast<float>(power)); std::fabs(std::log(scale * size / kGood)) < std::fabs(std::log(best * size / kGood)))
        best = scale;
  return best;
}

namespace {

void FindLostLinks(const LevelDocument& document, bool isWorld, std::vector<Problem>& out) {
  std::set<long long> here, before;
  for (const Entry& entry : document.All())
    here.insert(IdOf(*entry.node));
  for (const Entry& entry : document.Originals())
    before.insert(IdOf(*entry.node));
  Problem problem{Problem::Weight::Warning, "", {}};
  for (const Entry& entry : document.All()) {
    if (!IsObject(*entry.node))
      continue;
    bool isLost = false;
    for (const char* const name : {"targetid", "pathid"})
      VisitNamed(*entry.node, name, [&](const TextNode& part) {
        const auto id = static_cast<long long>(part.Number());
        isLost = isLost || (id > 0 && !here.contains(id) && (isWorld || before.contains(id))); // the game itself has some that lead nowhere
      });
    if (isLost)
      problem.keys.push_back(entry.key);
  }
  if (!problem.keys.empty()) {
    problem.text = problem.keys.size() == 1 ? "An object has a link or a path to something that is not there" :
                                              std::to_string(problem.keys.size()) + " objects have a link or a path to something that is not there";
    out.push_back(std::move(problem));
  }
}

bool IsChanged(const LevelDocument& document, const Entry& entry) {
  const auto& originals = document.Originals();
  return entry.key >= originals.size() || originals[entry.key].node != entry.node;
}

void FindBadPlaces(const LevelDocument& document, bool isWorld, const HitGround& hit, std::vector<Problem>& out) {
  constexpr float kFar = 1000, kNearGround = 4;
  Problem inside{Problem::Weight::Warning, " inside a wall or below the ground", {}}, floating{Problem::Weight::Warning, " without ground below", {}};
  for (const Entry& entry : document.All()) {
    if (!IsObject(*entry.node) || (!isWorld && !IsChanged(document, entry)))
      continue;
    const Kind kind = KindOf(TypeOf(*entry.node));
    const bool walks = kind == Kind::Enemy || kind == Kind::Boss || kind == Kind::Character || kind == Kind::Start;
    if (!walks && kind != Kind::Pickup)
      continue;
    const Vector place = VectorOf(*entry.node, "pos") + Vector{0, walks ? 0.3f : 0.1f, 0}; // the place of some is exactly on the ground
    int backs = 0, fronts = 0;
    for (const Vector& along : {Vector{0, 1, 0}, Vector{0, -1, 0}, Vector{1, 0, 0}, Vector{-1, 0, 0}, Vector{0, 0, 1}, Vector{0, 0, -1}})
      if (const auto met = hit(place, along); met && met->distance < kFar)
        ++(met->isBack ? backs : fronts);
    const auto below = hit(place, {0, -1, 0});
    if (backs > fronts)
      inside.keys.push_back(entry.key);
    else if (!below || below->distance > (walks ? kNearGround : kFar))
      floating.keys.push_back(entry.key);
  }
  for (Problem* const problem : {&inside, &floating}) {
    if (problem->keys.empty())
      continue;
    problem->text = (problem->keys.size() == 1 ? "1 object is" : std::to_string(problem->keys.size()) + " objects are") + problem->text;
    out.push_back(std::move(*problem));
  }
}

} // namespace

std::vector<Problem> FindProblems(const LevelDocument& document, const HitGround& hit) {
  using Weight = Problem::Weight;
  const bool isWorld = FindWorld(document).has_value();
  std::vector<Problem> out;
  if (!FindType(document, kVexx) && (isWorld || document.IsChanged()))
    out.push_back({Weight::Error, "Vexx has no place where he starts", {}});
  if (CountType(document, kVexx) > 1)
    out.push_back({Weight::Warning, "Vexx has more than one place where he starts. The first one counts", {}});
  FindLostLinks(document, isWorld, out);
  FindBadPlaces(document, isWorld, hit, out);
  if (!isWorld)
    return out;
  const std::size_t jars = CountType(document, kJar), shards = CountType(document, kShard);
  const bool hasHeart = FindJarHeart(document).has_value();
  if (jars < static_cast<std::size_t>(kJars) && (jars > 0 || hasHeart))
    out.push_back({Weight::Warning, "There are only " + std::to_string(jars) + " of the 6 soul jars that a heart needs", {}});
  if (jars >= static_cast<std::size_t>(kJars) && !hasHeart)
    out.push_back({Weight::Warning, "Six soul jars, but no heart that they show", {}});
  if (shards > 0 && shards < static_cast<std::size_t>(kShards))
    out.push_back({Weight::Note, "There are only " + std::to_string(shards) + " of the 100 shards that a heart needs", {}});
  if (CountType(document, kHeart) == 0 && shards < static_cast<std::size_t>(kShards))
    out.push_back({Weight::Note, "There is no heart, so the world has no goal", {}});
  if (std::none_of(document.All().begin(), document.All().end(), [](const Entry& entry) { return IsSky(*entry.node); }))
    out.push_back({Weight::Note, "There is no sky and no light", {}});
  return out;
}

} // namespace vexxed::editor
