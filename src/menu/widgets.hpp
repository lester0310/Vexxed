// The texts and pictures of a menu: where they are on the screen, and which one is next to another. It draws nothing.
//
// Settings of a widget (ACTOR_VARIABLES):
//   W_BM picture; W_T text, or W_TMF and W_TMN file and number of a text, plus the saved value W_THF, W_THI
//   W_FON font; W_FSX, W_FSY its size; W_FC, W_FBC color above and below; W_DSC, W_DSX, W_DSY shadow
//   W_BC, W_BA color of the background; W_XLAY, W_YLAY 0 fills its place, 1 middle, 2 left or above, 3 right or below
//   W_SP bits: 1 can get the focus, 2 its place counts from the middle of the screen, 4 the picture has versions for languages
// In the level it is a flat box. The object with the code "Widget: screen proxy" is the box that becomes the whole screen.
// The rules follow CWidget in Widget.cpp of Vexx Decompiled. None of the menus on the disc has widgets inside of others, so
// that part of its rules is left out.
#pragma once

#include "files/font.hpp"
#include "game/level_links.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct Widget {
  using Color = std::array<std::uint8_t, 3>;
  struct Box {
    float left = 0, top = 0, width = 0, height = 0; // on a screen of 640 x 480
  };

  std::size_t object = LevelLinks::kNone; // its number in the level
  std::string picture; // name of the file; empty: none
  std::string text, textFile, valueFile, font;
  int textNumber = 0, valueNumber = 0;
  struct Substitution { // CTextSubstitution: replaces a marker (w_subm) or printf code (%i, %2i) with a saved value
    std::string marker, file;
    int number = 0;
  };
  std::vector<Substitution> substitutions; // W_SUB / W_SUBM / W_SUHF / W_SUHI
  float letterWidth = 1, letterHeight = 1, shadowX = 0, shadowY = 0;
  Color upper{}, lower{}, shadow{}, background{}; // black for the first two: not set
  float backgroundOpacity = 0;
  int alignX = 0, alignY = 0;
  bool canHaveFocus = false, fromMiddle = false, isTranslated = false;
  bool isAstaran = false; // a text appears in the letters of the Astarans first, and then turns into the usual ones
  std::array<float, 4> cut{}; // the part of the picture that is shown: left, top, right, bottom; all of it if left is right
};

class Widgets {
public:
  // What is written on it, and in which font; null: nothing
  struct Writing {
    std::string text;
    const Font* font = nullptr;
  };
  using Write = std::function<Writing(const Widget&)>;

  Widgets(const LinkedLevel& level, Write write);

  const std::vector<Widget>& All() const { return m_all; }
  // In the order in which they are drawn: the farthest first
  std::vector<std::size_t> Order(const LevelLinks& links) const;
  const Widget* Find(std::size_t object) const;
  // The event "Wdgt."
  void Change(std::size_t object, const LinkParameters& parameters);
  void SetText(std::size_t object, const std::string& file, int number);
  void SetFocusable(std::size_t object, bool canHaveFocus);

  Widget::Box Place(const Widget& widget, const LevelLinks& links) const;
  // The size of the letters
  static std::array<float, 2> LetterSize(const Widget& widget, const LevelLinks& links);
  std::size_t FindFocus(std::size_t from, LevelLinks::FocusWay way, float tolerance, bool goesAround, const LevelLinks& links) const;
  Writing GetWriting(const Widget& widget) const { return m_write(widget); }

private:
  const LinkedLevel& m_level;
  Write m_write;
  std::vector<Widget> m_all;
  std::optional<std::size_t> m_screen; // the object
};

} // namespace vexxed
