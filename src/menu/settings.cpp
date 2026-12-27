#include "settings.hpp"

#include <fstream>
#include <iterator>
#include <sstream>

namespace vexxed {

Settings Settings::Parse(const std::string& text) {
  Settings out;
  out.graphics = GraphicsSettings::Parse(text);
  out.controls = ControlSettings::Parse(text);
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    std::istringstream in(line);
    std::string name;
    int value = 0;
    if (in >> name >> value && name == "language" && value >= 0 && value <= 7)
      out.language = value;
  }
  return out;
}

std::string Settings::Write() const { return "language " + std::to_string(language) + "\n" + graphics.ToText() + controls.ToText(); }

Settings Settings::Load(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return Parse({std::istreambuf_iterator<char>(in), {}});
}

bool Settings::Save(const std::filesystem::path& file) const {
  std::error_code error;
  std::filesystem::create_directories(file.parent_path(), error);
  std::filesystem::path unfinished = file;
  unfinished += ".new";
  std::ofstream out(unfinished, std::ios::binary);
  out << Write();
  out.close();
  if (!out)
    return false;
  std::filesystem::rename(unfinished, file, error);
  return !error;
}

} // namespace vexxed
