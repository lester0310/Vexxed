// A map that somebody made in another program (.glb): its triangles, for the collision, and the files that the game gets from it.
#pragma once

#include "files/level.hpp" // Matrix
#include "files/vector.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <set>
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
  static std::shared_ptr<const MapFile> Parse(std::vector<std::uint8_t> file, const std::filesystem::path& folder, std::string& error);

  // The same map at `place`, with its pictures inside. A model can only have so many triangles, so a large map becomes several files.
  // Returns nothing if one of its pictures is missing or damaged.
  // `clear`: the names of materials where white becomes see-through
  std::vector<std::vector<std::uint8_t>> Write(const Matrix& place, std::string& error, std::size_t mostTriangles = kMostTriangles, const std::set<std::string>& clear = {}) const;
  // Those whose picture has no opacity of its own, but a part that is white. Maps from old games often have fences and leaves like that.
  std::vector<std::string> FindWhite() const;
  static constexpr std::size_t kMostTriangles = 40'000; // kMostGlbTriangles of glb_loader.hpp
};

// Where a file is that a project names. A project that came from somewhere else can have it beside itself.
std::filesystem::path FindMapFile(const std::string& name, const std::filesystem::path& beside);

// Names of materials as one text, and back
std::string WriteNames(const std::set<std::string>& names);
std::set<std::string> ReadNames(const std::string& text);

} // namespace vexxed::editor
