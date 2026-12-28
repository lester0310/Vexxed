// A camera that flies freely through a level. Only the calculation, so that it can be tested without a window.
#pragma once

#include "files/matrix.hpp"

#include <array>
#include <cstdint>

namespace vexxed {

// What the player asks for, for this camera and for Vexx. From -1 to 1, except where it says otherwise.
struct CameraControls {
  float forward = 0, right = 0, up = 0;
  float turnRight = 0, turnUp = 0;               // as long as a key or stick is held
  float degreesRight = 0, degreesUp = 0;         // at once, from the mouse
  bool fast = false;
  float speedSteps = 0;                          // more than 0: faster from now on
  bool reset = false;                            // back to the first view
  bool changeWalls = false;                      // turns on or off that walls stop the camera
  bool changeView = false;                       // shows the solid surfaces, or again the level
  bool changePlaying = false;                    // from Vexx to the flying camera, and back
  bool changeTimes = false;                      // shows what each part of a frame costs, or hides it
  bool jump = false;                             // pressed just now
  bool jumpHeld = false;
  bool crouchHeld = false;
  bool attack = false;                           // pressed just now
  bool attackHeld = false;
  bool look = false;                             // pressed just now: looks around over his shoulder, or ends that
  bool goBehind = false;                         // pressed just now: the camera goes behind Vexx
  bool claws = false;                            // pressed just now: lights them, or puts them out
  float flyUp = 0;                               // Vexx, with the cheat: R is up and L is down
  bool flyFast = false, flyByAxes = false;
  bool flyToggle = false;                        // pressed just now: N or L+R when Fly mode cheat is enabled
  bool changeModel = false;                      // pressed just now: J; Vexx looks as in the movies, or as usual again
  bool toggleFullscreen = false;                 // pressed just now: F10
  bool controllerUnplugged = false;              // active controller disconnected on this frame
  bool confirm = false; // Enter, Space or Start, to skip a movie
  float swim = 0;                                // how far the button is pressed, from 0 to 1
  bool slowly = false;                           // walk instead of run, for keys, which have no half way
  std::uint32_t menu = 0;                        // buttons that are held, for menus: a sum of MenuButton

  // Whether the player wants to move the camera
  bool IsActive() const {
    return forward != 0 || right != 0 || up != 0 || turnRight != 0 || turnUp != 0 || degreesRight != 0 || degreesUp != 0;
  }
};

// The numbers of the buttons in the links of menus. Bit 0 is button 1 there. The names were found by comparing the links with the
// pictures of buttons beside them.
namespace MenuButton {
constexpr std::uint32_t kLeft = 1, kRight = 2, kUp = 4, kDown = 8, kY = 0x10, kX = 0x20, kA = 0x40, kB = 0x80, kL = 0x300, kR = 0xC00,
                        kStickLeft = 0x2000, kStickRight = 0x4000, kStickUp = 0x8000, kStickDown = 0x10000,
                        kBack = 0x400000, kStart = 0x800000, kAny = 0x1000000,
                        kPause = 0x2000000; // the key Escape; not known to the links
}

struct FlyingCamera {
  std::array<float, 3> eye{};
  float degrees = 0; // around the vertical axis: 0 looks towards larger z, 90 towards larger x
  float tilt = 0;    // degrees upwards
  float speed = 10;  // a second; Vexx is about 1.5 high

  // Continues from a camera that does not lean to a side.
  static FlyingCamera FromView(const Matrix& view, float speed);

  void Move(const CameraControls& controls, float seconds);

  // From the level to the camera
  Matrix View() const;
};

} // namespace vexxed
