// Tests of the corrections to the translated texts. No game file is needed.
#include "files/text_corrections.hpp"

#include <cstdio>
#include <set>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void TestText() {
  CHECK(CorrectText("a bad cat, a bad dog", "bad", "good") == "a good cat, a good dog");
  CHECK(CorrectText("the end", "the end", "the end.") == "the end.");
  CHECK(CorrectText("the end.", "the end", "the end.") == "the end."); // another disc already has it right
  CHECK(CorrectText("the end. the end", "the end", "the end.") == "the end. the end.");
  CHECK(CorrectText("one two", "one ", "") == "two");
  CHECK(CorrectText("same", "other", "x") == "same" && CorrectText("same", "", "x") == "same" && CorrectText("", "a", "b").empty());
}

static void TestTexts() {
  GameTexts texts{{47, "Continuar"}, {48, "Giro al Eje"}};
  CorrectTexts("data\\text\\addendum.txm", texts);
  CorrectTexts("data\\text\\german\\addendum.txm", texts);
  CorrectTexts("data\\text\\spanish\\game.txm", texts);
  CHECK(texts.at(48) == "Giro al Eje");
  CorrectTexts("Data/Text/Spanish/Addendum.txm", texts);
  CHECK(texts.at(47) == "Continuar" && texts.at(48) == "Volver al centro");
  GameTexts places{{6, "Dolchfels"}, {7, "Tempel von\nNanyk"}}; // were in each other's place
  CorrectTexts("data\\text\\german\\zones.txm", places);
  CHECK(places.at(6) == "Tempel von\nNanyk" && places.at(7) == "Dolchfels");
}

// Whatever happens, no text is lost, and one without a correction stays the same.
static void TestFallback() {
  for (const int language : {3, 4, 6, 7})
    for (const TextCorrection& one : CorrectionsOf(language)) {
      GameTexts texts{{one.number, TranslateEscapeSequences(one.wrong)}, {9999, "Other"}, {9998, ""}};
      const std::string file = TranslatedName("data\\text\\" + std::string(one.file) + ".txm", language);
      CorrectTexts(file, texts);
      CHECK(texts.size() == 3 && !texts.at(one.number).empty() && texts.at(9999) == "Other" && texts.at(9998).empty());
      GameTexts none{{9999, "Other"}}; // a disc without this text
      CorrectTexts(file, none);
      CHECK(none.size() == 1 && none.at(9999) == "Other");
    }
}

// Every code <...> and %i of the wrong words, in their order
static std::string CodesOf(std::string_view text) {
  std::string codes;
  for (std::size_t i = 0; i < text.size(); ++i)
    if (text[i] == '%')
      codes += text.substr(i, 2);
    else if (text[i] == '<')
      codes += text.substr(i, text.find('>', i) - i);
  return codes;
}

static void TestTables() {
  CHECK(CorrectionsOf(0).empty() && CorrectionsOf(5).empty());
  std::set<std::string_view> changed; // the few that correct a code itself, or give one to a text without any
  for (const int language : {3, 4, 6, 7}) {
    CHECK(!CorrectionsOf(language).empty());
    for (const TextCorrection& one : CorrectionsOf(language)) {
      CHECK(!one.wrong.empty() && one.wrong != one.right && one.number > 0 && !one.file.ends_with(".txm"));
      if (CodesOf(one.wrong) != CodesOf(one.right))
        changed.insert(one.wrong);
      const std::string right = TranslateEscapeSequences(one.right);
      if (right.find('&') != std::string::npos) {
        std::printf("A letter that the fonts do not have: %s\n", right.c_str());
        ++failures;
      }
    }
  }
  CHECK(changed == (std::set<std::string_view>{"<pausa>", "[available]", "[disponible]", "[disponibile]", "[verf&uuml;gbar]", "und danach die <3>-Taste"}));
}

int main() {
  TestText();
  TestTexts();
  TestTables();
  TestFallback();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
