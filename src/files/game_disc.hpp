// The player's disc image, read through Aurora.
#pragma once

#include "tree_archive.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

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

  // A file that lies on the disc itself, like the archive and the movies
  struct FileName {
    std::string name; // with its folders, such as "folder/file.thp"
    std::uint32_t size = 0;
  };
  std::vector<FileName> ListFiles() const;
  // `read` keeps the file open. It must not be used after the disc is closed.
  struct OpenedFile {
    TreeArchive::Reader read;
    std::uint32_t size = 0;
  };
  std::optional<OpenedFile> OpenFile(const std::string& name) const;

private:
  struct File;
  GameDisc();
  std::unique_ptr<File> m_archive;
};

} // namespace vexxed
