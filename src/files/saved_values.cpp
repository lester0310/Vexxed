#include "saved_values.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <optional>
#include <string>
#include <string_view>

namespace vexxed {
namespace {

std::optional<int> ReadNumber(std::string_view text) {
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())))
    text.remove_prefix(1);
  int number = 0;
  const auto result = std::from_chars(text.data(), text.data() + text.size(), number);
  return result.ec == std::errc{} ? std::optional(number) : std::nullopt;
}

} // namespace

std::map<int, int> ParseSavedValues(const std::vector<std::uint8_t>& file) {
  const std::string_view all(reinterpret_cast<const char*>(file.data()), file.size());
  std::map<int, int> values;
  std::optional<int> key;
  for (std::size_t start = 0; start < all.size();) {
    const std::size_t end = std::min(all.find('\n', start), all.size());
    const std::string_view line = all.substr(start, end - start);
    start = end + 1;
    const std::size_t equals = line.find('=');
    if (line.empty() || line[0] != '*' || equals == std::string_view::npos)
      continue;
    std::string name(line.substr(1, equals - 1));
    name.erase(std::find_if(name.begin(), name.end(), [](unsigned char c) { return std::isspace(c); }), name.end());
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (name == "key") {
      key = ReadNumber(line.substr(equals + 1));
    } else if (name == "value" && key) {
      const std::size_t open = line.rfind('<');
      if (const auto value = open == std::string_view::npos ? std::nullopt : ReadNumber(line.substr(open + 1)); value && *value != 0)
        values.emplace(*key, *value);
      key.reset();
    }
  }
  return values;
}

} // namespace vexxed
