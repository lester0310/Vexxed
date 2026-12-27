// Tests of the archive reader with small archives made here, so that no game file is needed.
#include "files/tree_archive.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>

using vexxed::CleanFileName;
using vexxed::Crc32;
using vexxed::TreeArchive;
using Bytes = std::vector<std::uint8_t>;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void Put(Bytes& out, std::uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8)
    out.push_back(static_cast<std::uint8_t>(value >> shift));
}

static Bytes Pack(const std::map<std::string, std::string>& files) {
  std::map<std::uint32_t, std::string> sorted;
  for (const auto& [name, data] : files)
    sorted[Crc32(name.data(), name.size())] = data;
  Bytes out;
  Put(out, static_cast<std::uint32_t>(sorted.size()));
  std::uint32_t offset = static_cast<std::uint32_t>(4 + sorted.size() * 16);
  for (const auto& [crc, data] : sorted) {
    Put(out, offset);
    Put(out, static_cast<std::uint32_t>(data.size()));
    Put(out, crc);
    Put(out, Crc32(data.data(), data.size()));
    offset += static_cast<std::uint32_t>(data.size());
  }
  for (const auto& [crc, data] : sorted)
    out.insert(out.end(), data.begin(), data.end());
  return out;
}

static std::optional<TreeArchive> Open(const Bytes& bytes, std::string& error) {
  return TreeArchive::Open(
      [&bytes](std::uint32_t offset, void* out, std::uint32_t size) {
        if (offset > bytes.size() || size > bytes.size() - offset)
          return false;
        std::memcpy(out, bytes.data() + offset, size);
        return true;
      },
      static_cast<std::uint32_t>(bytes.size()), error);
}

int main() {
  std::string error;
  CHECK(Crc32("123456789", 9) == 0xCBF43926u); // the standard check value
  CHECK(Crc32("", 0) == 0);
  CHECK(CleanFileName("Data//Levels\\\\A.ATR  ") == "data\\levels\\a.atr");
  CHECK(CleanFileName("") == "");

  const Bytes good = Pack({{"data\\a.txt", "first"}, {"data\\b.txt", ""}, {"game.txt", "third file"}});
  const auto archive = Open(good, error);
  CHECK(archive && archive->Entries().size() == 3);
  if (archive) {
    const auto* entry = archive->Find("Data/A.txt");
    CHECK(entry != nullptr);
    const auto data = entry ? archive->Read(*entry) : std::nullopt;
    CHECK(data && std::string(data->begin(), data->end()) == "first");
    const auto* empty = archive->Find("data\\b.txt");
    CHECK(empty && archive->Read(*empty) && archive->Read(*empty)->empty());
    CHECK(archive->Find("data\\missing.txt") == nullptr);
  }

  Bytes changed = good;
  changed.back() ^= 1;
  if (const auto damaged = Open(changed, error)) {
    const auto bad = std::count_if(damaged->Entries().begin(), damaged->Entries().end(), [&](const auto& e) { return !damaged->Read(e); });
    CHECK(bad == 1);
  } else {
    CHECK(false);
  }

  // The private photo on the disc is left out, by the checksum of its name (third number of an entry) or of its contents
  // (fourth). The files here only borrow these numbers.
  const auto borrow = [&](std::size_t at, std::uint32_t value) {
    Bytes bytes = Pack({{"data\\a.txt", "first"}});
    Bytes number;
    Put(number, value);
    std::copy(number.begin(), number.end(), bytes.begin() + static_cast<std::ptrdiff_t>(at));
    const auto opened = Open(bytes, error);
    return opened ? opened->Entries().size() : 99;
  };
  CHECK(borrow(12, 0x56531A03u) == 0);
  CHECK(borrow(16, 0x5A83176Au) == 0);
  CHECK(borrow(12, 0x3184686Fu) == 0); // its name as the Xbox writes it
  CHECK(borrow(12, 0x56531A04u) == 1);

  CHECK(!Open({}, error));
  CHECK(!Open({0xFF, 0xFF, 0xFF, 0xFF}, error)); // more files than fit
  Bytes outside = good;
  outside[4] = 0xFF; // the first file starts far behind the end
  CHECK(!Open(outside, error));
  Bytes unsorted = good;
  std::swap_ranges(unsorted.begin() + 4, unsorted.begin() + 20, unsorted.begin() + 20);
  CHECK(!Open(unsorted, error));
  const auto none = Open({0, 0, 0, 0}, error);
  CHECK(none && none->Entries().empty() && none->Find("a") == nullptr);

  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
