// A map that somebody made in another program (.glb): its triangles, for the collision, and the files that the game gets from it.
#pragma once

#include "files/level.hpp" // Matrix
#include "files/vector.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace vexxed::editor {

struct MapFile {
  struct Face {
    std::array<Vector, 3> corners; // as the file has them
    std::uint32_t material = 0;    // in `materials`
  };
  std::vector<Face> faces;
  std::vector<std::string> materials;
  Vector low{}, high{};
  std::vector<std::uint8_t> file;
  std::filesystem::path folder; // of the pictures that are not inside the file

  // Returns null, and a message in `error`, if it cannot be used.
  static std::shared_ptr<const MapFile> Open(const std::filesystem::path& path, std::string& error);

  // The same map at `place`, with its pictures inside. A model can only have so many triangles, so a large map becomes several files.
  // Returns nothing if one of its pictures is missing or damaged.
  std::vector<std::vector<std::uint8_t>> Write(const Matrix& place, std::string& error, std::size_t mostTriangles = kMostTriangles) const;
  static constexpr std::size_t kMostTriangles = 40'000; // kMostGlbTriangles of glb_loader.hpp
};

} // namespace vexxed::editor
