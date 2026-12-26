// Hands out the texts of a file, one group after the other. The credits at the end of the game use it: each step is a name and the three
// columns below it. Named causes control it, and what it answers goes back to the one who asked.
//
// The rules follow TextIterator.cpp of Vexx Decompiled.
#pragma once

#include "files/compiled_text.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

class TextIterator {
public:
  // The numbers of all texts in this file, in rising order
  using Numbers = std::function<std::vector<int>(const std::string& file)>;

  static bool IsOne(const std::string& code); // of a type of objects

  void Apply(const TextPart& settings); // the ones of its type first, then its own
  void Start(const Numbers& numbers);

  struct Answer {
    std::string_view tell; // this name goes to the one who asked; empty: nothing
    int text = 0;          // he shows this text of File() from now on; 0: no change
  };
  Answer Hear(std::string_view name, const Numbers& numbers);
  const std::string& File() const { return m_file; }

private:
  enum class Order { Forward, Backward, Random };

  Order m_order = Order::Forward;
  std::string m_file;
  int m_first = 0, m_last = 0; // 0: the first and the last one that there is
  int m_step = 1;
  std::vector<int> m_waiting; // the next one is the last
  int m_text = 0;
};

} // namespace vexxed
