// Tests of the texts at the bottom of the screen: their lines, when their letters come, and who is told.
#include "menu/messages.hpp"

#include <cmath>
#include <cstdio>
#include <string>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static Font MakeFont() {
  Font font;
  font.letters.assign(256, {20, 28, 0, 0, 1, 1}); // 15 wide on the screen, so 24 letters fit into a line
  return font;
}
static std::string Read(const Messages& messages) {
  std::string text;
  float y = 0;
  for (const auto& letter : messages.Letters()) {
    if (letter.y > y + 1)
      text += '/';
    y = letter.y;
    text += Messages::Letter::ButtonOf(letter.letter) >= 0 ? '#' : letter.letter;
  }
  return text;
}

struct Show {
  Font font = MakeFont();
  Messages messages{font, font};
  std::vector<int> answers;
  std::optional<std::size_t> last;
  void Run(float seconds, Messages::Buttons buttons = {}) {
    for (int i = 0; i < std::lround(seconds * 60); ++i) {
      for (const auto& told : messages.Update(1 / 60.0f, buttons)) {
        answers.push_back(told.answer);
        last = told.object;
      }
      buttons.isPressed = false;
      buttons.choice = 0;
    }
  }
};

static void TestTimed() {
  Show show;
  show.messages.Add({"Hello", {}, {}, 7, false, false, false, false, 1});
  show.messages.Add({"World", {}, {}, 8});
  show.Run(0.4f);
  CHECK(show.messages.Letters().empty()); // it waits for half a second
  CHECK(show.messages.Box() > 0.5f && !show.messages.HasController());
  show.Run(0.22f);
  CHECK(!show.messages.Letters().empty() && show.messages.Letters()[0].isOld);
  show.Run(0.9f);
  CHECK(Read(show.messages) == "Hello" && !show.messages.Letters()[4].isOld);
  CHECK(show.answers.empty());
  show.Run(0.6f);
  CHECK(show.answers == std::vector<int>{Messages::kOver} && show.last == 7u);
  show.Run(1.5f);
  CHECK(Read(show.messages) == "World");
  show.Run(3); // without a time, 3 seconds
  CHECK(show.answers.size() == 2 && show.last == 8u && !show.messages.Now());
  show.Run(1.1f);
  CHECK(show.messages.Box() == 0);
  show.messages.Add({"Never", {}, {}, 9});
  show.Run(1);
  show.messages.Clear();
  show.Run(1);
  CHECK(show.answers.size() == 2 && !show.messages.Now());
}

static void TestButton() {
  Show show;
  Message message{"Press <3> now<pause>and jump", {}, {}, 1, true};
  show.messages.Add(message);
  show.Run(3);
  CHECK(Read(show.messages) == "Press#now" || Read(show.messages) == "Press # now");
  CHECK(show.messages.HasController() && show.answers == std::vector<int>{Messages::kWaits});
  show.Run(0.1f, {true, true});
  show.Run(2);
  CHECK(show.answers == (std::vector<int>{Messages::kWaits, Messages::kGoesOn}));
  CHECK(Read(show.messages).ends_with("and jump"));
  show.Run(20);
  CHECK(show.messages.Now()); // it stays until the button
  show.Run(0.1f, {true, true});
  CHECK(!show.messages.Now() && show.messages.HasController());
  show.Run(0.6f);
  CHECK(!show.messages.HasController() && show.answers.back() == Messages::kOver);
}

static void TestLines() {
  Show show;
  // 3 lines fit. The fourth moves the first one up.
  show.messages.Add({"aaaaaaaaaaaaaaaaaaaa bbbbbbbbbbbbbbbbbbbb cccccccccccccccccccc dddd", {}, {}, 1, false, true});
  show.Run(1.2f);
  CHECK(Read(show.messages).starts_with("aaaaaaaaaaaaaaaaaaaa/bbbbb"));
  show.Run(1.2f);
  CHECK(Read(show.messages) == "bbbbbbbbbbbbbbbbbbbb/cccccccccccccccccccc/dddd");
  for (const auto& letter : show.messages.Letters())
    CHECK(letter.x < Messages::kWidth && letter.y >= -1 && letter.y < Messages::kHeight);

  Show pages;
  pages.messages.Add({"aaaaaaaaaaaaaaaaaaaa bbbbbbbbbbbbbbbbbbbb cccccccccccccccccccc dddd", {}, {}, 1, true, true, false, true});
  pages.Run(3);
  CHECK(pages.answers == std::vector<int>{Messages::kWaits} && !Read(pages.messages).ends_with("dddd"));
  pages.Run(0.05f, {true, true});
  pages.Run(2);
  CHECK(Read(pages.messages).ends_with("dddd"));
}

static void TestOwnPages() {
  Show show;
  Message message{"one<pause>two<pause>three", {}, {}, 1, true, true, false, true};
  message.pausesStartPages = true;
  show.messages.Add(message);
  for (const char* const page : {"one", "two", "three"}) { // each stands alone
    show.Run(3);
    const std::string text = Read(show.messages);
    CHECK(text.starts_with(page) && text.find_first_not_of('/', std::string_view(page).size()) == std::string::npos && show.messages.WaitsForButton());
    show.Run(0.05f, {true, true});
  }
  show.Run(0.6f);
  CHECK(!show.messages.Now());
}

static void TestChoice() {
  Show show;
  show.messages.Add({"Yes or no?<respond 3 4>", {}, {}, 1, true});
  show.Run(3, {false, false, 0});
  show.Run(0.1f, {false, false, 1}); // not one of them
  CHECK(show.messages.Now() && show.messages.Awaits(3) && show.messages.Awaits(4) && !show.messages.Awaits(1));
  show.Run(0.1f, {false, false, 4});
  CHECK(!show.messages.Now() && show.answers == (std::vector<int>{Messages::kFirstChoice + 3, Messages::kOver}));
}

static void TestNormalizeCharacter() {
  CHECK(NormalizeCharacter('A') == 'A' && NormalizeCharacter('z') == 'z');
  CHECK(NormalizeCharacter(static_cast<char>(0xE9)) == 'e'); // é -> e
  CHECK(NormalizeCharacter(static_cast<char>(0xC0)) == 'A'); // À -> A
  CHECK(NormalizeCharacter(static_cast<char>(0xF1)) == 'n'); // ñ -> n
  CHECK(NormalizeCharacter(static_cast<char>(0xFC)) == 'u'); // ü -> u
  CHECK(NormalizeCharacter(static_cast<char>(0xDF)) == 's'); // ß -> s
}

int main() {
  TestNormalizeCharacter();
  TestTimed();
  TestButton();
  TestLines();
  TestOwnPages();
  TestChoice();
  std::printf(failures == 0 ? "All tests passed.\n" : "%d checks failed.\n", failures);
  return failures != 0;
}
