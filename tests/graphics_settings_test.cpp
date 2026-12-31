// Tests of the graphics settings, their page, and the entry in the options menu.
#include "link_builder.hpp"
#include "menu/graphics_entry.hpp"
#include "menu/made_words.hpp"
#include "menu/graphics_page.hpp"
#include "video/flying_camera.hpp"

#include <algorithm>
#include <cstdio>
#include <memory>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void TestFile() {
  const GraphicsSettings usual;
  CHECK(GraphicsSettings::Parse("") == usual && GraphicsSettings::Parse(usual.ToText()) == usual);
  GraphicsSettings all;
  all.isFullscreen = true;
  all.windowWidth = 1437;
  all.lines = 2160;
  all.mostFrames = 144;
  all.edgeSamples = 4;
  all.fieldOfView = 75;
  all.bloom = 2;
  all.hasBlur = false;
  all.system = "vulkan";
  CHECK(GraphicsSettings::Parse(all.ToText()) == all);
  // What is not allowed stays as usual, and the rest counts.
  GraphicsSettings read = GraphicsSettings::Parse("lines 7\nbrightness 900\nbloom 5\nedge-samples 3\nshake x\nunknown 1\n\nvsync\nfield-of-view 80\r\nmost-frames 99999999999999\nblur 0");
  CHECK(read.fieldOfView == 80 && !read.hasBlur);
  read.fieldOfView = usual.fieldOfView;
  read.hasBlur = true;
  CHECK(read == usual);
}

static void TestPage() {
  using Row = GraphicsRow;
  GraphicsSettings now;
  now.windowWidth = 1437, now.windowHeight = 800;
  GraphicsPage page(now, {{{1024, 768}, {1280, 720}, {1600, 900}}, {"", "metal", "vulkan"}}, now);
  const auto press = [&](std::uint32_t button) { return page.Update(0.01f, {button, 0, button}); };
  const auto go = [&](Row row) {
    for (int i = 0; i < 40 && page.Focus() != row; ++i)
      press(MenuButton::kDown);
    CHECK(page.Focus() == row);
  };
  CHECK(page.Focus() == Row::Quality && page.ValueOf(Row::Quality, 2) == "Medium");
  CHECK(press(MenuButton::kRight).changed && page.ValueOf(Row::Quality, 2) == "High" && now.edgeSamples == 4 && now.textureSamples == 16);
  CHECK(page.NeedsNewStart(Row::Edges) && !page.NeedsNewStart(Row::Textures));
  go(Row::Shadows);
  CHECK(press(MenuButton::kLeft).changed && now.shadowLines == 480 && page.ValueOf(Row::Quality, 2) == "Custom");

  go(Row::Window); // a size that is not in the list goes to its neighbours
  CHECK(press(MenuButton::kRight).changed && now.windowWidth == 1600 && !press(MenuButton::kRight).changed);
  CHECK(press(MenuButton::kA).changed && now.windowWidth == 1024); // goes around
  now.isFullscreen = true;
  CHECK(!press(MenuButton::kRight).changed && !page.IsUsed(Row::Window) && now.windowWidth == 1024);

  go(Row::System);
  CHECK(press(MenuButton::kRight).changed && now.system == "metal" && page.ValueOf(Row::System, 2) == "Metal" && page.NeedsNewStart(Row::System));

  go(Row::Brightness); // held: at once, after a moment, and then often
  press(MenuButton::kLeft);
  int steps = 0;
  for (int i = 0; i < 60; ++i)
    steps += page.Update(1 / 60.0f, {0, 0, MenuButton::kLeft}).changed;
  CHECK(steps >= 6 && steps <= 9 && now.brightness == 95 - 5 * steps);

  go(Row::Defaults);
  CHECK(press(MenuButton::kA).changed && now == GraphicsSettings() && !press(MenuButton::kA).changed);
  CHECK(press(MenuButton::kDown).moved && page.Focus() == Row::Quality && press(MenuButton::kUp).moved && page.Focus() == Row::Defaults);
  CHECK(press(MenuButton::kB).closed);

  for (const int language : {2, 3, 4, 6, 7})
    for (const Row row : page.Rows())
      CHECK(!NameOf(row, language).empty() && !ExplanationOf(row, language).empty() && NameOf(row, language).find('&') == std::string::npos &&
            ExplanationOf(row, language).find('&') == std::string::npos && page.ValueOf(row, language).find('&') == std::string::npos);
  GraphicsPage small(now, {{{1024, 768}}, {}}, now); // one system alone is no choice
  CHECK(std::find(small.Rows().begin(), small.Rows().end(), Row::System) == small.Rows().end());

  // A phone has no window, and its own usual settings.
  GraphicsPage::Choices phone{{{1024, 768}}, {}, false, {}};
  phone.usual.lines = 720;
  GraphicsPage onPhone(now, phone, now);
  CHECK(std::find(onPhone.Rows().begin(), onPhone.Rows().end(), Row::Fullscreen) == onPhone.Rows().end());
  CHECK(std::find(onPhone.Rows().begin(), onPhone.Rows().end(), Row::Window) == onPhone.Rows().end());
  onPhone.Update(0.01f, {MenuButton::kUp, 0, MenuButton::kUp});
  CHECK(onPhone.Focus() == Row::Defaults && onPhone.Update(0.01f, {MenuButton::kA, 0, MenuButton::kA}).changed && now == phone.usual);
}

static TextPart To(const std::string& name, int id, Parts more = {}) {
  more.push_back(Value("targetid", id));
  return Event(name, std::move(more));
}
static void Add(LinkedLevel& level, int id, const std::string& picture, float y, Parts links) {
  LinkedLevel::Object& object = level.objects.emplace_back();
  auto type = std::make_shared<LinkedLevel::Type>();
  type->code = "Widget";
  type->widget = Group("actor", {});
  object.type = type;
  object.id = static_cast<std::uint32_t>(id);
  object.position = {0, y, 0};
  object.place[1][3] = y;
  object.widget = Group("actor_variables", {Words("w_bm", picture)});
  object.links = ReadLinks(Group("actor", std::move(links)));
}

static void TestEntry() {
  const auto pressed = [] { return Cause("CoBu", {Value("agc", 0x40)}); };
  LinkedLevel level;
  level.objects.emplace_back().type = std::make_shared<LinkedLevel::Type>();
  CHECK(!AddGraphicsEntry(level, 6.5f) && level.objects.size() == 1);
  Add(level, 5, "$/Data/Textures\\FrontEnd\\Opt_Default-Dark.tga", 4, {LinkOf(pressed(), {To("Unhide", 9)}), LinkOf(Cause("Focus", {Value("c", 1)}), {To("ChCh", 6)})});
  Add(level, 6, "$/Data/Textures\\FrontEnd\\Opt_Default-Light.tga", 4, {});
  Add(level, 7, "$/Data/Textures\\FrontEnd\\Opt_SaveOptions-Dark.tga", -12,
      {LinkOf(pressed(), {To("Name.", 3, {Words("name", "fade out")}), To("Level", 7, {Value("do", 1), Words("ln", "$/Data/Levels/SaveOptions\\SaveOptions.atr")})})});
  Add(level, 8, "", 0, {LinkOf(Cause("Name", {Words("name", "slide all")}), {To("Name.", 5, {Words("name", "slide")}), To("Name.", 7, {Words("name", "slide")})})});
  CHECK(AddGraphicsEntry(level, 6.5f) && level.objects.size() == 7);
  const LinkedLevel::Object& entry = level.objects[5];
  const LinkedLevel::Object& glow = level.objects[6];
  CHECK(entry.id == 9 && glow.id == 10 && entry.position[1] < 0 && entry.place[1][3] == entry.position[1]);
  CHECK(entry.widget->Find("w_bm")->text == "port\\settings-dark.tga" && glow.widget->Find("w_bm")->text == "port\\settings-light.tga");
  int levels = 0;
  for (const Link& link : entry.links.All())
    for (const LinkEvent& event : link.events) {
      CHECK(event.kind != EventKind::Unhide && event.kind != EventKind::Name && (event.id == 9 || event.id == 10));
      if (event.kind == EventKind::Level)
        levels += event.parameters.Text("ln") == kGraphicsPage && event.parameters.Integer("do") == 0x10;
    }
  CHECK(levels == 1);
  const auto& told = level.objects[4].links.All()[0].events; // the message goes to the new one, too, but only once
  CHECK(told.size() == 3 && told[0].id == 5 && told[1].id == 9 && told[2].id == 7);
}

static void TestWord() {
  // Pictures in which each column has its own colour
  const auto read = [](const std::string& name) -> std::optional<Texture> {
    Texture texture;
    texture.width = name.find("back") != std::string::npos ? 512 : 256;
    texture.height = 64;
    texture.pixels.assign(TextureLevelSize(texture.format, texture.width, texture.height), 200);
    return texture;
  };
  for (const char* name : {"port\\settings-dark.tga", "port\\italian\\settings-dark.tga",
                            "port\\graphics-dark.tga", "port\\french\\graphics-light.tga", "port\\german\\graphics-light.tga", "port\\spanish\\graphics-dark.tga", "port\\italian\\graphics-dark.tga",
                           "port\\mods-dark.tga", "port\\german\\mods-light.tga", "port\\italian\\mods-light.tga"}) {
    CHECK(IsMadeWord(name));
    const auto word = MakeWord(name, read);
    CHECK(word && word->height == 64 && word->width >= 256 && word->width < 330 && word->pixels.size() == TextureLevelSize(word->format, word->width, word->height));
  }
  for (const char* name : {"port\\french\\settings-light.tga", "port\\german\\settings-dark.tga", "port\\spanish\\settings-light.tga"}) { // long: smaller, not thinner
    const auto word = MakeWord(name, read);
    CHECK(word && word->width >= 330 && word->height == word->width / 4);
  }
  CHECK(!IsMadeWord("data\\textures\\frontend\\opt_ok-dark.tga"));
  CHECK(!MakeWord("port\\graphics-dark.tga", [](const std::string&) { return std::optional<Texture>(); }));
  CHECK(!MakeWord("port\\graphics-dark.tga", [](const std::string&) { return std::optional<Texture>(Texture()); }));
}

// A word that replaces only an English one, and a disc without translated letters
static void TestWrongWord() {
  const std::string folder = "data\\textures\\frontend\\", name = folder + "spanish\\opt_corrupt-dark.tga";
  bool isTranslated = false;
  const auto read = [&](const std::string& picture) -> std::optional<Texture> {
    Texture texture;
    texture.width = picture.find("back") != std::string::npos ? 512 : 256;
    texture.height = 64;
    texture.pixels.assign(TextureLevelSize(texture.format, texture.width, texture.height), isTranslated && picture.find("spanish") != std::string::npos ? 90 : 200);
    return texture;
  };
  CHECK(IsMadeWord(name) && MakeWord(name, read));
  CHECK(!MakeWord(folder + "spanish\\opt_on-light.tga", read)); // its accent comes from a Spanish word, which is English here
  isTranslated = true;
  CHECK(!MakeWord(name, read));
  const auto yes = MakeWord(folder + "spanish\\opt_on-light.tga", read);
  CHECK(yes && yes->width == 128 && yes->height == 64);
}

int main() {
  TestFile();
  TestPage();
  TestEntry();
  TestWord();
  TestWrongWord();
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}
