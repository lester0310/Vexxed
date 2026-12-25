// Tests of the text reader. The texts are made up, so that no game file is needed.
#include "files/game_text.hpp"

#include <cstdio>

using vexxed::ParseTexts;
using vexxed::TranslateEscapeSequences;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static std::vector<std::uint8_t> Bytes(std::string_view text) { return {text.begin(), text.end()}; }

int main() {
  CHECK(TranslateEscapeSequences("a\\nb\\Tc") == "a\nb\tc");
  CHECK(TranslateEscapeSequences("one\\two") == "one\two"); // the game does this too
  CHECK(TranslateEscapeSequences("x\\sy\\") == "xsy");
  CHECK(TranslateEscapeSequences("f&uuml;r &Aacute;") == "f\x81r \xA6");
  CHECK(TranslateEscapeSequences("&quot;&szlig;") == "\"\xAF");
  CHECK(TranslateEscapeSequences("Q&A; &nothing; &uuml & ") == "Q&A; &nothing; &uuml & ");
  CHECK(TranslateEscapeSequences("").empty());

  std::string error;
  const auto texts = ParseTexts(Bytes("*key = 0\r\n*value = \"unused\"\r\n*KEY = 7\r\n*value = \"a \"b\" = c\"\r\n\r\n"
                                      "*key=9\n*value=\"\"\n*key = 7\n*value = \"second\""), error);
  CHECK(texts && texts->size() == 2);
  CHECK(texts && texts->count(7) == 1 && texts->at(7) == "a \"b\" = c");
  CHECK(texts && texts->count(9) == 1 && texts->at(9).empty());
  CHECK(ParseTexts({}, error) && ParseTexts({}, error)->empty());

  CHECK(!ParseTexts(Bytes("hello"), error));
  CHECK(!ParseTexts(Bytes("*key = x"), error));
  CHECK(!ParseTexts(Bytes("*value = \"no key\""), error));
  CHECK(!ParseTexts(Bytes("*key = 1\n*value = \"open"), error));
  CHECK(!ParseTexts(Bytes("*key = 1\n*value = \""), error));
  CHECK(error == "line 2 of the text file is not valid");

  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
