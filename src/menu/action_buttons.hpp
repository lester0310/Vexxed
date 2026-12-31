// Which picture stands for a button in the texts and menus while the player uses the buttons of the Android app. Those show moves and no
// letters, so "press A" would mean nothing there: the picture is the one that the player finds on the screen at that moment. With a
// controller or a keyboard, the pictures of the disc stay. Without graphics; video/touch_overlay draws them.
#pragma once

#include "files/console.hpp"
#include "input/touch_hints.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <variant>

namespace vexxed {

// Both are set once a frame: the player uses the buttons of the app; and those for Vexx are on the screen now, not only a tap anywhere
inline bool showsActions = false, showsPlayButtons = false;
// Also once a frame: the menus are only tapped, so they need no hints such as "A Accept". While a controller is connected they show them.
inline bool tapsMenus = false;

// The four round buttons of the connected controller. The pictures of each disc are those of its own console, so the one to show is that
// with the same letter or sign, or else that at the same place.
struct ControllerButtons {
  enum class Label : std::uint8_t { None, A, B, X, Y, Cross, Circle, Square, Triangle };
  std::array<Label, 4> labels{};             // of those above, to the right, below and to the left
  std::array<std::uint8_t, 4> answers{0, 1, 2, 3}; // which of them is Y, X, A and B for the game
  std::uint8_t attack = 3;                   // with the layout that the player has chosen
};
inline std::optional<ControllerButtons> controllerButtons; // nothing: there is no controller
// Which of the pictures of buttons in the texts of this disc to draw for the picture `button` of a text, both from 0. With a controller,
// it is the button that the port uses, which is not always that of the original. `isQuestion`: the text is one, and its buttons are the answers
int PictureInText(Console disc, std::string_view file, int number, int button, bool isQuestion);

using ActionPicture = std::variant<TouchIcon, TouchSign>;

// For the picture `button` of a text, from 0 (see Messages::Letter::ButtonOf). The same button does different things, so it depends on the
// text: its file and its number there, which are the same in all languages. An empty name: a text of its own.
ActionPicture ActionInText(std::string_view file, int number, int button);
// For one of the answers of a question, from 1 to 4: Y, X, A, B
// The training level also shows its moves in a box: a widget for each button, with one of the pictures of buttons. Its name says to which
// lesson it belongs, and so which text explains the move.
struct LessonPicture {
  int number, button; // see ActionInText; the file is kLessonTexts
};
constexpr std::string_view kLessonTexts = "addendum.txm";
std::optional<LessonPicture> FindLessonPicture(std::string_view widget, std::string_view picture);
// The sign between two buttons of such a box, if the thumb slides from the first to the second: "+", or a comma
bool IsSlideSign(std::string_view widget);

// The words in front of the buttons: "Move" or "Hold". Translated ones can be too long for their place.
bool IsLessonLabel(std::string_view widget);
// "Down", for "Hold down". In the other languages it says the direction, and lies on the word before it.
bool IsLessonDown(std::string_view widget);

ActionPicture ActionOfAnswer(int choice);

// The bits of MenuButton that the picture of a button in a menu stands for; 0: it is none
std::uint32_t MenuButtonOn(std::string_view picture);
ActionPicture ActionInMenu(std::uint32_t button);
// For A in a level, such as at the door of a world: the button Jump, or a tap
ActionPicture ActionInLevel();

} // namespace vexxed
