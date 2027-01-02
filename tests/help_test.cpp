// Tests of the page "Help", of the search for a newer version, and of the logs in one file.
#include "app/log_export.hpp"
#include "app/version_check.hpp"
#include "menu/help_page.hpp"
#include "menu/settings.hpp"
#include "video/flying_camera.hpp"

#include <cstdio>
#include <filesystem>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void TestVersions() {
  CHECK(IsNewerVersion("v0.1.1-beta", "0.1.0-beta"));
  CHECK(IsNewerVersion("0.10.0", "0.9.9"));
  CHECK(IsNewerVersion("0.1.1", "0.1.1-beta"));
  CHECK(!IsNewerVersion("0.1.1-beta", "0.1.1"));
  CHECK(!IsNewerVersion("0.1.1-beta", "0.1.1-beta"));
  CHECK(IsNewerVersion("0.1.1-beta.2", "0.1.1-beta"));
  CHECK(IsNewerVersion("0.1.1-beta.10", "0.1.1-beta.9"));
  CHECK(IsNewerVersion("0.1.1-rc", "0.1.1-beta"));
  for (const char* const bad : {"", "v", "1", "1.2", "1.2.x", "1.2.3.4", "9.9.9-", "9.9.9-<b>", "9.9.9 beta", "9.9.9-aaaaaaaaaaaaaaaaaaaaaaaa", "99999999999.0.0", "-1.0.0"})
    CHECK(!IsNewerVersion(bad, "0.0.1"));
}

static void TestReleases() {
  const std::string list = R"([{"tag_name":"v0.1.0-beta","prerelease":true},{"tag_name":"v0.3.0","draft":true},{"tag_name":"v0.1.2-beta","prerelease":true},
                               {"tag_name":"v0.1.1","prerelease":false},{"tag_name":7},{"name":"no tag"},5,{"tag_name":"nightly"}])";
  CHECK(FindNewerVersion(list, "0.1.0-beta") == "0.1.2-beta");
  CHECK(FindNewerVersion(list, "0.1.0") == "0.1.1"); // no beta for those who have none
  CHECK(FindNewerVersion(list, "0.1.2-beta").empty());
  CHECK(FindNewerVersion(list, "what").empty());
  for (const char* const bad : {"", "[", "{}", "null", R"({"message":"API rate limit exceeded"})", "<html>"})
    CHECK(FindNewerVersion(bad, "0.1.0-beta").empty());
  VersionCheck check("0.1.0-beta");
  CHECK(check.Newer().empty());
  check.Pretend("0.1.1-beta");
  CHECK(check.Newer() == "0.1.1-beta");
}

static void TestPage() {
  bool looks = true;
  int downloads = 0, saves = 0, opens = 0;
  std::string newer;
  auto saving = HelpPage::Saving::No;
  HelpPage::Host host;
  host.version = "0.1.1-beta";
  host.looksForUpdates = &looks;
  host.newerVersion = [&] { return newer; };
  host.openDownloads = [&] { ++downloads; };
  host.saveLogs = [&] { ++saves; };
  host.openLogs = [&] { ++opens; };
  host.saving = [&] { return saving; };
  HelpPage page(host);
  const auto press = [&](std::uint32_t button) {
    const auto happened = page.Update(0.02f, {button, 0, button});
    page.Update(0.02f, {0, button, 0});
    return happened;
  };
  CHECK(page.Rows().size() == 4 && page.Focus() == HelpRow::Version);
  CHECK(press(MenuButton::kA).changed && downloads == 1);
  bool isNote = false;
  page.Explanation(2, isNote);
  CHECK(!isNote);
  newer = "0.2.0";
  CHECK(page.Explanation(2, isNote).find("0.2.0") != std::string::npos && isNote);
  CHECK(press(MenuButton::kDown).moved && page.Focus() == HelpRow::Updates);
  CHECK(press(MenuButton::kRight).changed && !looks);
  CHECK(press(MenuButton::kA).changed && looks);
  press(MenuButton::kDown);
  CHECK(!press(MenuButton::kRight).changed && saves == 0); // only A saves
  press(MenuButton::kA);
  CHECK(saves == 1);
  const std::string before = page.Explanation(2, isNote);
  saving = HelpPage::Saving::Done;
  CHECK(page.Explanation(2, isNote) != before && isNote);
  press(MenuButton::kDown);
  press(MenuButton::kA);
  CHECK(opens == 1 && downloads == 1);
  CHECK(press(MenuButton::kDown).moved && page.Focus() == HelpRow::Version);
  CHECK(press(MenuButton::kB).closed);
  for (const int language : {2, 3, 4, 6, 7})
    for (std::size_t i = 0; i < page.Rows().size(); ++i) {
      page.SetFocus(i);
      CHECK(!page.NameOf(page.Focus(), language).empty() && !page.Explanation(language, isNote).empty() && !HelpTitle(language).empty());
    }
  host.saveLogs = host.openLogs = {};
  CHECK(HelpPage(host).Rows().size() == 2);
}

static void TestSetting() {
  CHECK(Settings::Parse("").looksForUpdates);
  Settings settings;
  settings.looksForUpdates = false;
  CHECK(Settings::Parse(settings.Write()) == settings);
  CHECK(Settings::Parse("look-for-updates 5\n").looksForUpdates);
}

static void TestLogs() {
  const std::filesystem::path folder = std::filesystem::temp_directory_path() / "vexxed-help-test";
  std::filesystem::remove_all(folder);
  CHECK(JoinLogs(folder, "/Users/somebody").empty());
  std::filesystem::create_directories(folder);
  CHECK(WriteText(folder / "vexxed-20270101-100000.txt", "old /Users/somebody/game\n"));
  CHECK(WriteText(folder / "vexxed-20270102-100000.txt", "new C:\\Users\\somebody\\game"));
  CHECK(WriteText(folder / "crash-20261231-100000.txt", "bad\n"));
  CHECK(WriteText(folder / "other.txt", "private\n"));
  const std::string all = JoinLogs(folder, "/Users/somebody/");
  CHECK(all.find("private") == std::string::npos);
  CHECK(all.find("bad") < all.find("new") && all.find("new") < all.find("old"));
  CHECK(all.find("old ~/game") != std::string::npos);
  const std::string windows = JoinLogs(folder, "C:\\Users\\somebody\\");
  CHECK(windows.find("new ~\\game") != std::string::npos);
  CHECK(!WriteText(folder / "no" / "file.txt", "x"));
  std::filesystem::remove_all(folder);
  CHECK(NameOfJoinedLogs().starts_with("vexxed-logs-20"));
}

int main() {
  TestVersions();
  TestReleases();
  TestPage();
  TestSetting();
  TestLogs();
  if (failures == 0)
    std::puts("help: ok");
  return failures == 0 ? 0 : 1;
}
