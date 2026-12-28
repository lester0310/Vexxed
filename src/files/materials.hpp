// Reader for the materials that all of the game's models share.
//
// They are in a group MTRL inside FILE > MESH, all numbers big-endian:
//   TXTR  the name of a texture on the developers' computer
//   TXST  how to use a texture, and how it moves
//   RNST  a list of TXST
//   MTRL  a material: s32 flags, f32 opacity, s32 blending, s32 count, u32 number of its RNST
// The rules follow material_manager.cpp (movement: CUVModifier::Update) of Vexx Decompiled.
#pragma once

#include "part_file.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct MaterialPlanCache; // see video/material.cpp

struct MaterialSet {
  // One use of a texture. Most materials have several: a picture, baked light, a reflection and so on.
  // material_steps.hpp puts them together.
  struct Layer {
    // What the layer does. Other values exist: see render_stage.cpp of Vexx Decompiled.
    enum Kind : std::uint32_t { kPicture = 1, kPicture2 = 2, kLight = 3, kMask = 4, kMask2 = 5, kReflection = 6,
                                kReflection2 = 7, kDetail = 10, kDetail2 = 11, kShinyPicture = 15, kReflection3 = 19,
                                kGlow = 20, kGlow2 = 21 };
    int texture = -1; // number in `textureNames`, or -1
    int coordinates = 0; // which of the two sets of texture coordinates: 0 or 1
    std::uint32_t kind = kPicture;
    float opacity = 1;
    float scaleU = 1, scaleV = 1;
    float moveU = 0; // more movement, that the game decides

    // How the texture moves by itself, again and again
    enum class Motion : std::uint32_t { None = 0, Forward = 1, Backward = 2, ThereAndBack = 3, Wave = 4 };
    Motion motion = Motion::None;
    std::array<float, 2> periods{}; // seconds; 0: does not move in this direction
    float amplitude = 1, offset = 0;

    // How far it has moved, before the scale
    std::array<float, 2> Move(float seconds) const;
  };
  enum class Blending { Solid = 0, Holes = 1, Transparent = 2 };
  struct Material {
    bool twoSided = false;
    Blending blending = Blending::Solid;
    std::vector<Layer> layers;
    bool blendedFilm = false; // flag 128: blend adjacent frames of an animated texture
    bool ownTimer = false;    // flag 256: uses its own animation timer
    float opacity = 1;        // MTRL offset 4: material alpha (CBaseMaterial::Load / CPS2Material::Activate)
    mutable std::shared_ptr<MaterialPlanCache> planCache{};

    // The layers that a program such as Blender can show too: the picture itself, and what glows. The number of the layer, or nothing.
    // Both are the same layer if the material only glows.
    std::optional<std::size_t> MainPicture() const;
    std::optional<std::size_t> Glow() const;
  };

  std::vector<std::string> textureNames; // as in the archive
  std::vector<Material> materials;
};

// Returns false if the data is not valid. A model without materials is valid.
bool ReadMaterials(const std::vector<Part>& parts, MaterialSet& set);

// Checks that the commands for the graphics chip hold only triangle strips and triangles with this vertex format, and
// that every number in them is smaller than the limit of its list. The chip reads whatever they say.
bool CheckStrips(const std::vector<std::uint8_t>& commands, int vertexFormat, const std::size_t* limits, std::size_t lists);

} // namespace vexxed
