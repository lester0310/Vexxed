// Tests of the compiled texts that can be changed and written again, with files made here.
#include "files/compiled_text.hpp"
#include "files/text_document.hpp"

#include <cstdio>
#include <string>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

using Bytes = std::vector<std::uint8_t>;

static const Bytes kFile = {
    1, 'a', 't', 'i',
    0x42, 0, 32, 5, 'A', 'c', 't', 'O', 'r', 0, 2, 'x', 'y', 0, // a group with a text
    0x45, 1, 1, 2, 'I', 'D', 0, 100,
    0xCA, 1, 0, 0, 0, 4, 1, 'F', 0, 0x3F, 0xC0, 0, 0, // more bytes for the size than it needs
    0x05, 1, 1, 'N', 0,                               // no size
    0x4B, 1, 3, 1, 'T', 0, 'h', 'i', 0,               // a text
};

static Bytes Fixed() { // with the right size of the group
  Bytes file = kFile;
  file[6] = static_cast<std::uint8_t>(file.size() - 14);
  return file;
}

static void TestSameBytes() {
  std::string error;
  const auto document = TextDocument::Read(Fixed(), error);
  CHECK(document);
  if (!document)
    return;
  CHECK(document->Write() == Fixed());
  const TextNode& actor = document->parts.at(0);
  CHECK(actor.name == "ActOr" && actor.text == "xy" && actor.parts.size() == 4);
  CHECK(actor.Find("id") && actor.Find("id")->Number() == 100);
  CHECK(actor.Find("f")->Number() == 1.5 && actor.Find("t")->Text() == "hi" && actor.Find("n")->Numbers().empty());
  CHECK(!actor.Find("i") && !actor.Find("idx"));

  Bytes counted = {1, 'a', 't', 'r', 0xA1, 0, 0, 0, 0, 7, 1, 'G', 0}; // a count that does not fit its contents
  CHECK(TextDocument::Read(counted, error)->Write() == counted);
}

static void TestDamaged() {
  std::string error;
  const Bytes good = Fixed();
  CHECK(!TextDocument::Read({}, error) && !TextDocument::Read({2, 'a', 't', 'i'}, error));
  for (std::size_t size = 5; size < good.size(); ++size)
    CHECK(!TextDocument::Read(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)), error));
  Bytes deep = {1, 'a', 't', 'i'};
  for (int i = 0; i < 40; ++i) {
    const auto rest = static_cast<std::uint8_t>((39 - i) * 5);
    deep.insert(deep.end(), {0x41, 0, rest, 0, 0});
  }
  CHECK(!TextDocument::Read(deep, error));
}

static void TestChanges() {
  std::string error;
  auto document = TextDocument::Read(Fixed(), error);
  TextNode& actor = document->parts.at(0);
  actor.Find("id")->SetNumbers({300}); // no longer fits in one byte
  CHECK(actor.Find("id")->Kind() == TextNode::kShort && actor.Find("id")->Number() == 300);
  actor.Find("id")->SetNumbers({-40000});
  CHECK(actor.Find("id")->Kind() == TextNode::kLong && actor.Find("id")->Number() == -40000);
  actor.Find("f")->SetNumbers({1, -2.5, 3});
  actor.Find("t")->SetText(std::string(300, 'z')); // the sizes of it and of the group need two bytes now
  actor.parts.push_back(TextNode::Group("Vars", {TextNode::Whole("a", 7, 2), TextNode::Words("b", "w", 2)}, 1));
  const auto again = TextDocument::Read(document->Write(), error);
  CHECK(again);
  if (!again)
    return;
  const TextNode& read = again->parts.at(0);
  CHECK(read.Find("f")->Numbers() == std::vector<double>({1, -2.5, 3}));
  CHECK(read.Find("t")->Text() == std::string(300, 'z') && read.Find("id")->Number() == -40000);
  CHECK(read.Find("vars")->count == 2 && read.Find("vars")->Find("A")->Number() == 7);
  // The reader of the game's rules understands it too.
  const auto parts = ParseCompiledText(document->Write(), error);
  CHECK(parts && parts->at(0).Find("vars") && parts->at(0).Find("vars")->Find("b")->text == "w");
}

int main() {
  TestSameBytes();
  TestDamaged();
  TestChanges();
  if (failures == 0)
    std::printf("All tests passed.\n");
  return failures == 0 ? 0 : 1;
}
