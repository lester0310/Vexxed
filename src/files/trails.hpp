// Reader for the trails behind fast things ("swooshes"): data\swooshes\swooshes.swh, one plain text file with all of them.
//
//   *SWOOSH = "name" { *VERTS = 2  *TEXTURE_NAME = "a.tga"  *SIDE_COLOR_START[ 8 ] = { 65535, 0, ... }  ... }
//
// The names follow swoosh_definition.cpp of Vexx Decompiled. docs/notes/particles.md tells what the values do.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct TrailSettings {
  enum class Shape { Tube, Ribbon };
  enum class Blend { Normal, Add, Subtract };
  enum class Stretch { Whole, Width, Pieces }; // the texture: over all of the trail, always equally wide, or by the number of pieces
  enum class Side { Both, Right, Left };       // of the way, where a ribbon that does not face the camera lies

  std::string name;
  Shape shape = Shape::Tube;
  int corners = 3; // of the cross section
  // Meters, for the newest and the oldest part
  float startSize = 1, endSize = 1;
  float opacity = 1; // only with `fades`
  bool fades = false; // all of it ends after `lifetime` seconds, and fades during the last `fadeOut` of them
  float fadeOut = 1, lifetime = 1;
  float partFadeOut = 0.7f, partLifetime = 1; // the same for each part
  bool hasTexture = true;
  std::string texture;
  int pictures = 1;
  float picturesPerSecond = 60;
  bool startsAnywhere = false; // with any of the pictures
  Stretch stretch = Stretch::Whole;
  float textureWidth = 1; // meters, for Stretch::Width
  float tiles = 1;        // for the others
  Blend blend = Blend::Add;
  bool usesColors = false, usesOpacities = false;
  std::array<std::array<std::uint8_t, 4>, 8> startColors{}, endColors{}; // red, green, blue, opacity of each corner
  bool turns = false;  // with its source
  bool scales = false; // the same
  float samplesPerSecond = 20;
  bool isSmooth = false;
  bool facesCamera = false; // only for a ribbon with 2 corners
  Side side = Side::Both;
  std::string hotPoint; // if not empty: the ribbon is between the source and this point of its object

  // All trails of the file. Returns nothing, and a message in `error`, if it is not valid.
  static std::optional<std::vector<TrailSettings>> Parse(const std::vector<std::uint8_t>& file, std::string& error);
};

constexpr char kTrailFile[] = "data\\swooshes\\swooshes.swh";

} // namespace vexxed
