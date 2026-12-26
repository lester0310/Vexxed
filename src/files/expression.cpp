#include "expression.hpp"

#include "bit_curve.hpp"
#include "part_file.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {
namespace {

// Reads numbers one after the other. After a read past the end, `good` is false and all numbers are 0.
class Reader {
public:
  explicit Reader(const Part* part) : m_at(part ? part->data : nullptr), m_left(part ? part->size : 0) {}

  std::uint16_t U16() {
    const std::uint8_t* p = Take(2);
    return p ? Big16(p) : std::uint16_t{0};
  }
  std::uint32_t U32() {
    const std::uint8_t* p = Take(4);
    return p ? Big32(p) : 0;
  }
  float Float() { return std::bit_cast<float>(U32()); }
  const std::uint8_t* Take(std::size_t size) {
    if (size > m_left) {
      good = false;
      m_left = 0;
      return nullptr;
    }
    const std::uint8_t* p = m_at;
    m_at += size;
    m_left -= size;
    return p;
  }
  // A number of items that are at least `size` bytes each. 0 if there cannot be so many.
  std::size_t Count(std::size_t count, std::size_t size) {
    if (count > m_left / size)
      good = false;
    return good ? count : 0;
  }
  bool AtEnd() const { return good && m_left == 0; }

  bool good = true;

private:
  const std::uint8_t* m_at;
  std::size_t m_left;
};

struct Range {
  std::size_t count = 0;
  std::size_t first = 0;
  bool Fits(std::size_t size) const { return first <= size && count <= size - first; }
};

// The vertices of each group. Character::vertices has them in the same order.
bool ReadGroups(Reader reader, std::vector<Range>& groups) {
  std::size_t first = 0;
  reader.U32();
  for (std::size_t boneCount = 1; boneCount <= 3; ++boneCount) {
    const std::size_t count = reader.Count(reader.U16(), boneCount * 4 + 4);
    if (count == 0)
      continue;
    for (std::size_t i = 0; i < count; ++i) {
      reader.Take(boneCount * 2);
      Range& group = groups.emplace_back();
      group.first = first;
      for (std::size_t bone = 0; bone < boneCount; ++bone)
        group.count += reader.U16();
      first += group.count;
      reader.U32();
    }
    const std::size_t vertexSize = boneCount == 1 ? 24 : 32;
    reader.Take(reader.Count(reader.U16(), vertexSize) * vertexSize);
  }
  return reader.good;
}

int FindMorph(const std::vector<Part>& parts) {
  const Part* found = parts.size() > 1 ? FindPart(parts, 1, "MORP") : nullptr;
  return found ? static_cast<int>(found - parts.data()) : -1;
}

} // namespace

bool ExpressionTargets::HasTargets(const std::vector<std::uint8_t>& model) {
  std::string error;
  const auto parts = ParseParts(model, error);
  return parts && FindMorph(*parts) >= 0;
}

std::optional<ExpressionTargets> ExpressionTargets::Parse(const std::vector<std::uint8_t>& model, std::string& error) {
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  const auto parts = ParseParts(model, error);
  if (!parts)
    return std::nullopt;
  const int morph = FindMorph(*parts);
  if (morph < 0)
    return fail("the model has no targets for expressions");

  std::vector<Range> groups;
  if (!ReadGroups(Reader(FindPart(*parts, 1, "OPS")), groups))
    return fail("the model has a damaged list of vertices");

  Reader reader(FindPart(*parts, morph, "TGTS"));
  const std::size_t targetCount = reader.U32();
  std::vector<std::size_t> groupOfSet(reader.Count(reader.U32(), 2));
  for (std::size_t& group : groupOfSet)
    group = reader.U16();
  std::vector<Range> ranges(reader.Count(reader.U32(), 4));
  for (Range& range : ranges) {
    range.count = reader.U16();
    range.first = reader.U16();
  }
  std::vector<std::size_t> rangeOfTarget(reader.Count(targetCount, 2));
  for (std::size_t& range : rangeOfTarget)
    range = reader.U16();
  if (!reader.AtEnd())
    return fail("the list of the targets is damaged");

  Reader data(FindPart(*parts, morph, "TDAT"));
  if (data.Float() != 1.3f)
    return fail("the targets have an unknown version");
  std::vector<Vector> points(data.Count(data.U16(), 16));
  for (Vector& point : points) {
    for (float& value : point) {
      value = data.Float();
      if (!std::isfinite(value))
        return fail("a target has an impossible number");
    }
    data.U32();
  }
  std::vector<Range> sets(data.Count(data.U16(), 8));
  for (Range& set : sets) {
    set.count = data.U16();
    data.U16();
    set.first = data.U32();
  }
  data.Take(targetCount * 8);
  if (!data.AtEnd() || sets.size() != groupOfSet.size())
    return fail("the points of the targets are damaged");

  // Only a damaged file uses a set for more than one target, so this also limits the memory.
  std::vector<bool> used(sets.size());
  ExpressionTargets result;
  result.targets.resize(targetCount);
  for (std::size_t target = 0; target < targetCount; ++target) {
    if (rangeOfTarget[target] >= ranges.size() || !ranges[rangeOfTarget[target]].Fits(sets.size()))
      return fail("a target has no sets");
    const Range& range = ranges[rangeOfTarget[target]];
    for (std::size_t i = range.first; i < range.first + range.count; ++i) {
      if (used[i] || !sets[i].Fits(points.size()) || groupOfSet[i] >= groups.size() || groups[groupOfSet[i]].count != sets[i].count)
        return fail("a target does not fit the vertices of the model");
      used[i] = true;
      for (std::size_t point = 0; point < sets[i].count; ++point) {
        const Vector& move = points[sets[i].first + point];
        if (move != Vector{})
          result.targets[target].push_back({static_cast<std::uint32_t>(groups[groupOfSet[i]].first + point), move});
      }
    }
  }
  return result;
}

bool Expression::IsExpression(const std::vector<std::uint8_t>& file) {
  std::string error;
  const auto parts = ParseParts(file, error);
  return parts && !parts->empty() && (*parts)[0].name == "STRM" && FindPart(*parts, 0, "SUBS");
}

std::optional<Expression> Expression::Parse(const std::vector<std::uint8_t>& file, std::string& error) {
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  const auto parts = ParseParts(file, error);
  if (!parts)
    return std::nullopt;
  if (parts->empty() || (*parts)[0].name != "STRM")
    return fail("this is not a facial expression");

  Reader head(FindPart(*parts, 0, "HDR"));
  const float version = head.Float();
  const std::uint32_t platform = head.U32();
  Expression result;
  result.modelTargets = head.U16();
  result.frames = head.U16();
  head.Float();
  const std::uint32_t speed = head.U32();
  const std::uint32_t format = head.U32();
  const std::size_t curves = head.U32();
  if (!head.AtEnd())
    return fail("the expression is incomplete");
  if (version != 1.1f || platform != 0 || format != 1)
    return fail("the expression has an unknown format");
  if (result.modelTargets == 0 || result.modelTargets > 0x7FFF || result.frames == 0 || result.frames > 0x7FFF || speed == 0 ||
      speed > 1000 || curves == 0 || curves > result.modelTargets)
    return fail("the expression has impossible values");
  result.framesPerSecond = static_cast<int>(speed);

  Reader names(FindPart(*parts, 0, "SUBS"));
  for (std::size_t i = 0; i < curves; ++i)
    result.targets.push_back(names.U32());
  if (!names.AtEnd() ||
      std::any_of(result.targets.begin(), result.targets.end(), [&](std::size_t target) { return target >= result.modelTargets; }))
    return fail("the expression has a damaged list of targets");

  Reader data(FindPart(*parts, 0, "CMPR"));
  const std::size_t blockFrames = data.U16();
  const std::size_t blocks = data.U16();
  const float step = data.Float();
  const std::size_t size = data.U32();
  const std::uint8_t* const packed = data.Take(size);
  std::vector<std::size_t> starts(data.Count(data.U32(), 4));
  for (std::size_t& start : starts)
    start = data.U32();
  if (!data.AtEnd() || blockFrames == 0 || !(step > 0 && step < 1) || blocks != (result.frames + blockFrames - 1) / blockFrames ||
      starts.size() != blocks + 1)
    return fail("the expression has damaged blocks");
  // Each curve has at least one bit for each frame, so this also limits the memory.
  if (curves * result.frames > size * 8)
    return fail("the expression is cut off");

  result.strengths.resize(curves * result.frames);
  for (std::size_t block = 0; block < blocks; ++block) {
    if (starts[block] > starts[block + 1] || starts[block + 1] > size)
      return fail("the expression has damaged blocks");
    BitReader bits(packed + starts[block], starts[block + 1] - starts[block]);
    const std::size_t firstFrame = block * blockFrames;
    std::vector<std::int16_t> values(std::min(blockFrames, result.frames - firstFrame));
    for (std::size_t curve = 0; curve < curves; ++curve) {
      if (!ReadCurve(bits, values))
        return fail("the expression has damaged blocks");
      for (std::size_t frame = 0; frame < values.size(); ++frame)
        result.strengths[(firstFrame + frame) * curves + curve] = step * values[frame];
    }
    // What is left can only fill up the last byte. Anything else means that the block was not understood.
    if (bits.Left() >= 8)
      return fail("the expression has damaged blocks");
  }
  return result;
}

} // namespace vexxed
