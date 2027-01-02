// Whether there is a newer version of Vexxed on GitHub. It only looks, and downloads nothing. See docs/notes/updates.md.
#pragma once

#include <memory>
#include <string>
#include <string_view>

namespace vexxed {

constexpr char kDownloadPage[] = "https://github.com/lester0310/Vexxed/releases";

// Both are such as "0.1.1" or "v0.1.1-beta". Anything else is never newer. A version without "-beta" comes after the one with it.
bool IsNewerVersion(std::string_view version, std::string_view than);
// `releases`: the list of GitHub, as JSON. The newest version in it that is newer than `now`, without the "v"; empty: there is none.
// Versions for trying out, such as betas, count only for players who have one.
std::string FindNewerVersion(const std::string& releases, std::string_view now);

class VersionCheck {
public:
  explicit VersionCheck(std::string now);
  // Asks in the background, and only once. Without a connection nothing happens.
  void Ask();
  void Pretend(const std::string& answer); // for pictures and tests: this version is there, and nobody is asked
  std::string Newer() const;              // empty: there is none, or it is not known

private:
  struct Answer;
  std::string m_now;
  std::shared_ptr<Answer> m_answer; // the thread may live longer than this
  bool m_hasAsked = false;
};

} // namespace vexxed
