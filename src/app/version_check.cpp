#include "app/version_check.hpp"

#include "app/platform.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace vexxed {
namespace {

constexpr char kReleases[] = "https://api.github.com/repos/lester0310/Vexxed/releases?per_page=10";

struct Version {
  std::array<int, 3> numbers{};
  std::string_view stage; // such as "beta"; empty: it is finished
};

std::optional<Version> Parse(std::string_view text) {
  if (text.starts_with('v'))
    text.remove_prefix(1);
  Version out;
  for (std::size_t i = 0; i < out.numbers.size(); ++i) {
    const auto [end, problem] = std::from_chars(text.data(), text.data() + text.size(), out.numbers[i]);
    if (problem != std::errc() || out.numbers[i] < 0)
      return std::nullopt;
    text.remove_prefix(static_cast<std::size_t>(end - text.data()));
    if (i + 1 < out.numbers.size()) {
      if (!text.starts_with('.'))
        return std::nullopt;
      text.remove_prefix(1);
    }
  }
  if (text.empty())
    return out;
  // It is shown, so it is short and has only simple letters.
  constexpr std::size_t kLongest = 16;
  const auto isSimple = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.'; };
  if (!text.starts_with('-') || text.size() == 1 || text.size() > kLongest || !std::all_of(text.begin() + 1, text.end(), isSimple))
    return std::nullopt;
  out.stage = text.substr(1);
  return out;
}

// "beta.10" comes after "beta.9", so numbers count as numbers.
int CompareStages(std::string_view a, std::string_view b) {
  if (a.empty() || b.empty())
    return a.empty() && b.empty() ? 0 : a.empty() ? 1 : -1;
  while (!a.empty() || !b.empty()) {
    if (a.empty() || b.empty())
      return a.empty() ? -1 : 1;
    const auto take = [](std::string_view& text) {
      const std::string_view part = text.substr(0, text.find('.'));
      text.remove_prefix(std::min(part.size() + 1, text.size()));
      return part;
    };
    const std::string_view first = take(a), second = take(b);
    int x = 0, y = 0;
    const auto isNumber = [](std::string_view text, int& value) {
      const auto [end, problem] = std::from_chars(text.data(), text.data() + text.size(), value);
      return problem == std::errc() && end == text.data() + text.size();
    };
    const bool areNumbers = isNumber(first, x) && isNumber(second, y);
    if (const int order = areNumbers ? x - y : first.compare(second); order != 0)
      return order;
  }
  return 0;
}

} // namespace

bool IsNewerVersion(std::string_view version, std::string_view than) {
  const auto a = Parse(version), b = Parse(than);
  if (!a || !b)
    return false;
  return a->numbers != b->numbers ? a->numbers > b->numbers : CompareStages(a->stage, b->stage) > 0;
}

std::string FindNewerVersion(const std::string& releases, std::string_view now) {
  const auto current = Parse(now);
  const auto list = nlohmann::json::parse(releases, nullptr, false);
  std::string newest;
  if (!current || !list.is_array())
    return newest;
  for (const auto& release : list) {
    if (!release.is_object())
      continue;
    const auto flag = [&](const char* name) { return release.contains(name) && release[name].is_boolean() && release[name].get<bool>(); };
    const std::string tag = release.contains("tag_name") && release["tag_name"].is_string() ? release["tag_name"].get<std::string>() : "";
    const auto version = Parse(tag);
    if (!version || flag("draft") || (current->stage.empty() && (flag("prerelease") || !version->stage.empty())))
      continue;
    if (IsNewerVersion(tag, newest.empty() ? now : std::string_view(newest)))
      newest = tag.starts_with('v') ? tag.substr(1) : tag;
  }
  return newest;
}

struct VersionCheck::Answer {
  std::mutex mutex;
  std::string newer;
};

VersionCheck::VersionCheck(std::string now) : m_now(std::move(now)), m_answer(std::make_shared<Answer>()) {}

void VersionCheck::Ask() {
  if (std::exchange(m_hasAsked, true))
    return;
  // Nobody waits for it, also not at the end of the program.
  std::thread([now = m_now, answer = m_answer] {
    const std::string releases = ReadWebPage(kReleases);
    const std::string newer = FindNewerVersion(releases, now);
    std::printf("Newer version: %s\n", releases.empty() ? "GitHub did not answer" : newer.empty() ? "none" : newer.c_str());
    std::fflush(stdout);
    const std::lock_guard lock(answer->mutex);
    answer->newer = newer;
  }).detach();
}

void VersionCheck::Pretend(const std::string& answer) {
  m_hasAsked = true;
  const std::lock_guard lock(m_answer->mutex);
  m_answer->newer = Parse(answer) ? answer : "";
}

std::string VersionCheck::Newer() const {
  const std::lock_guard lock(m_answer->mutex);
  return m_answer->newer;
}

} // namespace vexxed
