// The player's disc image: of the GameCube, read through Aurora, or of the PlayStation 2 or Xbox, read by disc_folders.hpp.
#pragma once

#include "console.hpp"
#include "tree_archive.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class GameDisc {
public:
  // Opens a disc image and checks that it is Vexx, of any region.
  // Returns nothing, and a message for the player in `error`, if it is not. Only one disc can be open.
  static std::unique_ptr<GameDisc> Open(const std::string& path, std::string& error);
  ~GameDisc();
  GameDisc(const GameDisc&) = delete;
  GameDisc& operator=(const GameDisc&) = delete;

  Console MadeFor() const { return m_console; }
  // For the player, such as "GameCube, Europe (GJXP51)"
  const std::string& Description() const { return m_description; }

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
  struct Image; // of another console
  GameDisc();

  Console m_console = Console::GameCube;
  std::string m_description;
  std::vector<OpenedFile> m_archives; // supertree0.tre and so on
  std::shared_ptr<Image> m_image;     // null: a disc of the GameCube, which Aurora has open
};

} // namespace vexxed
