#include "settings.hpp"

#include <fstream>
#include <iterator>
#include <sstream>

namespace vexxed {

Settings Settings::Parse(const std::string& text) {
  Settings out;
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    std::istringstream in(line);
    std::string name;
    int value = 0;
    if (!(in >> name >> value))
      continue;
    if (name == "language" && value >= 0 && value <= 7)
      out.language = value;
    else if (name == "wide")
      out.isWide = value != 0;
    else if (name == "fullscreen")
      out.isFullScreen = value != 0;
  }
  return out;
}

std::string Settings::Write() const {
  std::ostringstream out;
  out << "language " << language << "\nwide " << isWide << "\nfullscreen " << isFullScreen << '\n';
  return out.str();
}

Settings Settings::Load(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return Parse({std::istreambuf_iterator<char>(in), {}});
}

bool Settings::Save(const std::filesystem::path& file) const {
  std::error_code error;
  std::filesystem::create_directories(file.parent_path(), error);
  std::ofstream out(file, std::ios::binary);
  return static_cast<bool>(out << Write() << std::flush);
}

} // namespace vexxed
