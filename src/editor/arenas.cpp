#include "arenas.hpp"

#include "kinds.hpp"
#include "link_parts.hpp"
#include "world_objects.hpp"

#include "files/links.hpp" // SameName

#include <algorithm>
#include <map>
#include <set>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;

constexpr char kFirstSumo[] = "data\\actors\\creatures_boss_characters\\sumo\\sumo.atr", kPlatform[] = "data\\actors\\platforms\\world2\\level2\\blueroto\\blueroto.atr";
constexpr char kPlatformName[] = "Ring platform";
constexpr float kPlatformWidth = 9.4f, kPlatformTop = 5, kPlatformHeight = 1.62f; // as in its file
constexpr float kRaised = 2;                                                     // meters, of such a platform above the ground
constexpr char kScreen[] = "data\\actors\\widgets\\screenproxy.atr"; // what is on the screen has its place beside this
constexpr int kVexxComes = 8;

bool Fits(const TextNode& node, const std::vector<std::string>& words) {
  if (!IsObject(node))
    return false;
  const std::string type = TypeOf(node), name = NameOf(node);
  return std::any_of(words.begin(), words.end(), [&](const std::string& word) { return SameName(name, word) || (word.find('\\') != word.npos && type.find(word) != type.npos); });
}

// The numbers of all that an object leads to
std::set<long long> LeadsTo(const TextNode& node) {
  std::set<long long> out;
  for (const char* const name : {"targetid", "pathid"})
    VisitNamed(node, name, [&](const TextNode& part) { out.insert(static_cast<long long>(part.Number())); });
  return out;
}

// All that is linked to the boss, and to those, and so on
std::vector<NodePtr> Collect(const LevelDocument& from, const Arena& arena) {
  std::map<long long, NodePtr> all;
  std::map<long long, std::set<long long>> beside;
  std::vector<long long> next;
  const auto isAlone = [&](const TextNode& node) { return IsObject(node) && (TypeOf(node) == kDeity || TypeOf(node) == kVexx || Fits(node, arena.skip)); };
  for (const Entry& entry : from.All())
    if ((IsObject(*entry.node) || IsPath(*entry.node)) && !isAlone(*entry.node))
      all[IdOf(*entry.node)] = entry.node;
  for (const auto& [id, node] : all) {
    for (const long long other : LeadsTo(*node))
      if (all.contains(other)) {
        beside[id].insert(other);
        beside[other].insert(id);
      }
    if (IsObject(*node) && TypeOf(*node) == arena.boss)
      next.insert(next.begin(), id);
    else if (Fits(*node, arena.also) || (IsObject(*node) && TypeOf(*node) == kScreen))
      next.push_back(id);
  }
  if (next.empty() || TypeOf(*all[next.front()]) != arena.boss)
    return {};
  std::vector<NodePtr> out;
  std::set<long long> known(next.begin(), next.end());
  for (std::size_t i = 0; i < next.size(); ++i) {
    out.push_back(all[next[i]]);
    for (const long long other : beside[next[i]])
      if (known.insert(other).second)
        next.push_back(other);
  }
  return out;
}

// Events for objects that stay behind go away, and links that have none left.
void DropLost(TextNode& node, const std::map<long long, long long>& ids) {
  std::erase_if(node.parts, [&](TextNode& link) {
    TextNode* const events = IsLink(link) ? link.Find("events") : nullptr;
    if (!events)
      return false;
    auto parts = std::move(events->parts);
    std::erase_if(parts, [&](const TextNode& event) {
      const auto id = static_cast<long long>(NumberOf(event, "targetid"));
      return id != 0 && !ids.contains(id);
    });
    const bool isEmpty = parts.empty();
    *events = TextNode::Group(events->name, std::move(parts), events->depth);
    return isEmpty;
  });
}

// `screen`: the same for what is on the screen
void Shift(TextNode& node, const Vector& way, const Vector& screen) {
  if (IsPath(node)) {
    const auto points = PointsOf(node);
    for (std::size_t i = 0; i < points.size(); ++i)
      MovePoint(node, i, points[i] + way);
  } else {
    SetVector(node, "POS", VectorOf(node, "pos") + (KindOf(TypeOf(node)) == Kind::Screen ? screen : way));
  }
}

Key AddPlatform(LevelDocument& document, const Vector& ground, float width, unsigned gesture) {
  constexpr int kStopsAll = 40; // Vexx and enemies
  TextNode platform = NewObject(kPlatform, kPlatformName, {});
  const Vector scale = {width / kPlatformWidth, kRaised / kPlatformHeight, width / kPlatformWidth};
  SetVector(platform, "SCALE", scale);
  SetVector(platform, "POS", ground + Vector{0, kRaised - kPlatformTop * scale[1], 0});
  SetSetting(platform, TextNode::Whole("COLLIDES", kStopsAll, 2));
  for (const auto& [name, value] : {std::pair("SPINY", 0.0), std::pair("A_NDD", -1.0), std::pair("A_MDD", -1.0), std::pair("AU_D", -1.0)})
    SetNumber(platform, name, value);
  return document.Add(std::move(platform), "Add a boss", gesture);
}

} // namespace

const std::vector<Arena>& Arenas() {
  static const std::vector<Arena> kArenas = {
      {"Sumo of Timberdale", "Vexx must push him out of the ring three times. Then the heart comes down", "data\\levels\\world1\\split\\ac1\\ac1.atr", kFirstSumo, "RingBounds", 65.87f, 23.4f,
       {"vexxbossstart"}, {"\\shattersphere", "PlayerKnockedOutBySumoRegion"}, false},
      {"Mummy", "It rolls after Vexx as a ball. When it rests, he can hurt it. Three hits, and the heart comes down", "data\\levels\\world2\\final\\level2\\mummyarena\\mummyarena.atr",
       "data\\actors\\creatures_boss_characters\\mummyboss\\mummyboss.atr", "ArenaBounds", -7.75f, 21.6f, {"BossCamRegionBox"}, {"\\bossfallaway", "\\w2mummy", "Box"}, false},
      {"Sumo of the Citadel", "With his own ring, which becomes smaller with each round", "data\\levels\\world4\\final\\level3\\sumo_midboss\\sumo_midboss.atr",
       "data\\actors\\creatures_boss_characters\\sumo\\sumo2\\sumo2.atr", "RingBounds", 38.8f, 45.5f, {"\\world4\\level3\\sumo\\", "vexxbossstart"}, {}, true},
  };
  return kArenas;
}

bool HasArena(const LevelDocument& document, const Arena& arena) {
  return std::any_of(document.All().begin(), document.All().end(), [&](const Entry& entry) { return IsObject(*entry.node) && SameName(NameOf(*entry.node), arena.ring); });
}

std::vector<Key> ArenaIn(const LevelDocument& document, const Arena& arena, bool withScreen) {
  std::vector<Key> out;
  for (const NodePtr& node : Collect(document, arena))
    if (IsPath(*node) || KindOf(TypeOf(*node)) != Kind::Screen || (withScreen && TypeOf(*node) != kScreen))
      if (const auto key = document.FindId(IdOf(*node)))
        out.push_back(*key);
  for (const Entry& entry : document.All())
    if (!out.empty() && IsObject(*entry.node) && TypeOf(*entry.node) == kPlatform && NameOf(*entry.node) == kPlatformName)
      out.push_back(entry.key);
  return out;
}

std::vector<Key> AddArena(LevelDocument& document, const LevelDocument& from, const Arena& arena, const ArenaChoice& choice, std::string& error, unsigned gesture) {
  const auto members = Collect(from, arena);
  const auto ring = std::find_if(members.begin(), members.end(), [&](const NodePtr& node) { return IsObject(*node) && SameName(NameOf(*node), arena.ring); });
  if (ring == members.end()) {
    error = "This disc has no such boss in " + std::string(arena.level);
    return {};
  }
  std::vector<Key> out, extra;
  Vector ground = choice.ground;
  const bool isRaised = choice.hasPlatform && !arena.hasGround;
  if (isRaised) {
    extra.push_back(AddPlatform(document, ground, arena.width + 0.6f, gesture));
    ground[1] += kRaised;
  }
  const Vector middle = VectorOf(**ring, "pos"), way = ground - Vector{middle[0], arena.floor, middle[2]};
  // The numbers of those that belong to all of the level, too
  std::map<long long, long long> ids;
  const long long deity = IdOf(*document.Find(NeedDeity(document, gesture)));
  const auto vexx = FindType(document, kVexx);
  for (const Entry& entry : from.All()) {
    if (IsObject(*entry.node) && TypeOf(*entry.node) == kDeity)
      ids[IdOf(*entry.node)] = deity;
    if (vexx && IsObject(*entry.node) && TypeOf(*entry.node) == kVexx)
      ids[IdOf(*entry.node)] = IdOf(*document.Find(*vexx));
  }
  // A level has one screen. Up and down is turned around there, see Widgets::Place.
  Vector screen{};
  const auto own = FindType(document, kScreen);
  const auto other = std::find_if(members.begin(), members.end(), [](const NodePtr& node) { return IsObject(*node) && TypeOf(*node) == kScreen; });
  if (own && other != members.end()) {
    screen = VectorOf(*document.Find(*own), "pos") - VectorOf(**other, "pos");
    screen[1] = -screen[1];
    ids[IdOf(**other)] = IdOf(*document.Find(*own));
  }
  for (const NodePtr& node : members) {
    if (own && other != members.end() && node == *other)
      continue;
    TextNode copy = *node;
    Shift(copy, way, screen);
    out.push_back(document.Add(std::move(copy), "Add a boss", gesture));
    ids[IdOf(*node)] = IdOf(*document.Find(out.back()));
  }
  document.Change(out, [&](TextNode& node) {
    DropLost(node, ids);
    for (const char* const name : {"targetid", "pathid"})
      VisitNamed(node, name, [&](TextNode& part) {
        if (const auto found = ids.find(static_cast<long long>(part.Number())); found != ids.end())
          part.SetNumbers({static_cast<double>(found->second)});
      });
    if (Setting(node, "hide") != 0 && Fits(node, arena.also)) // what has shown it stays behind
      SetNumber(node, "HIDE", 0);
    if (TypeOf(node) == kHeart) // NumberHearts gives it a number of its own
      SetSetting(node, TextNode::Whole("A_HII", 0, 2));
  }, "Add a boss", gesture);
  if (!isRaised && std::string(arena.boss) == kFirstSumo) { // there is no lower ground that tells him
    const long long boss = IdOf(*document.Find(out.front()));
    document.Change({*document.FindId(ids[IdOf(**ring)])}, [&](TextNode& node) {
      AddLink(node, LinkPart(CausePart("Exited", {WholePart("TYPES", kVexxComes), WordPart("S", ""), WordPart("N", "")}), {EventPart("Hey", boss, {WordPart("M", "SumoScore")})}));
    }, "Add a boss", gesture);
  }
  out.insert(out.end(), extra.begin(), extra.end());
  return out;
}

} // namespace vexxed::editor
