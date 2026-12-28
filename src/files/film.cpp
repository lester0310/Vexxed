#include "film.hpp"

#include "part_file.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace vexxed {

std::optional<FilmList> FilmList::Parse(const std::vector<std::uint8_t>& file, std::string& error) {
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  const auto parts = ParseParts(file, error);
  if (!parts)
    return std::nullopt;
  const auto part = std::find_if(parts->begin(), parts->end(), [](const Part& p) { return p.name == "ATXT"; });
  constexpr std::size_t kHeader = 12;
  if (part == parts->end() || part->size < kHeader)
    return fail("this file does not list the pictures of a moving texture");
  constexpr std::uint32_t kAgainAndAgain = 2;
  constexpr std::uint32_t kMostPictures = 1000;
  FilmList list;
  list.picturesPerSecond = BigFloat(part->data);
  if (!(list.picturesPerSecond > 0 && list.picturesPerSecond <= 1000) || Big32(part->data + 4) != kAgainAndAgain)
    return fail("the moving texture plays in an unknown way");
  const std::uint32_t count = Big32(part->data + 8);
  if (count == 0 || count > kMostPictures)
    return fail("the moving texture has an impossible number of pictures");
  std::size_t at = kHeader;
  for (std::uint32_t i = 0; i <= count; ++i) { // the first text is the name of the list itself
    if (part->size - at < 4 || Big32(part->data + at) > part->size - at - 4)
      return fail("the list of the moving texture is cut off");
    const std::size_t size = Big32(part->data + at);
    if (i > 0) {
      list.names.push_back(NameOnDisc(part->data + at + 4, size));
      if (list.names.back().empty())
        return fail("the moving texture names an impossible file");
    }
    at += 4 + size;
  }
  return list;
}

Film::FrameInfo Film::FrameAt(float seconds, bool blend, std::uint32_t flags) const {
  if (pictures.size() <= 1 || picturesPerSecond <= 0)
    return {0, 0, 0, false};
  const auto count = static_cast<float>(pictures.size());
  const float duration = count / picturesPerSecond;
  const auto eval = [&](float t) -> float {
    float p = std::max(t, 0.0f) / duration;
    const bool reverse = (flags & 1) != 0, loop = (flags & 2) != 0, pingPong = (flags & 4) != 0;
    if (pingPong) {
      const float cycle = loop ? std::fmod(p, 2.0f) : std::min(p, 2.0f);
      p = cycle <= 1.0f ? cycle : 2.0f - cycle;
    } else if (loop) {
      p = std::fmod(p, 1.0f);
    } else {
      p = std::min(p, 1.0f);
    }
    if (reverse)
      p = 1.0f - p;
    return std::clamp(p, 0.0f, 1.0f);
  };
  const float pos = eval(seconds);
  const std::size_t last = pictures.size() - 1;
  const auto clampIndex = [&](float p) { return std::min(static_cast<std::size_t>(p * count), last); };
  std::size_t first = clampIndex(pos);
  if (!blend)
    return {first, first, 0, false};
  const float nextPos = eval(seconds + 1.0f / picturesPerSecond);
  std::size_t next = clampIndex(nextPos);
  const float raw = pos * count;
  const float fraction = raw - std::floor(raw);
  if ((flags & 4) != 0) {
    if (!((flags & 1) != 0 && pos > nextPos) && nextPos > pos)
      std::swap(first, next);
  } else if ((flags & 1) != 0) {
    std::swap(first, next);
  }
  return {first, next, fraction, true};
}

const Texture& Film::At(float seconds) const { return pictures[FrameAt(seconds).first]; }

} // namespace vexxed
