// The texts at the bottom of the screen while the player is in a level: what somebody says in a scene, or how to jump.
//
// The event "jmsg" adds one. They wait for each other. Each letter first appears in the old writing of the game's world, and
// then turns into one that can be read. The object that the event names is told when its text is over (cause "Vmsg").
// Without graphics. The rules follow VexxTextMessage.cpp of Vexx Decompiled. See docs/notes/scenes.md.
#pragma once

#include "files/font.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

// TextGroups.cpp NormalizeCharacter: maps accented Latin-1 letters to their plain ASCII base for message width measurement.
char NormalizeCharacter(char c);

struct Message {
  using Color = std::array<std::uint8_t, 3>;
  std::string text;
  Color upper{255, 255, 255}, lower{255, 255, 255}; // each letter fades from one to the other
  std::size_t listener = 0;     // gets the answer
  bool needsButton = false;     // it stays until the player presses A, who cannot move Vexx meanwhile
  bool isFast = false;          // the letters come four times as fast
  bool canBeReplaced = false;   // by the next one
  bool hasPages = false;        // instead of lines that move up
  float seconds = 0;            // that it stays; 0: 3 seconds, or until the button
  std::string file = {};        // where it is from, and its number there; empty: it is no text of the game
  int number = 0;
  bool pausesStartPages = false; // with hasPages: a <pause> leaves the rest of the page empty; else it counts as a space
};

class Messages {
public:
  // The numbers of the cause "Vmsg"
  enum Answer : int { kOver, kWaits, kGoesOn, kFirstChoice };
  struct Told {
    std::optional<std::size_t> object; // nothing: all of them
    int answer;
  };
  struct Letter {
    static constexpr int kButtons = 11;
    // Some codes stand for the picture of a button instead: from 0, or below 0 for a letter
    static int ButtonOf(char letter) {
      const int number = static_cast<unsigned char>(letter) - 0xF1;
      return number < kButtons ? number : -1;
    }
    char letter;
    float x, y;    // from the corner of the box
    float scale;
    bool isOld;    // in the old writing
  };
  struct Buttons {
    bool isHeld = false, isPressed = false; // A
    int choice = 0; // from 1 to 4: Y, X, A, B, pressed now
  };
  static constexpr float kWidth = 360, kHeight = 72, kLineHeight = 21.599998f, kScale = 0.75f;
  static constexpr float kButtonWidth = 38.4f;

  // `font`, `oldFont`: must stay where they are
  Messages(const Font& font, const Font& oldFont) : m_font(font), m_oldFont(oldFont) {}

  void Add(const Message& message);
  void Clear(); // without telling anybody

  std::vector<Told> Update(float seconds, const Buttons& buttons);

  // Whether the player's buttons belong to a text now
  bool HasController() const { return m_restoring > 0 || (m_now && m_now->message.needsButton); }
  std::vector<Letter> Letters() const; // of the text now
  const Message* Now() const { return m_now ? &m_now->message : nullptr; }
  // A question has been shown, and this answer, from 1 to 4, is one that counts
  bool Awaits(int choice) const { return m_now && m_now->isMenu && m_now->shown == m_now->text.size() && m_now->choices[static_cast<std::size_t>(choice - 1)]; }
  bool WaitsForButton() const; // A
  bool ShowsPrompt() const;    // that button blinks
  // How far the box and the text have come up, from 0 to 1
  float Box() const { return Ease(m_box); }
  float Slide() const { return Ease(m_slide); }

private:
  struct Shown {
    Message message;
    std::string text; // with its lines
    std::array<bool, 4> choices{};
    bool isMenu = false, isWaiting = false, isScrolling = false, isOver = false;
    std::size_t shown = 0;
    std::vector<float> times; // when each letter came
    float age = 0, untilNext = 0, held = 0, blinking = 0, scroll = 0;
    int line = 0, topLine = 0, lines = 1;

    bool IsTimed() const { return !message.needsButton || message.seconds > 0; }
  };

  static float Ease(float t);
  Shown Prepare(const Message& message) const;
  void Advance(Shown& text, float seconds, float realSeconds, const Buttons& buttons, std::vector<Told>& told) const;

  const Font& m_font;
  const Font& m_oldFont;
  std::deque<Message> m_waiting;
  std::optional<Shown> m_now;
  bool m_wasReleased = true; // the button, since this text came
  float m_restoring = 0;     // seconds until the player gets the controller back
  float m_box = 0, m_slide = 0;
};

} // namespace vexxed
