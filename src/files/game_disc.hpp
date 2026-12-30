// The player's disc image: of the GameCube, read through Aurora, or of the PlayStation 2 or Xbox, read by disc_folders.hpp. Or a folder
// with the files that an installer took from the GameCube disc, see docs/notes/game-folder.md.
#pragma once

#include "console.hpp"
#include "tree_archive.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class GameDisc {
public:
  static constexpr char kGameId[] = "GJXP51"; // the version that the installer knows
  static constexpr char kArchive[] = "supertree0.tre";

  // Opens a disc image and checks that it is Vexx, of any region. If `path`, in UTF-8, is a folder, its files are used instead.
  // Returns nothing, and a message for the player in `error`, if it is not. Only one disc can be open.
  static std::unique_ptr<GameDisc> Open(const std::string& path, std::string& error);
  ~GameDisc();
  GameDisc(const GameDisc&) = delete;
  GameDisc& operator=(const GameDisc&) = delete;

  Console MadeFor() const { return m_console; }
  // For the player, such as "GameCube, Europe (GJXP51)"
  bool IsPs2Prototype() const { return m_ps2Prototype; }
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
  struct FileOnDisc;
  struct FileInFolder;
  struct FileInImage;
  struct Image; // of another console
  GameDisc();
  std::shared_ptr<File> Find(const std::string& name) const; // null if there is no such file

  Console m_console = Console::GameCube;
  std::string m_description;
  bool m_ps2Prototype = false;
  std::filesystem::path m_folder;                 // empty: a disc image
  std::shared_ptr<Image> m_image;                 // of another console, or null
  bool m_isOpenInAurora = false;
  std::vector<std::shared_ptr<File>> m_archives; // supertree0.tre and so on
};

} // namespace vexxed
