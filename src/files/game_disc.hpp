// The player's disc image, read through Aurora.
#pragma once

#include "tree_archive.hpp"

#include <memory>
#include <optional>
#include <string>

namespace vexxed {

class GameDisc {
public:
  // Opens a disc image and checks that it is the European GameCube version of Vexx.
  // Returns nothing, and a message for the player in `error`, if it is not. Only one disc can be open.
  static std::unique_ptr<GameDisc> Open(const std::string& path, std::string& error);
  ~GameDisc();
  GameDisc(const GameDisc&) = delete;
  GameDisc& operator=(const GameDisc&) = delete;

  // The archive with nearly all of the game's files. It must not be used after the disc is closed.
  std::optional<TreeArchive> OpenArchive(std::string& error) const;

private:
  struct File;
  GameDisc();
  std::unique_ptr<File> m_archive;
};

} // namespace vexxed
