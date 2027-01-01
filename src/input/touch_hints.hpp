// What the buttons for fingers would do right now. The game fills this in once a frame (Vexx::ButtonHints, and the scene for the
// power); the buttons only show it. They decide nothing: a faded button still sends its press, and the game says no.
#pragma once

#include <cstdint>
#include <vector>

namespace vexxed {

// The pictures on the buttons. The order is that of the files, see kTouchIconNames.
enum class TouchIcon : std::uint8_t {
  Jump, HighJump, LongJump, WallJump, PullUp, Leap, StoneJump, HopOut,
  Slash, Uppercut, DashUppercut, Kick, Fireball, Throw, LetGo, Swim, Use, Lift,
  Crouch, GroundBlast, Dive,
  Claws, Ignite,
  Fly,
  Count
};
// A file of each in touch-icons of the Android app, with .png at its end. One in the folder touch-icons of the player counts more.
// Without both, the button shows a simple sign.
constexpr const char* kTouchIconNames[] = {"jump", "high", "long", "wall", "pull", "leap", "stonejump", "hop", "slash", "upper", "dash", "kick",
                                           "fire", "throw", "drop", "swim", "open", "carry", "crouch", "blast", "dive", "claws", "ignite", "fly"};

// Signs for what is no button: the stick, a finger that drags the camera, a tap anywhere, and the pages to both sides
enum class TouchSign : std::uint8_t { Stick, Drag, Tap, Left, Right };

// What a picture is about: the color of its button
enum class TouchColor : std::uint8_t { Attack, Jump, Ground, Water, Power, Fire, Stone };
constexpr TouchColor ColorOf(TouchIcon icon) {
  switch (icon) {
  case TouchIcon::Jump: case TouchIcon::HighJump: case TouchIcon::LongJump: case TouchIcon::WallJump: case TouchIcon::PullUp: case TouchIcon::Leap: case TouchIcon::Fly:
    return TouchColor::Jump;
  case TouchIcon::StoneJump: return TouchColor::Stone;
  case TouchIcon::HopOut: case TouchIcon::Swim: case TouchIcon::Dive: return TouchColor::Water;
  case TouchIcon::Fireball: return TouchColor::Fire;
  case TouchIcon::Throw: case TouchIcon::LetGo: case TouchIcon::Use: case TouchIcon::Lift: case TouchIcon::Crouch: case TouchIcon::GroundBlast:
    return TouchColor::Ground;
  case TouchIcon::Claws: case TouchIcon::Ignite: return TouchColor::Power;
  default: return TouchColor::Attack;
  }
}

// An answer to a question of somebody, to be tapped: its place on the screen, and which one it is, from 1 to 4: Y, X, A, B
struct TouchAnswer {
  float left, top, right, bottom;
  int choice;
};

struct TouchHints {
  TouchIcon jump = TouchIcon::Jump, attack = TouchIcon::Slash, crouch = TouchIcon::Crouch;
  bool jumpFaded = false, attackFaded = false, crouchFaded = false; // a press would do nothing now
  // He stands or runs, so Crouch and a flick to Jump or Attack give these two moves.
  bool canFlick = false;
  TouchIcon flickJump = TouchIcon::HighJump, flickAttack = TouchIcon::Uppercut;
  bool isRunning = false;   // fast enough for the moves of running
  bool attackSwims = false; // he is in water, where Attack is the button that moves him
  bool isHeld = false;      // something holds him: only the stick helps
  bool hasVexx = false;     // a level with him runs. Without him there are no buttons at all
  bool isWatching = false;  // the player moves neither him nor, say, a sundial, as in a scene: nothing but Pause is shown, and a tap anywhere is A
  bool canFly = false, isFlying = false; // the cheat is on, so there is a button for it; he does it now
  // A lesson teaches to slide the thumb from Crouch to one of these, so a finger of light shows the way
  bool teachesSlideToJump = false, teachesSlideToAttack = false;
  std::vector<TouchAnswer> answers; // while a question waits. Then a tap beside them does nothing.

  // The power of his claws
  float power = 0;    // how many of its parts are full, such as 1.5
  int powerParts = 3; // 100 points each
  bool canIgnite = false, isBurning = false;
  bool powerFaded = true; // he has no claws to light here: in water, as stone, with wings
};

} // namespace vexxed
