// A surface of water with waves: the objects with the code "Water", of which the game has five.
//
// Their file has a flat square, of which only the material is used. The surface is made of patches, and each shows the whole picture. All patches have
// the same waves, so that they fit together. It is only a picture: what floats, sinks or swims does not feel these waves.
// The rules follow WaterActor.cpp, WaterMeshBaseResource.cpp and WaterMeshResource.cpp of Vexx Decompiled.
#pragma once

#include "files/model.hpp"
#include "files/vector.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <random>
#include <vector>

namespace vexxed {

class WaterSurface {
public:
  struct Settings {
    float tesselation = 0; // 16 for each patch along the longer side, and one more
    float viscosity = 0;   // the speed of the waves
    float height = 0;      // `Perturbation`: of the waves, as a part of the size of the object
  };

  // `sizeX`, `sizeZ`: of the object. `isWater`: whether a patch is there, by the place of its middle inside of the object.
  WaterSurface(const Settings& settings, float sizeX, float sizeZ, const std::function<bool(const Vector&)>& isWater, std::minstd_rand& random);

  // Replaces the shape of the model, but not its materials.
  void Build(Model& model) const;
  // Moves the waves in a model that Build has made.
  void Move(Model& model, float seconds) const;

  std::size_t Patches() const { return m_patches.size(); }

private:
  static constexpr std::size_t kCells = 16, kSide = kCells + 1; // of a patch
  Settings m_settings;
  float m_stepX = 1, m_stepZ = 1;                  // the size of a patch
  std::vector<std::array<float, 2>> m_patches;     // their corners
  std::array<float, kCells / 2 * kCells / 2> m_phases{}; // of every second point, from 0 to 1
};

} // namespace vexxed
