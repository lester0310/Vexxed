// Reader for the game's movies (.thp), which lie on the disc itself, in Data/Videos.
//
// All numbers are big-endian. The header:
//   0x00 "THP", 0   0x04 u32 version: 0x11000                0x08 u32 size of the largest picture with its sound
//   0x0C u32 most samples of sound with a picture            0x10 float pictures a second
//   0x14 u32 number of pictures   0x18 u32 size of the first 0x1C u32 size of all of them
//   0x20 u32 where the parts are described                   0x24 u32 where a table with the places of the pictures is, or 0
//   0x28 u32 where the first picture is                      0x2C u32 where the last one is
// The parts: u32 how many, u8[16] their kinds: 0 pictures, 1 sound, 0xFF none. Then for each of them
//   pictures: u32 width, u32 height, u32 kind (0: normal)
//   sound:    u32 channels, u32 samples a second, u32 samples of one channel, u32 tracks (languages)
// Each picture, one after the other:
//   u32 size of the next one, u32 size of the one before, u32 size of its pixels, u32 size of its sound for one track,
//   the pixels (movie_picture.hpp), then the sound of each track:
//   u32 size of one channel, u32 samples, s16 coefficients[2][16], s16 the last two samples before it, for both channels,
//   then the channels. 14 samples are 8 bytes: one with the scale and the number of the coefficients, 7 with 4 bits a sample.
// Publicly documented as the THP format of the GameCube. How the game uses it is in docs/notes/movies.md.
#pragma once

#include "files/tree_archive.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vexxed {

class MovieFile {
public:
  struct Info {
    std::uint16_t width = 0, height = 0;
    float picturesPerSecond = 0;
    std::uint32_t pictures = 0;
    // Without sound, there are no channels.
    std::uint32_t channels = 0, rate = 0, samples = 0, tracks = 0;

    float Seconds() const { return static_cast<float>(pictures) / picturesPerSecond; }
  };
  struct Part { // one picture and the sound that belongs to it
    std::vector<std::uint8_t> pixels;            // for MoviePictureDecoder
    std::vector<std::vector<std::uint8_t>> sound; // for each track, for DecodeMovieSound
  };

  // Returns nothing, and a message in `error`, if it is not a movie that Vexxed can play. `size`: of the file
  static std::optional<MovieFile> Open(TreeArchive::Reader read, std::uint32_t size, std::string& error);

  const Info& About() const { return m_info; }
  bool HasNext() const { return m_number < m_info.pictures; }
  // Reads the next picture. Returns nothing, and a message in `error`, after the last one or if it is damaged.
  std::optional<Part> ReadNext(std::string& error);

private:
  MovieFile(TreeArchive::Reader read, std::uint32_t size) : m_read(std::move(read)), m_size(size) {}

  TreeArchive::Reader m_read;
  std::uint32_t m_size;
  Info m_info;
  std::uint32_t m_largest = 0;              // the header promises that no picture needs more
  std::uint32_t m_number = 0;               // of the next picture
  std::uint32_t m_place = 0, m_length = 0;  // of the next picture
  std::vector<std::uint8_t> m_memory;
};

// Adds the sound of one track to `samples`, always as left and right. Returns false, and a message in `error`, if the data
// is not valid.
bool DecodeMovieSound(const std::vector<std::uint8_t>& data, std::uint32_t channels, std::vector<std::int16_t>& samples, std::string& error);

} // namespace vexxed
