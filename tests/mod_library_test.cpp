// Tests of the import of mods from folders and .zip files, of the list of mods, and of the page that shows it.
#include "menu/mods_page.hpp"
#include "mods/mod_import.hpp"
#include "mods/mod_library.hpp"
#include "mods/zip_file.hpp"
#include "video/flying_camera.hpp"

#include <zlib.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace vexxed;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

using Files = std::vector<std::pair<std::string, std::string>>;

static void Write(const fs::path& path, const std::string& content) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << content;
}
static std::string Read(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

static void Put(std::string& out, std::uint32_t value, int bytes) {
  for (int i = 0; i < bytes; ++i)
    out += static_cast<char>(i < 4 ? value >> (8 * i) & 0xFF : 0);
}
static std::string Deflate(const std::string& data) {
  z_stream stream{};
  deflateInit2(&stream, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
  std::string out(deflateBound(&stream, static_cast<uLong>(data.size())), 0);
  stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
  stream.avail_in = static_cast<uInt>(data.size());
  stream.next_out = reinterpret_cast<Bytef*>(out.data());
  stream.avail_out = static_cast<uInt>(out.size());
  deflate(&stream, Z_FINISH);
  out.resize(stream.total_out);
  deflateEnd(&stream);
  return out;
}
static std::string Zip(const Files& files, int method = 8, std::uint32_t flags = 0) {
  std::string out, list;
  for (const auto& [name, data] : files) {
    const std::string packed = method == 8 ? Deflate(data) : data;
    std::string head;
    Put(head, 20, 2);
    Put(head, flags, 2);
    Put(head, static_cast<std::uint32_t>(method), 2);
    Put(head, 0, 4);
    Put(head, static_cast<std::uint32_t>(crc32(0, reinterpret_cast<const Bytef*>(data.data()), static_cast<uInt>(data.size()))), 4);
    Put(head, static_cast<std::uint32_t>(packed.size()), 4);
    Put(head, static_cast<std::uint32_t>(data.size()), 4);
    Put(head, static_cast<std::uint32_t>(name.size()), 2);
    Put(head, 0, 2);
    Put(list, 0x02014B50, 4);
    Put(list, 20, 2);
    list += head;
    Put(list, 0, 10);
    Put(list, static_cast<std::uint32_t>(out.size()), 4);
    list += name;
    Put(out, 0x04034B50, 4);
    out += head + name + packed;
  }
  const auto start = static_cast<std::uint32_t>(out.size());
  out += list;
  Put(out, 0x06054B50, 4);
  Put(out, 0, 4);
  Put(out, static_cast<std::uint32_t>(files.size()), 2);
  Put(out, static_cast<std::uint32_t>(files.size()), 2);
  Put(out, static_cast<std::uint32_t>(list.size()), 4);
  Put(out, start, 4);
  Put(out, 7, 2);
  return out + "comment";
}

static fs::path temp;

static void TestZip() {
  const fs::path path = temp / "a.zip";
  std::string error;
  const std::string large(100'000, 'x');
  for (const int method : {0, 8}) {
    Write(path, Zip({{"a/", ""}, {"a/b.txt", "hello"}, {"a\\c.txt", large}, {"empty", ""}}, method));
    auto zip = ZipFile::Open(path, error);
    CHECK(zip && zip->Entries().size() == 3);
    if (!zip || zip->Entries().size() != 3)
      return;
    CHECK(zip->Entries()[1].name == "a/c.txt");
    const auto first = zip->Read(zip->Entries()[0], error), second = zip->Read(zip->Entries()[1], error), third = zip->Read(zip->Entries()[2], error);
    CHECK(first && std::string(first->begin(), first->end()) == "hello" && second && second->size() == large.size() && third && third->empty());
  }
  Write(path, "not a zip file, but long enough to be one");
  CHECK(!ZipFile::Open(path, error));
  Write(path, "");
  CHECK(!ZipFile::Open(path, error) && !ZipFile::Open(temp / "nothing.zip", error));
  Write(path, Zip({{"a", "secret"}}, 8, 1));
  auto locked = ZipFile::Open(path, error);
  CHECK(locked && !locked->Read(locked->Entries()[0], error) && error.find("password") != std::string::npos);
  Write(path, Zip({{"a", "odd"}}, 14));
  auto odd = ZipFile::Open(path, error);
  CHECK(odd && !odd->Read(odd->Entries()[0], error));
  // No damage may do more than give an error.
  const std::string good = Zip({{"data/a.txt", "hello hello hello"}, {"data/b.txt", "other"}});
  for (std::size_t at = 0; at < good.size(); ++at)
    for (const int value : {0, 0x7F, 0xFF}) {
      std::string bad = good;
      bad[at] = static_cast<char>(value);
      Write(path, bad);
      if (auto zip = ZipFile::Open(path, error))
        for (const auto& entry : zip->Entries())
          zip->Read(entry, error);
    }
  for (std::size_t size = 0; size < good.size(); size += 3) {
    Write(path, good.substr(0, size));
    if (auto zip = ZipFile::Open(path, error))
      for (const auto& entry : zip->Entries())
        zip->Read(entry, error);
  }
}

static std::optional<CopiedMod> Copy(const fs::path& source, std::string& error) {
  fs::remove_all(temp / "copy");
  error.clear();
  return CopyMod(source, temp / "copy", [](float) {}, {}, error);
}

static void TestCopy() {
  std::string error;
  const fs::path zip = temp / "Enhanced 3D Models (v2).zip";
  Write(zip, Zip({{"__MACOSX/data/x", "no"}, {"Pack/Mod.txt", "name Enhanced\nauthor Me\n"}, {"Pack/Data/Actors/Vexx.GLB", "model"}, {"Pack/readme.pdf", "no"}, {"Pack/data/.DS_Store", "no"},
                  {"Pack/extra/data/y.txt", "deeper"}}));
  auto mod = Copy(zip, error);
  CHECK(mod && mod->folder == "pack" && mod->info.name == "Enhanced" && mod->info.author == "Me");
  CHECK(Read(temp / "copy/data/actors/vexx.glb") == "model"); // the game asks for small letters
  CHECK(!fs::exists(temp / "copy/readme.pdf") && !fs::exists(temp / "copy/extra") && !fs::exists(temp / "copy/data/.ds_store") && !fs::exists(temp / "copy/data/x"));

  Write(zip, Zip({{"data/a.txt", "a"}})); // without a folder and without mod.txt
  mod = Copy(zip, error);
  CHECK(mod && mod->folder == "enhanced-3d-models-v2" && mod->info.name == "Enhanced 3D Models (v2)" && mod->info.enabled);

  // Android's picker gives no path, and the name on its own.
  mod = CopyMod(zip, temp / "copy2", [](float) {}, {}, error, "My Skins.zip");
  CHECK(mod && mod->folder == "my-skins" && mod->info.name == "My Skins");

  Write(zip, Zip({{"textures/a.png", "a"}}));
  CHECK(!Copy(zip, error) && error.find("\"data\"") != std::string::npos);
  Write(zip, Zip({{"one/data/a", "a"}, {"two/data/b", "b"}}));
  CHECK(!Copy(zip, error) && error.find("more than one") != std::string::npos);
  for (const char* name : {"data/../../../evil.txt", "data/c:/evil.txt"}) {
    Write(zip, Zip({{name, "evil"}}));
    CHECK(!Copy(zip, error) && !fs::exists(temp / "evil.txt") && !fs::exists(temp.parent_path() / "evil.txt"));
  }
  Write(temp / "a.rar", "Rar!");
  CHECK(!Copy(temp / "a.rar", error) && error.find("unpack") != std::string::npos);

  const fs::path folder = temp / "downloads" / "My Mod";
  Write(folder / "inner/data/Textures/a.png", "picture");
  mod = Copy(folder, error);
  CHECK(mod && mod->folder == "inner" && Read(temp / "copy/data/textures/a.png") == "picture");
  mod = Copy(folder / "inner" / "data", error); // one folder too far
  CHECK(mod && mod->folder == "inner" && Read(temp / "copy/data/textures/a.png") == "picture");
  CHECK(fs::exists(folder / "inner/data/Textures/a.png")); // the original stays
}

static void Wait(ModLibrary& library) {
  for (int i = 0; i < 1000 && library.IsImporting(); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    library.Update();
  }
}

static void TestLibrary() {
  const fs::path mods = temp / "library" / "mods", zip = temp / "new.zip";
  Write(mods / "a/mod.txt", "name A\n");
  Write(mods / "b/mod.txt", "name B\n");
  using Kind = ModLibrary::News::Kind;
  {
    ModLibrary library(mods, {});
    CHECK(library.Mods().size() == 2 && library.Mods()[0].name == "B"); // the strongest first
    library.Strengthen(1);
    library.Strengthen(0); // cannot go further
    CHECK(library.Mods()[0].name == "A" && library.Version() == 1);
    library.SetEnabled(1, false);
    CHECK(!library.Mods()[1].enabled && library.Version() == 2 && DiscoverMods(mods).size() == 1);

    Write(zip, Zip({{"New/mod.txt", "name New\nenabled false\n"}, {"New/data/a.txt", "one"}}));
    library.Import(zip);
    CHECK(library.IsImporting() && ListMods(mods).size() == 2);
    Wait(library);
    CHECK(library.Last().kind == Kind::Added && library.Last().name == "New" && library.Mods().size() == 3 && library.Mods()[0].name == "New" && library.Mods()[0].enabled);
    CHECK(DiscoverMods(mods).back().name == "New" && Read(mods / "new/data/a.txt") == "one");

    // The same again: it asks, and the mod keeps its place.
    library.Strengthen(1);
    Write(zip, Zip({{"New/mod.txt", "name New\n"}, {"New/data/b.txt", "two"}}));
    library.Import(zip);
    Wait(library);
    CHECK(library.Asks() && *library.Asks() == "New");
    library.Answer(false);
    CHECK(!library.Asks() && Read(mods / "new/data/a.txt") == "one" && !fs::exists(mods / "new/data/b.txt"));
    library.Import(zip);
    Wait(library);
    library.Answer(true);
    CHECK(library.Mods().size() == 3 && library.Mods()[1].name == "New" && !fs::exists(mods / "new/data/a.txt") && Read(mods / "new/data/b.txt") == "two");

    const unsigned before = library.Version();
    Write(zip, "nothing");
    library.Import(zip);
    Wait(library);
    CHECK(library.Last().kind == Kind::Failed && !library.Last().reason.empty() && library.Mods().size() == 3 && library.Version() == before);
    library.Delete(1);
    CHECK(library.Last().kind == Kind::Deleted && library.Mods().size() == 2 && !fs::exists(mods / "new") && fs::exists(mods / "a"));
  }
  ModLibrary again(mods, {}); // the order and the switch are kept
  CHECK(again.Mods().size() == 2 && again.Mods()[0].name == "A" && !again.Mods()[1].enabled);
  for (const auto& entry : fs::directory_iterator(mods))
    CHECK(!entry.path().filename().string().starts_with('.'));
  std::error_code ignored;
  ModLibrary none(temp / "nowhere" / "mods", {}); // the first import makes the folder
  Write(zip, Zip({{"data/a.txt", "one"}}));
  CHECK(none.Mods().empty());
  none.Import(zip);
  Wait(none);
  bool isNote = false;
  CHECK(ModsPage(none, {}).Explanation(2, isNote) == "new was added. It loads when the next level begins." && isNote);
  CHECK(none.Mods().size() == 1 && none.Mods()[0].name == "new");
}

static void TestPage() {
  using namespace MenuButton;
  const fs::path mods = temp / "page" / "mods";
  Write(mods / "a/mod.txt", "name A\nauthor J\xC3\xA9r\xC3\xB4me\ndescription Nice\n");
  Write(mods / "b/mod.txt", "name B\n");
  ModLibrary library(mods, {});
  int asked = 0;
  ModsPage page(library, [&](bool isFolder) { asked += isFolder ? 10 : 1; });
  const auto press = [&](std::uint32_t button) {
    const auto happened = page.Update(0.02f, {button, 0, button});
    page.Update(0.02f, {0, button, 0});
    return happened;
  };
  bool isNote = false;
  library.offersFolders = false;
  CHECK(page.RowCount() == 3 && page.FirstMod() == 1 && page.RowAt(1, 2).name == "B");
  library.offersFolders = true;
  CHECK(page.RowCount() == 4 && page.Focus() == 0 && !page.IsOnMod());
  press(kA);
  press(kDown);
  press(kA);
  CHECK(asked == 11);
  press(kDown);
  CHECK(page.IsOnMod() && page.RowAt(2, 2).name == "B" && page.RowAt(2, 2).value == "On");
  press(kY); // it is the strongest already
  press(kDown);
  CHECK(page.Explanation(2, isNote) == "Nice - by J\xE9r\xF4me" && !isNote);
  CHECK(press(kY).changed && page.Focus() == 2 && page.RowAt(2, 2).name == "A");
  CHECK(!page.Explanation(2, isNote).empty() && isNote);
  press(kA);
  CHECK(page.RowAt(2, 4).value == "Aus" && !page.RowAt(2, 4).isOn && !ReadModInfo(mods / "a").enabled);
  press(kX);
  CHECK(library.Mods().size() == 2 && page.Explanation(2, isNote).find("again") != std::string::npos && isNote);
  CHECK(!press(kB).closed); // only: no
  press(kX);
  press(kDown); // forgets it, too
  press(kX);
  CHECK(library.Mods().size() == 2);
  press(kX);
  CHECK(library.Mods().size() == 1 && library.Mods()[0].name == "A" && page.Focus() < page.RowCount());
  press(kX);
  press(kX);
  CHECK(library.Mods().empty() && page.RowCount() == 2 && page.Focus() < 2);

  Write(temp / "a.zip", Zip({{"a/data/x", "1"}}));
  for (int i = 0; i < 2; ++i) {
    library.Import(temp / "a.zip");
    CHECK(page.RowAt(0, 2).value.ends_with('%') && !page.RowAt(1, 2).isOn);
    Wait(library);
  }
  CHECK(page.Explanation(2, isNote).find("Enter replaces it, Escape keeps") != std::string::npos && isNote);
  isControllerConnected = true;
  CHECK(page.Explanation(2, isNote).find("A replaces it, B keeps") != std::string::npos);
  isControllerConnected = false;
  CHECK(!press(kDown).moved && !press(kB).closed && !library.Asks());
  CHECK(press(kB).closed);

  for (const int language : {2, 3, 4, 6, 7}) {
    CHECK(!ModsTitle(language).empty() && !DeleteHint(language).empty() && !StrongerHint(language).empty());
    for (std::size_t row = 0; row < page.RowCount(); ++row)
      CHECK(page.RowAt(row, language).name.find('&') == std::string::npos);
    CHECK(page.Explanation(language, isNote).find_first_of("&%") == std::string::npos);
  }
  CHECK(ToFontLetters("a\xE2\x80\x99s \xE6\x97\xA5\xC3") == "a's ??");
}

int main() {
  temp = fs::temp_directory_path() / "vexxed_mod_library_test";
  fs::remove_all(temp);
  fs::create_directories(temp);
  TestZip();
  TestCopy();
  TestLibrary();
  TestPage();
  fs::remove_all(temp);
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
