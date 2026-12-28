// What MoviePlayer plays: the pictures and the sound of a movie, from one of two readers. THP, the movies of the GameCube, is
// read by movie_file.hpp. Those of the PlayStation 2 (.pss) and Xbox (.xmv) are read with FFmpeg, if Vexxed is built with it.
#pragma once

#include "movies/movie_file.hpp"
#include "movies/movie_picture.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class MovieSource {
public:
  virtual ~MovieSource() = default;

  // Where the number of pictures is not known in advance, it is very large until the last one has been read.
  const MovieFile::Info& About() const { return m_info; }
  virtual bool HasNext() const = 0;
  // The next picture, in a form that only Show understands. Adds the sound that comes with it to `sound`, always as left and
  // right; null: it is not wanted. Returns nothing after the last one, or with a message in `error` if the data is damaged.
  virtual std::optional<std::vector<std::uint8_t>> ReadNext(std::uint32_t track, std::vector<std::int16_t>* sound, std::string& error) = 0;
  // Writes the picture into `out`, ready for GX.
  virtual bool Show(const std::vector<std::uint8_t>& picture, Texture& out, std::string& error) = 0;

protected:
  MovieFile::Info m_info;
};

std::unique_ptr<MovieSource> OpenThp(MovieFile file);
// A .pss or .xmv movie. Returns nothing, and a message in `error`, if it cannot be played.
std::unique_ptr<MovieSource> OpenFfmpegMovie(TreeArchive::Reader read, std::uint32_t size, bool isPlayStation2, std::string& error);

} // namespace vexxed
