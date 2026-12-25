// vexxed-files: list, check and extract the files of the player's own disc image.
#include "files/font.hpp"
#include "files/game_disc.hpp"
#include "files/game_text.hpp"
#include "files/texture.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>

namespace {

using vexxed::TreeArchive;

int Fail(const std::string& message) {
  std::fprintf(stderr, "ERROR: %s\n", message.c_str());
  return 1;
}

// The developers left the list of the packed files in the archive. It gives the names.
std::map<std::string, const TreeArchive::Entry*> ReadNames(const TreeArchive& archive) {
  std::map<std::string, const TreeArchive::Entry*> names;
  const TreeArchive::Entry* list = archive.Find("tempfiles.txt");
  const auto text = list ? archive.Read(*list) : std::nullopt;
  if (!text)
    return names;
  std::string line;
  const auto add = [&] {
    // Lines look like C:\VexxDataGC_TreFiles\Data\...; the game's own names start after the second backslash.
    const std::size_t drive = line.find('\\');
    const std::size_t root = drive == std::string::npos ? drive : line.find('\\', drive + 1);
    if (root != std::string::npos) {
      const std::string name = vexxed::CleanFileName(line.substr(root + 1));
      if (const TreeArchive::Entry* entry = archive.Find(name))
        names.emplace(name, entry);
    }
    line.clear();
  };
  for (const std::uint8_t letter : *text) {
    if (letter == '\n')
      add();
    else if (letter != '\r')
      line += static_cast<char>(letter);
  }
  add();
  return names;
}

// Where to write a file. Refuses names that would leave the folder.
bool OutputPath(const std::filesystem::path& folder, const std::string& name, std::filesystem::path& out) {
  out = folder;
  std::size_t start = 0;
  while (start <= name.size()) {
    const std::size_t end = std::min(name.find('\\', start), name.size());
    const std::string part = name.substr(start, end - start);
    if (part.empty() || part == "." || part == ".." || part.find_first_of("/:") != std::string::npos)
      return false;
    out /= part;
    start = end + 1;
  }
  return true;
}

} // namespace

int main(int argc, char* argv[]) {
  const std::string command = argc > 2 ? argv[2] : "";
  const bool extract = command == "extract";
  if ((command != "list" && command != "check" && !extract) || (extract && argc < 4)) {
    std::fprintf(stderr, "Usage: vexxed-files <disc image> list [text]\n"
                         "       vexxed-files <disc image> check\n"
                         "       vexxed-files <disc image> extract <folder> [text]\n"
                         "text: only files with this text in their name\n");
    return 2;
  }

  std::string error;
  const auto disc = vexxed::GameDisc::Open(argv[1], error);
  if (!disc)
    return Fail(error);
  const auto archive = disc->OpenArchive(error);
  if (!archive)
    return Fail(error);

  if (command == "check") {
    std::size_t bad = 0;
    for (const auto& entry : archive->Entries())
      bad += archive->Read(entry) ? 0 : 1;
    const auto names = ReadNames(*archive);
    std::printf("%zu files, %zu damaged, %zu with a known name\n", archive->Entries().size(), bad, names.size());
    // Every file of a type that Vexxed knows must be readable.
    std::map<std::string, std::size_t> read;
    std::size_t unreadable = 0;
    for (const auto& [name, entry] : names) {
      const std::string type = name.substr(std::min(name.rfind('.'), name.size()));
      if (type != ".tgax" && type != ".fnt" && type != ".txm")
        continue;
      const auto data = archive->Read(*entry);
      error = "damaged";
      bool good = false;
      if (data && type == ".tgax") {
        good = vexxed::Texture::Parse(*data, error).has_value();
      } else if (data && type == ".txm") {
        good = vexxed::ParseTexts(*data, error).has_value();
      } else if (data) {
        const auto font = vexxed::Font::Parse(*data, error);
        good = font && archive->Find(font->textureName) != nullptr;
        if (font && !good)
          error = "its texture is missing";
      }
      if (good) {
        ++read[type];
      } else {
        std::fprintf(stderr, "%s: %s\n", name.c_str(), error.c_str());
        ++unreadable;
      }
    }
    std::printf("Readable: %zu textures, %zu fonts, %zu text files. Not readable: %zu\n", read[".tgax"], read[".fnt"],
                read[".txm"], unreadable);
    return bad == 0 && unreadable == 0 ? 0 : 1;
  }

  const int filterAt = extract ? 4 : 3;
  const std::string filter = argc > filterAt ? vexxed::CleanFileName(argv[filterAt]) : "";
  std::size_t count = 0;
  for (const auto& [name, entry] : ReadNames(*archive)) {
    if (name.find(filter) == std::string::npos)
      continue;
    if (extract) {
      std::filesystem::path path;
      if (!OutputPath(argv[3], name, path))
        return Fail("Unsafe file name: " + name);
      const auto data = archive->Read(*entry);
      if (!data)
        return Fail("Damaged file: " + name);
      std::filesystem::create_directories(path.parent_path());
      std::ofstream file(path, std::ios::binary);
      file.write(reinterpret_cast<const char*>(data->data()), static_cast<std::streamsize>(data->size()));
      if (!file.flush())
        return Fail("Cannot write " + path.string());
    } else {
      std::printf("%10u  %s\n", entry->length, name.c_str());
    }
    ++count;
  }
  std::fprintf(stderr, "%zu files\n", count);
  return 0;
}
