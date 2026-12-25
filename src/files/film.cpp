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

const Texture& Film::At(float seconds) const {
  const auto count = static_cast<float>(pictures.size());
  const float number = std::fmod(std::max(seconds, 0.0f) * picturesPerSecond, count);
  return pictures[std::min(static_cast<std::size_t>(number), pictures.size() - 1)];
}

} // namespace vexxed
