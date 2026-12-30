#include "reach.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <set>
#include <utility>

namespace vexxed::editor {
namespace {

using namespace vector_math;

constexpr float kWalkable = 0.68f;           // height of the direction of a surface: on steeper ones, he only slides down
constexpr float kLeastSlope = 0.05f;         // even steeper is a wall
constexpr float kHead = 1.1f, kBody = 0.55f; // meters: what he needs above the ground when he ducks, and the height at which he meets a wall
constexpr float kSame = 0.3f;                // surfaces so near above each other are one
constexpr std::uint32_t kNone = 0xFFFFFFFF;

struct Layer { // a surface that a column goes through
  float height;
  float up; // height of its direction; below 0 it is a ceiling
  bool bothSides, blocks;
};
struct Node { // a place where he can be
  Vector foot;
  bool isSteep;
};

class Map {
public:
  explicit Map(const Terrain& terrain);
  Reach Find();

private:
  struct Column {
    std::vector<Layer> layers;
    std::vector<std::uint32_t> faces; // all that are inside of it, also walls
    std::uint32_t first = 0, count = 0; // of its nodes
  };
  void Fill();
  void MakeNodes();
  void Walk();  // from each node to those beside it
  void Jump();  // from the edges of each area
  void Carry(); // see Carrier
  std::vector<bool> Follow(const std::vector<std::vector<std::uint32_t>>& ways, std::uint32_t from) const;

  int ColumnAt(float value, std::size_t axis) const { return static_cast<int>(std::floor((value - m_low[axis]) / m_width)); }
  bool IsInside(int x, int z) const { return x >= 0 && z >= 0 && x < m_across && z < m_down; }
  Column& At(int x, int z) { return m_columns[static_cast<std::size_t>(z) * static_cast<std::size_t>(m_across) + static_cast<std::size_t>(x)]; }
  bool IsFree(const Column& column, float from, float to, bool isUp) const; // up or down in this column
  bool IsClear(const Vector& from, const Vector& to);                       // past walls
  bool CanStep(const Column& a, const Node& from, const Column& b, const Node& to);
  template <typename Do> void Near(const Vector& place, float reach, const Do& work); // for all nodes around it
  std::uint32_t AreaOf(std::uint32_t node);
  void Lead(std::uint32_t from, std::uint32_t to) {
    if (from != to && m_known.insert({from, to}).second)
      m_ways.push_back({from, to});
  }

  const Terrain& m_terrain;
  Vector m_low{}, m_high{};
  float m_width = 1;
  int m_across = 0, m_down = 0;
  std::vector<Column> m_columns;
  std::vector<Node> m_nodes;
  std::vector<std::uint32_t> m_areas; // of each node: another one of its area, which he can walk through in all directions
  std::vector<bool> m_isEdge;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> m_steps; // that only lead in one direction
  std::vector<std::pair<std::uint32_t, std::uint32_t>> m_ways;  // between areas. After the nodes come the carriers
  std::set<std::pair<std::uint32_t, std::uint32_t>> m_known;
};

Map::Map(const Terrain& terrain) : m_terrain(terrain) {
  constexpr float kMostColumns = 300, kLeast = 0.5f, kMost = 2;
  if (terrain.faces.empty())
    return;
  m_low = m_high = terrain.faces.front().corners[0];
  for (const GroundFace& face : terrain.faces)
    for (const Vector& corner : face.corners)
      for (std::size_t axis = 0; axis < 3; ++axis) {
        m_low[axis] = std::min(m_low[axis], corner[axis]);
        m_high[axis] = std::max(m_high[axis], corner[axis]);
      }
  m_width = std::clamp(std::max(m_high[0] - m_low[0], m_high[2] - m_low[2]) / kMostColumns, kLeast, kMost);
  constexpr float kLargest = 1500; // columns in a row, so that a broken map does not fill the memory
  m_across = static_cast<int>(std::min((m_high[0] - m_low[0]) / m_width + 1, kLargest));
  m_down = static_cast<int>(std::min((m_high[2] - m_low[2]) / m_width + 1, kLargest));
  m_columns.resize(static_cast<std::size_t>(m_across) * static_cast<std::size_t>(m_down));
}

void Map::Fill() {
  for (std::size_t i = 0; i < m_terrain.faces.size(); ++i) {
    const GroundFace& face = m_terrain.faces[i];
    const auto& [a, b, c] = face.corners;
    const Vector normal = Direction(Cross(b - a, c - a), {});
    const auto ends = [&](std::size_t axis) { return std::minmax({a[axis], b[axis], c[axis]}); };
    const auto [lowX, highX] = ends(0);
    const auto [lowZ, highZ] = ends(2);
    const float whole = (b[0] - a[0]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[0] - a[0]); // twice its size, seen from above
    for (int z = std::max(ColumnAt(lowZ, 2), 0); z <= std::min(ColumnAt(highZ, 2), m_down - 1); ++z)
      for (int x = std::max(ColumnAt(lowX, 0), 0); x <= std::min(ColumnAt(highX, 0), m_across - 1); ++x) {
        Column& column = At(x, z);
        column.faces.push_back(static_cast<std::uint32_t>(i));
        if (std::fabs(normal[1]) < kLeastSlope || whole == 0)
          continue;
        // Not exactly the middle, because maps often have edges at round numbers
        const float px = m_low[0] + (static_cast<float>(x) + 0.4871f) * m_width, pz = m_low[2] + (static_cast<float>(z) + 0.5137f) * m_width;
        const float v = ((px - a[0]) * (c[2] - a[2]) - (pz - a[2]) * (c[0] - a[0])) / whole, w = ((b[0] - a[0]) * (pz - a[2]) - (b[2] - a[2]) * (px - a[0])) / whole;
        if (v >= 0 && w >= 0 && v + w <= 1)
          column.layers.push_back({a[1] + (b[1] - a[1]) * v + (c[1] - a[1]) * w, normal[1], face.bothSides, face.blocks});
      }
  }
}

bool Map::IsFree(const Column& column, float from, float to, bool isUp) const {
  return std::none_of(column.layers.begin(), column.layers.end(), [&](const Layer& layer) {
    return layer.blocks && layer.height > from && layer.height < to && (layer.bothSides || (layer.up < 0) == isUp);
  });
}

void Map::MakeNodes() {
  for (int z = 0; z < m_down; ++z)
    for (int x = 0; x < m_across; ++x) {
      Column& column = At(x, z);
      std::sort(column.layers.begin(), column.layers.end(), [](const Layer& a, const Layer& b) { return a.height < b.height; });
      column.first = static_cast<std::uint32_t>(m_nodes.size());
      for (std::size_t i = 0; i < column.layers.size(); ++i) {
        const Layer& layer = column.layers[i];
        if (layer.up < 0 && !layer.bothSides)
          continue;
        const auto above = std::find_if(column.layers.begin() + static_cast<std::ptrdiff_t>(i) + 1, column.layers.end(), [&](const Layer& one) { return one.height - layer.height > kSame; });
        if (layer.up < 0 && above != column.layers.end() && above->up > 0)
          continue; // both look away from here: this is inside of something, such as a hill with a bottom
        const Vector foot{m_low[0] + (static_cast<float>(x) + 0.5f) * m_width, layer.height, m_low[2] + (static_cast<float>(z) + 0.5f) * m_width};
        const bool isDeadly = foot[1] < m_terrain.lowest || std::any_of(m_terrain.deadly.begin(), m_terrain.deadly.end(), [&](const Box& box) {
          return foot[0] > box.low[0] && foot[0] < box.high[0] && foot[2] > box.low[2] && foot[2] < box.high[2] && foot[1] + 2 * kBody > box.low[1] && foot[1] < box.high[1];
        });
        const bool isDouble = i + 1 < column.layers.size() && column.layers[i + 1].height - layer.height < kSame && (column.layers[i + 1].up > 0 || column.layers[i + 1].bothSides);
        if (!isDeadly && !isDouble && IsFree(column, foot[1] + kSame, foot[1] + kHead, true) && IsFree(column, foot[1] + kSame, foot[1] + kHead, false))
          m_nodes.push_back({foot, std::fabs(layer.up) < kWalkable});
      }
      column.count = static_cast<std::uint32_t>(m_nodes.size()) - column.first;
    }
  m_areas.resize(m_nodes.size() + m_terrain.carriers.size());
  std::iota(m_areas.begin(), m_areas.end(), 0u);
  m_isEdge.resize(m_nodes.size());
}

std::uint32_t Map::AreaOf(std::uint32_t node) {
  while (m_areas[node] != node)
    node = m_areas[node] = m_areas[m_areas[node]];
  return node;
}

bool Map::IsClear(const Vector& from, const Vector& to) {
  const Vector way = to - from;
  const int steps = std::max(static_cast<int>(std::ceil(std::hypot(way[0], way[2]) / m_width * 1.5f)), 1);
  const Column* last = nullptr;
  for (int i = 0; i <= steps; ++i) {
    const Vector at = from + way * (static_cast<float>(i) / static_cast<float>(steps));
    const int x = ColumnAt(at[0], 0), z = ColumnAt(at[2], 2);
    if (!IsInside(x, z) || &At(x, z) == last)
      continue;
    last = &At(x, z);
    for (const std::uint32_t number : last->faces) {
      const GroundFace& face = m_terrain.faces[number];
      if (!face.blocks)
        continue;
      const auto& [a, b, c] = face.corners;
      const Vector normal = Cross(b - a, c - a);
      const float speed = Dot(way, normal);
      if (speed == 0 || (speed > 0 && !face.bothSides))
        continue;
      const float when = Dot(a - from, normal) / speed;
      if (when < 0 || when > 1)
        continue;
      const Vector point = from + way * when;
      const float ab = Dot(Cross(b - a, point - a), normal), bc = Dot(Cross(c - b, point - b), normal), ca = Dot(Cross(a - c, point - c), normal);
      if (ab >= 0 && bc >= 0 && ca >= 0)
        return false;
    }
  }
  return true;
}

// Up where he is, across, and down on the other side
bool Map::CanStep(const Column& a, const Node& from, const Column& b, const Node& to) {
  const float up = to.foot[1] - from.foot[1];
  if (up > (from.isSteep ? 0.0f : kHighestJump))
    return false;
  for (const float jump : {0.0f, 1.1f, 2.2f, 3.3f, kHighestJump}) {
    if (jump > 0 && from.isSteep)
      return false;
    const float height = from.foot[1] + jump + kBody;
    if (height < to.foot[1] + kSame)
      continue;
    if (!IsFree(a, from.foot[1] + kSame, height, true))
      return false; // higher is no better
    if (IsFree(b, to.foot[1] + kSame, height, false) && IsClear({from.foot[0], height, from.foot[2]}, {to.foot[0], height, to.foot[2]}))
      return true;
  }
  return false;
}

void Map::Walk() {
  std::vector<std::uint8_t> sides(m_nodes.size());
  for (int z = 0; z < m_down; ++z)
    for (int x = 0; x < m_across; ++x)
      for (const auto& [dx, dz] : {std::pair(1, 0), std::pair(0, 1)}) {
        if (!IsInside(x + dx, z + dz))
          continue;
        const Column &a = At(x, z), &b = At(x + dx, z + dz);
        for (std::uint32_t i = a.first; i < a.first + a.count; ++i)
          for (std::uint32_t j = b.first; j < b.first + b.count; ++j) {
            const bool there = CanStep(a, m_nodes[i], b, m_nodes[j]), back = CanStep(b, m_nodes[j], a, m_nodes[i]);
            if (there && back) {
              m_areas[AreaOf(i)] = AreaOf(j);
              ++sides[i];
              ++sides[j];
            } else if (there) {
              m_steps.emplace_back(i, j);
            } else if (back) {
              m_steps.emplace_back(j, i);
            }
          }
      }
  for (std::size_t i = 0; i < m_nodes.size(); ++i)
    m_isEdge[i] = sides[i] < 4 && !m_nodes[i].isSteep;
  for (const auto& [from, to] : m_steps)
    Lead(AreaOf(from), AreaOf(to));
}

template <typename Do> void Map::Near(const Vector& place, float reach, const Do& work) {
  for (int z = ColumnAt(place[2] - reach, 2); z <= ColumnAt(place[2] + reach, 2); ++z)
    for (int x = ColumnAt(place[0] - reach, 0); x <= ColumnAt(place[0] + reach, 0); ++x)
      if (IsInside(x, z))
        for (std::uint32_t i = At(x, z).first, end = i + At(x, z).count; i < end; ++i)
          if (const float away = std::hypot(m_nodes[i].foot[0] - place[0], m_nodes[i].foot[2] - place[2]); away <= reach)
            work(i, away);
}

void Map::Jump() {
  constexpr float kFartherDown = 0.4f, kMostDown = 10, kLessUp = 1.1f; // meters of width for each meter of height
  constexpr int kMostTries = 1500;                                    // for each two areas, so that this has an end
  std::map<std::pair<std::uint32_t, std::uint32_t>, int> tries;
  for (std::uint32_t i = 0; i < m_nodes.size(); ++i) {
    if (!m_isEdge[i])
      continue;
    const std::uint32_t from = AreaOf(i);
    const Vector foot = m_nodes[i].foot;
    Near(foot, kFarthestJump + kFartherDown * kMostDown, [&](std::uint32_t j, float away) {
      const std::uint32_t to = AreaOf(j);
      if (to == from || (!m_isEdge[j] && !m_nodes[j].isSteep) || m_known.contains({from, to}))
        return;
      const float up = m_nodes[j].foot[1] - foot[1];
      if (up > kHighestJump || away > kFarthestJump - (up > 0 ? up * kLessUp : std::max(up, -kMostDown) * kFartherDown) || ++tries[{from, to}] > kMostTries)
        return;
      for (const float above : {std::max(up, 0.0f) + kBody, std::max(up, 1.5f) + kBody}) {
        const Vector high{foot[0], foot[1] + above, foot[2]}, end{m_nodes[j].foot[0], foot[1] + above, m_nodes[j].foot[2]};
        const Column &a = At(ColumnAt(foot[0], 0), ColumnAt(foot[2], 2)), &b = At(ColumnAt(end[0], 0), ColumnAt(end[2], 2));
        if (IsFree(a, foot[1] + kSame, high[1], true) && IsFree(b, m_nodes[j].foot[1] + kSame, end[1], false) && IsClear(high, end))
          return Lead(from, to);
      }
    });
  }
}

void Map::Carry() {
  for (std::size_t c = 0; c < m_terrain.carriers.size(); ++c) {
    const Carrier& carrier = m_terrain.carriers[c];
    const auto self = static_cast<std::uint32_t>(m_nodes.size() + c);
    for (const Vector& place : carrier.places)
      Near(place, carrier.reach, [&](std::uint32_t i, float) {
        const float up = place[1] - m_nodes[i].foot[1];
        if (up <= carrier.under && !m_nodes[i].isSteep)
          Lead(AreaOf(i), self);
        if (-up <= carrier.above)
          Lead(self, AreaOf(i));
      });
  }
}

std::vector<bool> Map::Follow(const std::vector<std::vector<std::uint32_t>>& ways, std::uint32_t from) const {
  std::vector<bool> out(ways.size());
  std::vector<std::uint32_t> open{from};
  out[from] = true;
  while (!open.empty()) {
    const std::uint32_t at = open.back();
    open.pop_back();
    for (const std::uint32_t next : ways[at])
      if (!out[next]) {
        out[next] = true;
        open.push_back(next);
      }
  }
  return out;
}

Reach Map::Find() {
  Reach out;
  out.width = m_width;
  if (!m_columns.empty()) {
    Fill();
    MakeNodes();
  }
  std::uint32_t start = kNone;
  float nearest = 1e9f;
  Near(m_terrain.start, 2 * m_width, [&](std::uint32_t i, float away) {
    const float down = m_terrain.start[1] - m_nodes[i].foot[1];
    if (const float far = away + std::fabs(down); down > -1 && !m_nodes[i].isSteep && far < nearest) {
      nearest = far;
      start = i;
    }
  });
  out.hasStart = start != kNone;
  if (!out.hasStart)
    return out;
  Walk();
  Jump();
  Carry();
  std::vector<std::vector<std::uint32_t>> ways(m_areas.size()), back(m_areas.size());
  for (const auto& [from, to] : m_ways) {
    ways[from].push_back(to);
    back[to].push_back(from);
  }
  const auto there = Follow(ways, AreaOf(start)), home = Follow(back, AreaOf(start));

  // Areas that lead to each other are one trap.
  std::vector<std::uint32_t> groups(m_areas.size());
  std::iota(groups.begin(), groups.end(), 0u);
  const auto groupOf = [&](std::uint32_t area) {
    while (groups[area] != area)
      area = groups[area] = groups[groups[area]];
    return area;
  };
  const auto isLost = [&](std::uint32_t area) { return there[area] && !home[area]; };
  for (const auto& [from, to] : m_ways)
    if (isLost(from) && isLost(to))
      groups[groupOf(from)] = groupOf(to);
  std::map<std::uint32_t, Reach::Trap> traps;
  for (std::uint32_t i = 0; i < m_nodes.size(); ++i)
    if (!m_nodes[i].isSteep && isLost(AreaOf(i)))
      traps[groupOf(AreaOf(i))].places.push_back(m_nodes[i].foot);
  constexpr float kLeastArea = 1.5f; // square meters. Smaller ones are mostly mistakes of this estimate
  for (auto& [group, trap] : traps) {
    trap.area = static_cast<float>(trap.places.size()) * m_width * m_width;
    if (trap.area < kLeastArea)
      continue;
    Vector sum{};
    for (const Vector& place : trap.places)
      sum = sum + place * (1 / static_cast<float>(trap.places.size()));
    trap.middle = *std::min_element(trap.places.begin(), trap.places.end(), [&](const Vector& a, const Vector& b) { return Length(a - sum) < Length(b - sum); });
    out.traps.push_back(std::move(trap));
  }
  std::sort(out.traps.begin(), out.traps.end(), [](const auto& a, const auto& b) { return a.area > b.area; });

  constexpr float kAside = 3, kAbove = 5, kBelow = 1.5f; // of the ground where he stands
  for (const auto& [key, place] : m_terrain.wanted) {
    bool isReached = false;
    Near(place, std::max(kAside, 2 * m_width), [&, &at = place](std::uint32_t i, float) {
      const float up = at[1] - m_nodes[i].foot[1];
      if (!isReached && there[AreaOf(i)] && up > -kBelow && up < kAbove)
        isReached = IsFree(At(ColumnAt(m_nodes[i].foot[0], 0), ColumnAt(m_nodes[i].foot[2], 2)), m_nodes[i].foot[1] + kSame, at[1] - kSame, true);
    });
    for (std::size_t c = 0; !isReached && c < m_terrain.carriers.size(); ++c)
      isReached = there[m_nodes.size() + c] && std::any_of(m_terrain.carriers[c].places.begin(), m_terrain.carriers[c].places.end(), [&, &at = place](const Vector& one) {
        return std::hypot(one[0] - at[0], one[2] - at[2]) < m_terrain.carriers[c].reach + kAside && at[1] - one[1] > -m_terrain.carriers[c].under && at[1] - one[1] < kAbove;
      });
    if (!isReached)
      out.unreached.push_back(key);
  }
  return out;
}

} // namespace

Reach FindReach(const Terrain& terrain) { return Map(terrain).Find(); }

} // namespace vexxed::editor
