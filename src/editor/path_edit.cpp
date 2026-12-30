#include "path_edit.hpp"

#include "link_parts.hpp"

#include "files/compiled_text.hpp"
#include "files/links.hpp" // SameName

#include <algorithm>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;

constexpr float kUsualSpeed = 3; // meters in a second
constexpr int kPathStops = 8; // of the event "Path"

TextNode NewPoint(const Vector& place, float seconds) {
  TextNode out = TextNode::Group("NODE", {}, 2);
  out.parts = {TextNode::Floats("POS", {place[0], place[1], place[2]}, 3), TextNode::Floats("QROT", {0, 0, 0, 1}, 3), TextNode::Floats("TENSION", {1}, 3), TextNode::Floats("BIAS", {0}, 3),
               TextNode::Floats("CONTINUITY", {0}, 3), TextNode::Floats("TIME", {seconds}, 3), TextNode::Floats("STOPTIME", {0}, 3)};
  return TextNode::Group("NODE", std::move(out.parts), 2);
}

std::vector<TextNode*> NodesOf(TextNode& path) {
  std::vector<TextNode*> out;
  if (TextNode* const nodes = path.Find("nodes"))
    for (TextNode& node : nodes->parts)
      if (node.Find("pos"))
        out.push_back(&node);
  return out;
}

void SetFloat(TextNode& node, const char* name, float value) {
  if (TextNode* const part = node.Find(name))
    part->SetNumbers({value});
  else
    node.parts.push_back(TextNode::Floats(name, {value}, static_cast<std::uint8_t>(node.depth + 1)));
}

bool IsLoop(const TextNode& path) { return SameName(WordsOf(path, "type"), "Closed"); }

// How long the curve is to each point from the one before, and for a loop from the last one to the first. The first one of others is 0.
std::vector<float> WaysOf(const TextNode& path) {
  const auto points = PointsOf(path);
  std::vector<float> out(points.size(), 0);
  const auto curve = CurveOf(path);
  if (!curve)
    return out;
  for (std::size_t i = 0; i < points.size(); ++i) {
    if (i == 0 && !IsLoop(path))
      continue;
    const std::size_t before = i == 0 ? points.size() - 1 : i - 1;
    out[i] = Length(points[i] - points[before]);
    const auto part = std::find_if(curve->Parts().begin(), curve->Parts().end(), [&](const LevelPath::Part& one) { return one.from == before && one.to == i && one.end > one.begin; });
    if (part == curve->Parts().end() || IsStraight(path))
      continue;
    constexpr int kSteps = 24;
    float way = 0;
    Vector last = points[before];
    for (int step = 1; step <= kSteps; ++step) {
      const Vector next = step == kSteps ? points[i] : curve->Position(part->begin + (part->end - part->begin) * static_cast<float>(step) / kSteps);
      way += Length(next - last);
      last = next;
    }
    out[i] = way;
  }
  return out;
}

bool IsWaitLink(const TextNode& link) {
  const TextNode* const events = CauseOf(link, "Setup") ? link.Find("events") : nullptr;
  return events && std::any_of(events->parts.begin(), events->parts.end(), [](const TextNode& event) {
           return SameName(event.text, "Path") && static_cast<int>(NumberOf(event, "do")) == kPathStops;
         });
}

} // namespace

std::optional<LevelPath> CurveOf(const TextNode& path) {
  std::string error;
  const auto parts = ParseCompiledText(TextDocument{"ati", {path}}.Write(), error);
  return parts && !parts->empty() ? LevelPath::Read(parts->front()) : std::nullopt;
}

std::optional<Key> PathOf(const LevelDocument& document, Key object) {
  const NodePtr node = document.Find(object);
  const TextNode* const part = node && IsObject(*node) ? node->Find("pathid") : nullptr;
  const auto key = part && part->Number() > 0 ? document.FindId(static_cast<long long>(part->Number())) : std::nullopt;
  return key && IsPath(*document.Find(*key)) ? key : std::nullopt;
}

Key AddPath(LevelDocument& document, Key object, const Vector& way, unsigned gesture) {
  const NodePtr node = document.Find(object);
  const Vector place = VectorOf(*node, "pos");
  const float seconds = std::max(Length(way) / kUsualSpeed, 0.5f);
  TextNode path;
  path.head = 0x40 | TextNode::kNamedGroup;
  path.name = "PATH";
  path.text = NameOf(*node) + " path";
  path.parts = {TextNode::Words("TYPE", "PingPong", 1), TextNode::Whole("ID", 0, 1), TextNode::Whole("USEROTATION", 0, 1), TextNode::Whole("STARTATCLOSESTNODE", 1, 1),
                TextNode::Group("NODES", {NewPoint(place, seconds), NewPoint(place + way, seconds)}, 1)};
  const Key key = document.Add(std::move(path), "Add a path", gesture);
  const long long id = IdOf(*document.Find(key));
  document.Change({object}, [&](TextNode& follower) {
    FollowPath(follower, id);
    SetNumber(follower, "AU_D", -1); // or it would stand still while Vexx is far away
  }, "Add a path", gesture);
  return key;
}

void LeavePath(LevelDocument& document, Key object, unsigned gesture) {
  const auto path = PathOf(document, object);
  if (!path)
    return;
  document.Change({object}, [](TextNode& node) {
    FollowPath(node, 0);
    std::erase_if(node.parts, IsWaitLink);
  }, "Remove the path", gesture);
  if (document.LinkedTo({*path}).empty())
    document.Remove({*path}, "Remove the path", gesture);
}

void InsertPoint(LevelDocument& document, Key path, std::size_t at, const Vector& place, unsigned gesture) {
  document.Change({path}, [&](TextNode& node) {
    TextNode* const nodes = node.Find("nodes");
    if (!nodes || nodes->parts.empty())
      return;
    const float speed = SpeedOf(node);
    const bool isStraight = IsStraight(node);
    at = std::min(at, nodes->parts.size());
    TextNode point = NewPoint(place, 1);
    if (!isStraight)
      SetFloat(point, "TENSION", 0);
    auto parts = std::move(nodes->parts);
    parts.insert(parts.begin() + static_cast<std::ptrdiff_t>(at), std::move(point));
    *nodes = TextNode::Group(nodes->name, std::move(parts), nodes->depth);
    // The way to it, and the one from it to the next
    const auto ways = WaysOf(node);
    const std::size_t next = (at + 1) % ways.size();
    for (const std::size_t one : {at, next})
      SetTimes(node, one, {std::max(ways[one] / speed, 0.1f), TimesOf(node, one).pause});
  }, "Add a point", gesture);
}

void RemovePoint(LevelDocument& document, Key path, std::size_t point) {
  document.Change({path}, [&](TextNode& node) {
    TextNode* const nodes = node.Find("nodes");
    if (!nodes || nodes->parts.size() <= 2 || point >= nodes->parts.size())
      return;
    const float speed = SpeedOf(node);
    auto parts = std::move(nodes->parts);
    parts.erase(parts.begin() + static_cast<std::ptrdiff_t>(point));
    *nodes = TextNode::Group(nodes->name, std::move(parts), nodes->depth);
    const auto ways = WaysOf(node);
    const std::size_t next = point % ways.size();
    SetTimes(node, next, {std::max(ways[next] / speed, 0.1f), TimesOf(node, next).pause});
  }, "Remove a point");
}

PointTimes TimesOf(const TextNode& path, std::size_t point) {
  const TextNode* const nodes = path.Find("nodes");
  if (!nodes || point >= nodes->parts.size())
    return {};
  const TextNode& node = nodes->parts[point];
  return {static_cast<float>(NumberOf(node, "time")), static_cast<float>(NumberOf(node, "stoptime"))};
}

void SetTimes(TextNode& path, std::size_t point, const PointTimes& times) {
  const auto nodes = NodesOf(path);
  if (point >= nodes.size())
    return;
  SetFloat(*nodes[point], "TIME", std::max(times.travel, 0.0f));
  SetFloat(*nodes[point], "STOPTIME", std::max(times.pause, 0.0f));
}

float SpeedOf(const TextNode& path) {
  const auto ways = WaysOf(path);
  float way = 0, time = 0;
  for (std::size_t i = IsLoop(path) ? 0 : 1; i < ways.size(); ++i) {
    way += ways[i];
    time += TimesOf(path, i).travel;
  }
  return way > 0 && time > 0 ? way / time : kUsualSpeed;
}

void SetSpeed(TextNode& path, float speed) {
  const auto ways = WaysOf(path);
  for (std::size_t i = 0; i < ways.size(); ++i)
    if (ways[i] > 0)
      SetTimes(path, i, {ways[i] / std::max(speed, 0.01f), TimesOf(path, i).pause});
}

bool IsStraight(const TextNode& path) {
  const TextNode* const nodes = path.Find("nodes");
  return nodes && !nodes->parts.empty() && std::all_of(nodes->parts.begin(), nodes->parts.end(), [](const TextNode& node) { return NumberOf(node, "tension") == 1; });
}

void SetStraight(TextNode& path, bool isStraight) {
  const float speed = SpeedOf(path);
  for (TextNode* const node : NodesOf(path)) {
    SetFloat(*node, "TENSION", isStraight ? 1 : 0);
    SetFloat(*node, "BIAS", 0);
    SetFloat(*node, "CONTINUITY", 0);
  }
  SetSpeed(path, speed);
}

bool WaitsForLink(const TextNode& object) { return std::any_of(object.parts.begin(), object.parts.end(), IsWaitLink); }

void SetWaitsForLink(TextNode& object, bool waits) {
  std::erase_if(object.parts, IsWaitLink);
  if (waits)
    AddLink(object, LinkPart(CausePart("Setup"), {EventPart("Path", IdOf(object), {WholePart("DO", kPathStops), WholePart("NODE", 1), WordPart("NEW", "")})}, "Waits for a link"));
}

} // namespace vexxed::editor
