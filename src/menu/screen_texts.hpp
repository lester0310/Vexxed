// Short texts of links on the screen, such as "ROUND 5" (the event "Display message"). Without graphics.
// The rules follow CLinkEventToDisplayMessage in PredefinedLinkEvents.cpp and CTextMessage in CommonSelectMenu.cpp of Vexx Decompiled.
#pragma once

#include "files/links.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace vexxed {

struct ScreenText {
  std::string text;
  float x = 0, y = 0;             // parts of the screen, from its left and upper side
  float partLeft = 0, partUp = 0; // how much of the text is left of there and above it: 0.5 is the half
  float size = 1;
  float left = 0; // seconds; below 0: it stays
};

class ScreenTexts {
public:
  void Show(const LinkParameters& values) {
    constexpr float kParts[] = {0.5f, 0, 1};
    const auto part = [&](const char* name) { // of `HORZ` and `VERT`
      const int number = values.Integer(name);
      return kParts[number == 1 || number == 2 ? number : 0];
    };
    const auto number = [&](const char* name, double usual) { return static_cast<float>(values.Number(name, usual)); };
    m_all.push_back({std::string(values.Text("text")), number("scrx", 0), number("scry", 0), part("horz"), part("vert"), number("scale", 1), number("time", 5)});
  }
  void Update(float seconds) {
    std::erase_if(m_all, [&](ScreenText& one) { return one.left >= 0 && (one.left -= seconds) <= 0; });
  }
  const std::vector<ScreenText>& Get() const { return m_all; }

private:
  std::vector<ScreenText> m_all;
};

} // namespace vexxed
