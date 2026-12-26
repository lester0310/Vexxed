// Reader for the game's lists of saved values (.hst). A value is a number of a file, such as 7 of data\history\options.hst.
// Each line *Value names one, and the number in <> is what it has in a new game:  *Value = "Auto Aim <0>"
// The rules follow History.cpp of Vexx Decompiled.
#pragma once

#include <cstdint>
#include <map>
#include <vector>

namespace vexxed {

struct SavedValue {
  int first = 0;        // in a new game
  bool isSaved = false; // it has the mark "(save)": a saved game holds it
  bool isLasting = false; // it has the mark "(persistent)": it stays when Vexx dies, like those that are saved
};
using SavedValueList = std::map<int, SavedValue>;

// Lines that are not understood are left out.
SavedValueList ParseSavedValues(const std::vector<std::uint8_t>& file);

} // namespace vexxed
