// Tests what hands out the texts of the credits.
#include "link_builder.hpp"
#include "menu/text_iterator.hpp"

#include <cstdio>
#include <string>
#include <vector>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { \
    if (!(condition)) { \
      std::printf("Line %d: this is wrong: %s\n", __LINE__, #condition); \
      ++failures; \
    } \
  } while (false)

int main() {
  const TextIterator::Numbers numbers = [](const std::string& file) {
    return file == "data\\text\\one.txm" ? std::vector<int>{1, 2, 3, 4, 5, 6, 13} : file == "data\\text\\two.txm" ? std::vector<int>{1} : std::vector<int>{};
  };
  TextIterator texts;
  texts.Apply(Group("actor_variables", {Value("tic", 1)}));
  texts.Apply(Group("actor_variables", {Value("tic", 4), Words("timf", "$\\Data\\Text\\One.txm")}));
  texts.Start(numbers);

  // One group of four after the other; there is none at 9.
  CHECK(texts.Hear("Next", numbers).tell == "More");
  CHECK(texts.Hear("Set", numbers).text == 1 && texts.Hear("Set+3", numbers).text == 4 && texts.File() == "data\\text\\one.txm");
  CHECK(texts.Hear("next", numbers).tell == "More" && texts.Hear("Set+1", numbers).text == 6);
  CHECK(texts.Hear("Next", numbers).tell == "More" && texts.Hear("Set", numbers).text == 13);
  CHECK(texts.Hear("Next", numbers).tell == "Done");

  // Another file, and one that does not exist
  const auto reset = texts.Hear("Reset: $\\Data\\Text\\Two.txm", numbers);
  CHECK(reset.tell.empty() && reset.text == 0 && texts.File() == "data\\text\\two.txm");
  CHECK(texts.Hear("Next", numbers).tell == "More" && texts.Hear("Set", numbers).text == 1);
  CHECK(texts.Hear("Next", numbers).tell == "Done");
  texts.Hear("Reset: $\\Data\\Text\\Three.txm", numbers);
  CHECK(texts.Hear("Next", numbers).tell == "Done");
  CHECK(texts.Hear("FadeIn", numbers).tell.empty());

  if (failures == 0)
    std::printf("All tests passed\n");
  return failures != 0;
}
