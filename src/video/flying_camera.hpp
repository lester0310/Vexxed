// A camera that flies freely through a level. Only the calculation, so that it can be tested without a window.
#pragma once

#include "files/matrix.hpp"

#include <array>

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
  bool confirm = false; // Enter, Space or Start, to skip a movie
  float swim = 0;                                // how far the button is pressed, from 0 to 1
  bool slowly = false;                           // walk instead of run, for keys, which have no half way

  // Whether the player wants to move the camera
  bool IsActive() const {
    return forward != 0 || right != 0 || up != 0 || turnRight != 0 || turnUp != 0 || degreesRight != 0 || degreesUp != 0;
  }
};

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
