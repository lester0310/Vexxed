// Reader for the game's lists of saved values (.hst). A value is a number of a file, such as 7 of data\history\options.hst.
// Each line *Value names one, and the number in <> is what it has in a new game:  *Value = "Auto Aim <0>"
// The rules follow History.cpp of Vexx Decompiled.
#pragma once

#include <cstdint>
#include <map>
#include <vector>

namespace vexxed {

// Only those that do not begin with 0. Lines that are not understood are left out.
std::map<int, int> ParseSavedValues(const std::vector<std::uint8_t>& file);

} // namespace vexxed
