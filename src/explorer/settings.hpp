// Persistent settings for Vexxed Explorer: window size, recent discs and default folders.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace vexxed::explorer {

struct ExplorerSettings {
  int windowWidth = 1340;
  int windowHeight = 810;
  std::string lastOpenFolder;
  std::string lastExportFolder;
  std::string lastImportFolder;
  std::vector<std::string> recent;

  void AddRecent(const std::string& path);
  static ExplorerSettings Parse(const std::string& text);
  std::string Write() const;
  static ExplorerSettings Load(const std::filesystem::path& file);
  bool Save(const std::filesystem::path& file) const;
};

std::filesystem::path Utf8Path(const std::string& path);
std::string PathToUtf8(const std::filesystem::path& path);
bool FileExists(const std::string& path);
std::string ParentFolderOf(const std::string& path);
std::string ResolveFolder(const std::string& preferred, const std::string& fallback);
std::string ResolveSavePath(const std::string& preferredFolder, const std::string& fallbackFolder,
                            const std::string& filename);

} // namespace vexxed::explorer
