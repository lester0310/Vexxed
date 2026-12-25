// Builds files in the container of the game's models, for the tests.
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using Bytes = std::vector<std::uint8_t>;

inline void Put(Bytes& out, std::uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8)
    out.push_back(static_cast<std::uint8_t>(value >> shift));
}
inline void Put(Bytes& out, float value) { Put(out, std::bit_cast<std::uint32_t>(value)); }
template <typename... Values>
inline Bytes Data(Values... values) {
  Bytes out;
  (Put(out, values), ...);
  return out;
}
inline Bytes Text(const std::string& text) { return Bytes(text.begin(), text.end()); }

// Builds the container. A part without data is a group.
struct Builder {
  struct Item {
    std::string name;
    std::uint32_t parent;
    Bytes data;
  };
  std::vector<Item> items;

  std::uint32_t Add(std::uint32_t parent, const std::string& name, Bytes data = {}) {
    items.push_back({name, parent, std::move(data)});
    return static_cast<std::uint32_t>(items.size() - 1);
  }
  Bytes Finish() const {
    Bytes out = Text("SWAP");
    Bytes contents;
    Put(out, static_cast<std::uint32_t>(items.size()));
    for (const Item& item : items) {
      for (std::size_t i = 0; i < 4; ++i)
        out.push_back(i < item.name.size() ? static_cast<std::uint8_t>(item.name[i]) : 0);
      Put(out, item.parent);
      Put(out, 0xFFFFFFFFu);
      Put(out, 0xFFFFFFFFu);
      Put(out, static_cast<std::uint32_t>(8 + items.size() * 24 + contents.size()));
      Put(out, item.data.empty() ? 0xFFFFFFFFu : static_cast<std::uint32_t>(item.data.size()));
      contents.insert(contents.end(), item.data.begin(), item.data.end());
    }
    out.insert(out.end(), contents.begin(), contents.end());
    return out;
  }
};
