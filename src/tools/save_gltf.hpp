// Builds one GLB for a model, character or level. The caller chooses how to publish the complete file.
#pragma once

#include "files/game_files.hpp"
#include "gltf.hpp"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace vexxed {

struct GltfResult {
  std::vector<std::uint8_t> bytes;
  std::string error; // empty on success
  bool cancelled = false;
  std::vector<std::string> warnings{};
};

struct GltfCallbacks {
  GltfProgress progress;
  std::function<void(const std::string&)> warning; // missing pictures or objects
  std::function<void(const std::string&)> info; // selected clips and level counts
};

// Only the checked, full animation names, in disc name order. No file is touched on failure or cancellation.
GltfResult ExportGltf(GameFiles& files, const std::string& wanted, const std::set<std::string>& animations = {},
                      const GltfCallbacks& callbacks = {});

// The command line also accepts substrings and prints the results as it goes.
int SaveGltf(GameFiles& files, const std::string& wanted, const char* path, const std::vector<std::string>& texts,
             const std::function<std::set<std::string>()>& findAnimations);

} // namespace vexxed
