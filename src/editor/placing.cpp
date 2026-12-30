#include "placing.hpp"

#include "link_parts.hpp"
#include "own_models.hpp"
#include "world_objects.hpp"

#include "files/level_changes.hpp"
#include "files/links.hpp" // SameName

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <random>
#include <set>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;
using nlohmann::json;

constexpr int kGroupFormat = 1;

} // namespace

const SpreadInfo& InfoOf(Spread spread) {
  static constexpr SpreadInfo kInfos[kSpreads] = {
      {"Row", "Pull from one end to the other"},
      {"Circle", "Pull from the middle outward"},
      {"Scatter", "Pull from the middle outward. They stand anywhere inside, and look anywhere"},
  };
  return kInfos[static_cast<std::size_t>(spread)];
}

std::vector<Vector> SpreadOut(Spread spread, const Vector& from, const Vector& to, std::size_t count, unsigned seed) {
  std::vector<Vector> out;
  const float radius = std::hypot(to[0] - from[0], to[2] - from[2]), start = std::atan2(to[0] - from[0], to[2] - from[2]);
  std::mt19937 random(seed);
  const auto share = [&] { return static_cast<float>(random() % 100000) / 100000; };
  for (std::size_t i = 0; i < count; ++i) {
    if (spread == Spread::Row) {
      out.push_back(from + (to - from) * (count == 1 ? 0.0f : static_cast<float>(i) / static_cast<float>(count - 1)));
    } else if (spread == Spread::Circle) {
      const float angle = start + 2 * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(count);
      out.push_back(from + Vector{std::sin(angle) * radius, 0, std::cos(angle) * radius});
    } else {
      // Of a few places, the one that is farthest from the others
      Vector best = from;
      float farthest = -1;
      for (int i2 = 0; i2 < 12; ++i2) {
        const float angle = share() * 2 * std::numbers::pi_v<float>, way = radius * std::sqrt(share());
        const Vector place = from + Vector{std::sin(angle) * way, 0, std::cos(angle) * way};
        float nearest = 1e30f;
        for (const Vector& other : out)
          nearest = std::min(nearest, Length(place - other));
        if (nearest > farthest) {
          farthest = nearest;
          best = place;
        }
      }
      out.push_back(best);
    }
  }
  return out;
}

Vector SnapToBoxes(const Box& moving, const std::vector<Box>& others, const std::array<bool, 3>& axes, float reach) {
  Vector out{};
  for (std::size_t axis = 0; axis < 3; ++axis) {
    if (!axes[axis])
      continue;
    float best = reach;
    for (const Box& other : others) {
      bool isBeside = true;
      for (std::size_t i = 0; i < 3; ++i)
        isBeside = isBeside && (i == axis || (moving.low[i] <= other.high[i] + reach && moving.high[i] >= other.low[i] - reach));
      if (!isBeside)
        continue;
      for (const float mine : {moving.low[axis], moving.high[axis]})
        for (const float its : {other.low[axis], other.high[axis]})
          if (std::fabs(its - mine) < best) {
            best = std::fabs(its - mine);
            out[axis] = its - mine;
          }
    }
  }
  return out;
}

void MoveObject(LevelDocument& document, Key key, const Vector& to, const std::string& label, unsigned gesture) {
  const NodePtr object = document.Find(key);
  if (!object || !IsObject(*object))
    return;
  const Vector way = to - VectorOf(*object, "pos");
  document.Change(document.WithPaths({key}), [&](TextNode& node) {
    if (!IsPath(node))
      return SetVector(node, "POS", VectorOf(node, "pos") + way);
    const auto points = PointsOf(node);
    for (std::size_t i = 0; i < points.size(); ++i)
      MovePoint(node, i, points[i] + way);
  }, label, gesture);
}

void LineUp(LevelDocument& document, const std::vector<Key>& keys, std::size_t axis, unsigned gesture) {
  const NodePtr last = keys.empty() ? nullptr : document.Find(keys.back());
  if (!last || !IsObject(*last))
    return;
  const float wanted = VectorOf(*last, "pos")[axis];
  for (const Key key : keys)
    if (const NodePtr node = document.Find(key); node && IsObject(*node)) {
      Vector place = VectorOf(*node, "pos");
      place[axis] = wanted;
      MoveObject(document, key, place, "Line up", gesture);
    }
}

void SpaceEvenly(LevelDocument& document, const std::vector<Key>& keys, unsigned gesture) {
  std::vector<std::pair<Key, Vector>> places;
  for (const Key key : keys)
    if (const NodePtr node = document.Find(key); node && IsObject(*node))
      places.emplace_back(key, VectorOf(*node, "pos"));
  if (places.size() < 3)
    return;
  Vector from{}, to{};
  float farthest = -1;
  for (std::size_t a = 0; a < places.size(); ++a)
    for (std::size_t b = a + 1; b < places.size(); ++b)
      if (const float way = Length(places[a].second - places[b].second); way > farthest) {
        farthest = way;
        from = places[a].second;
        to = places[b].second;
      }
  std::stable_sort(places.begin(), places.end(), [&](const auto& a, const auto& b) { return Dot(a.second - from, to - from) < Dot(b.second - from, to - from); });
  for (std::size_t i = 0; i < places.size(); ++i)
    MoveObject(document, places[i].first, from + (to - from) * (static_cast<float>(i) / static_cast<float>(places.size() - 1)), "Space evenly", gesture);
}

std::vector<TextNode> TakeGroup(const LevelDocument& document, const std::vector<Key>& keys, const Vector& origin) {
  std::vector<TextNode> out;
  std::set<long long> ids, paths;
  std::set<std::string> own;
  for (const Key key : keys) {
    const NodePtr node = document.Find(key);
    if (!node || !IsObject(*node) || TypeOf(*node) == kVexx || TypeOf(*node) == kDeity || !ids.insert(IdOf(*node)).second)
      continue;
    VisitNamed(*node, "pathid", [&](const TextNode& part) { paths.insert(static_cast<long long>(part.Number())); });
    own.insert(TypeOf(*node));
    out.push_back(*node);
  }
  if (out.empty())
    return out;
  for (const long long id : paths) {
    const auto key = document.FindId(id);
    if (id > 0 && key && IsPath(*document.Find(*key)) && ids.insert(id).second)
      out.push_back(*document.Find(*key));
  }
  for (TextNode& node : out) {
    if (IsPath(node)) {
      const auto points = PointsOf(node);
      for (std::size_t i = 0; i < points.size(); ++i)
        MovePoint(node, i, points[i] - origin);
      continue;
    }
    SetVector(node, "POS", VectorOf(node, "pos") - origin);
    const auto isOutside = [&](const TextNode& part) { return part.Number() > 0 && !ids.contains(static_cast<long long>(part.Number())); };
    for (TextNode& link : node.parts) {
      TextNode* const events = IsLink(link) ? link.Find("events") : nullptr;
      if (!events)
        continue;
      std::erase_if(events->parts, [&](const TextNode& event) {
        const TextNode* const target = event.Find("targetid");
        return target && isOutside(*target);
      });
      if (events->count)
        events->count = static_cast<std::uint16_t>(events->parts.size());
    }
    std::erase_if(node.parts, [](const TextNode& part) {
      const TextNode* const events = IsLink(part) ? part.Find("events") : nullptr;
      return events && events->parts.empty();
    });
    VisitNamed(node, "pathid", [&](TextNode& part) {
      if (isOutside(part))
        part.SetNumbers({0});
    });
  }
  for (const OwnEntry& one : OwnModelsOf(document))
    if (own.contains(one.model.type))
      out.push_back(one.model.Write());
  return out;
}

std::vector<Key> PutGroup(LevelDocument& document, const std::vector<TextNode>& group, const Vector& place, const std::string& label) {
  std::vector<TextNode> nodes;
  std::map<std::string, std::string> types; // models of the player's own that need another name here
  for (const TextNode& node : group) {
    auto model = OwnModel::Read(node);
    if (!OwnModel::IsPart(node)) {
      nodes.push_back(node);
      continue;
    }
    if (!model)
      continue;
    const auto known = FindOwn(document, model->type);
    if (known && known->model == *model)
      continue;
    if (known) {
      const std::string other = NewOwnType(model->name);
      types.emplace(model->type, other);
      model->type = other;
    }
    nodes.push_back(model->Write());
  }
  for (TextNode& node : nodes) {
    if (IsPath(node)) {
      const auto points = PointsOf(node);
      for (std::size_t i = 0; i < points.size(); ++i)
        MovePoint(node, i, points[i] + place);
    } else if (IsObject(node)) {
      SetVector(node, "POS", VectorOf(node, "pos") + place);
      if (const auto other = types.find(TypeOf(node)); other != types.end())
        node.text = "Y:\\" + other->second;
    }
  }
  std::vector<Key> out;
  for (const Key key : document.Insert(std::move(nodes), label))
    if (IsObject(*document.Find(key)))
      out.push_back(key);
  return out;
}

std::string WriteGroup(const std::vector<TextNode>& group) {
  json parts = json::array();
  for (const TextNode& node : group)
    parts.push_back(WriteNode(node));
  return json{{"format", kGroupFormat}, {"parts", std::move(parts)}}.dump(1, ' ', false, json::error_handler_t::replace) + "\n";
}

std::vector<TextNode> ReadGroup(const std::string& text) {
  std::vector<TextNode> out;
  try {
    const json from = json::parse(text);
    if (from.at("format").get<int>() != kGroupFormat)
      return out;
    for (const json& part : from.at("parts"))
      out.push_back(ReadNode(part));
  } catch (const std::exception&) {
    out.clear();
  }
  return out;
}

} // namespace vexxed::editor
