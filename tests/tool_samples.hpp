// Small files for the catalog and exporter. All data is made in memory.
#pragma once

#include "files/game_files.hpp"
#include "part_builder.hpp"

#include <cstring>
#include <utility>

namespace samples {

inline Bytes Join(std::initializer_list<Bytes> parts) {
  Bytes result;
  for (const auto& part : parts)
    result.insert(result.end(), part.begin(), part.end());
  return result;
}

// One triangle, one bone, one material without pictures.
inline Bytes Character() {
  Builder b;
  const auto mesh = b.Add(b.Add(0xFFFFFFFFu, "FILE"), "MESH");
  b.Add(mesh, "TYPE", Data(2u));
  const auto skeleton = b.Add(mesh, "SKEL");
  b.Add(skeleton, "HDR", Data(1u));
  b.Add(skeleton, "BONE", Join({Bytes(40), Data(1.0f, 0xFFFF0000u, 0xFFFFFFFFu)}));
  const auto materials = b.Add(mesh, "MTRL");
  b.Add(materials, "RNST", Data(0u, 0u, 0u));
  b.Add(materials, "MTRL", Data(0u, 1.0f, 0u, 1u, 0u));
  b.Add(mesh, "VRTS", Data(1u, 0.0f, 0.0f));
  b.Add(mesh, "OPS", Join({{0, 10, 0, 3, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0, 0, 3},
                           Data(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f), Data(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f),
                           Data(0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f), {0, 0, 0, 0}}));
  Bytes strip{0x98, 0, 3, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 2, 0, 2, 0, 0};
  strip.resize(32);
  b.Add(mesh, "DLST", Join({Data(32u), strip}));
  b.Add(mesh, "CNKS", Join({{0, 1}, Data(0u, 32u, 0u)}));
  return b.Finish();
}

// One frame. Per bone: three bits for the turn, then three curves of 36 zero bits each.
inline Bytes Animation(unsigned bones = 1) {
  Builder b;
  const auto root = b.Add(0xFFFFFFFFu, "ANIM");
  const auto size = (111 * bones + 7) / 8;
  b.Add(root, "HDR", Data(bones, 0.0f, 1u, 30u, 1u));
  b.Add(root, "DOF", {0});
  b.Add(root, "STRM", Join({{0, 1, 0, 1}, Data(0.1f, 0.5f, size), Bytes(size)}));
  b.Add(root, "BKBY", Data(2u, 0u, size));
  return b.Finish();
}

inline Bytes Type() {
  const auto part = [](const std::string& key, const Bytes& data, int kind = 1) {
    return Join({{static_cast<std::uint8_t>(kind | 0x80), 0, static_cast<std::uint8_t>(data.size() >> 8),
                  static_cast<std::uint8_t>(data.size()), static_cast<std::uint8_t>(key.size())}, Text(key), {0}, data});
  };
  const auto field = [&](const std::string& key, const std::string& name) {
    return part(key, Join({Text("Y:\\Data\\" + name), {0}}), 11);
  };
  const auto anim = part("ANIM", Join({field("ANIM_FILE", "shared\\TURN.ANM"), field("MORPH_FILE", "face.msf")}));
  const auto actor = Join({field("ACTOR_MESH", "actors\\creatures\\test\\one.atf"), part("MODES", part("MODE", anim))});
  return Join({{1, 'a', 't', 'r'}, part("ACTOR", actor)});
}

inline vexxed::GameFiles Files(bool withCharacter = true) {
  vexxed::TreeArchive archive;
  const auto add = [&](const std::string& name, const Bytes& bytes) {
    archive.Add(name, [bytes](std::uint32_t at, void* out, std::uint32_t size) {
      if (at > bytes.size() || size > bytes.size() - at)
        return false;
      std::memcpy(out, bytes.data() + at, size);
      return true;
    }, static_cast<std::uint32_t>(bytes.size()));
  };
  std::string names;
  const auto listed = [&](const std::string& name, const Bytes& bytes) {
    add(name, bytes);
    names += "C:\\test\\" + name + "\r\n";
  };
  // Only the type names this character and its shared clip.
  if (withCharacter)
    add("data\\actors\\creatures\\test\\one.atf", Character());
  add("data\\shared\\turn.anm", Animation());
  listed("data\\actors\\test.atr", Type());
  listed("data\\actors\\creatures\\test\\animations\\idle.anm", Animation());
  listed("data\\actors\\creatures\\test\\wrong.anm", Animation(2));
  listed("data\\actors\\creatures\\test2\\idle.anm", Animation());
  listed("data\\broken.anm", {1});
  listed("data\\broken.mtf", {2});
  listed("data\\broken.atf", {3});
  listed("data\\levels\\world2\\stage.atr", Type());
  listed("data\\levels\\frontend\\broken.atr", {4});
  listed("data\\unrelated.txt", Text("unrelated"));
  add("tempfiles.txt", Text(names));
  return vexxed::GameFiles(std::move(archive));
}

} // namespace samples
