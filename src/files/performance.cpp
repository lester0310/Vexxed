#include "performance.hpp"

#include "compiled_text.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace vexxed {
namespace {

// GetSnapShot
std::vector<Performance::Moment> ReadMoments(const std::string& stream, float meters, float radians) {
  std::vector<Performance::Moment> out;
  std::array<float, 6> values{}; // the position and three angles
  int mode = 0;
  std::size_t at = 0;
  const auto byte = [&]() -> std::uint8_t { return at < stream.size() ? static_cast<std::uint8_t>(stream[at++]) : (++at, std::uint8_t{0}); };
  while (at < stream.size()) {
    constexpr std::uint8_t kHasMore = 1, kKind = 0xC0, kChanges = 0, kValues = 0x40, kMode = 0x40;
    const std::uint8_t first = byte(), second = (first & kHasMore) != 0 ? byte() : std::uint8_t{0};
    if ((first & kKind) != kChanges && (first & kKind) != kValues)
      break;
    for (std::size_t i = 0; i < values.size(); ++i) {
      if (i < 5 ? (first & (32 >> i)) == 0 : (second & 128) == 0)
        continue;
      if ((first & kKind) == kChanges) {
        values[i] += static_cast<float>(static_cast<std::int8_t>(byte())) * (i < 3 ? meters : radians);
      } else {
        std::uint32_t bits = 0;
        for (int j = 0; j < 4; ++j)
          bits = bits << 8 | byte();
        values[i] = std::bit_cast<float>(bits);
      }
    }
    if ((second & kMode) != 0)
      mode = byte();
    if (at > stream.size() || !std::all_of(values.begin(), values.end(), [](float value) { return std::isfinite(value); }))
      break;
    out.push_back({{values[0], values[1], values[2]}, values[4], mode});
  }
  return out;
}

} // namespace

std::optional<Performance> Performance::Parse(std::vector<std::uint8_t> file, std::string& error) {
  constexpr std::array<std::uint8_t, 4> kFront = {1, 'p', 'g', 'f'};
  file.insert(file.begin(), kFront.begin(), kFront.end());
  const auto parts = ParseCompiledText(file, error);
  if (!parts)
    return std::nullopt;
  const auto part = std::find_if(parts->begin(), parts->end(), [](const TextPart& one) { return one.name == "performance"; });
  const TextPart* const stream = part == parts->end() ? nullptr : part->Find("stream");
  if (!stream) {
    error = "this is not a performance";
    return std::nullopt;
  }
  const auto number = [&](const char* name, float usual) {
    const TextPart* const one = part->Find(name);
    const float value = one ? static_cast<float>(one->Number(usual)) : usual;
    return std::isfinite(value) ? value : usual;
  };
  Performance out;
  out.performer = part->text;
  out.start = std::max(number("start", 0), 0.0f);
  out.sample = std::max(number("sample", out.sample), 0.001f);
  out.rate = std::max(number("rate", 1), 0.001f);
  out.moments = ReadMoments(stream->text, number("meters", 0.01f), number("degrees", 1) * 3.14159265f / 180);
  if (out.moments.empty()) {
    error = "the performance is empty";
    return std::nullopt;
  }
  return out;
}

Performance::Moment Performance::At(float seconds) const {
  const float place = std::clamp((seconds - start) * rate / sample, 0.0f, static_cast<float>(moments.size() - 1));
  const auto number = static_cast<std::size_t>(place);
  if (number + 1 >= moments.size())
    return moments.back();
  const Moment &from = moments[number], &to = moments[number + 1];
  const float part = place - static_cast<float>(number);
  if (part == 0)
    return from;
  Moment out = to;
  for (std::size_t i = 0; i < 3; ++i)
    out.position[i] = from.position[i] + (to.position[i] - from.position[i]) * part;
  out.yaw = from.yaw + std::remainder(to.yaw - from.yaw, 2 * 3.14159265f) * part;
  return out;
}

} // namespace vexxed
