// Notices that the controller which the player uses is gone, so that the game can pause.
// After CheckForAndHandleControllersBeingUnplugged in JinxedGame.cpp of Vexx Decompiled. The console then asks for the controller; here
// the player can go on with the keyboard, too, and so nothing happens if that was used last.
#pragma once

namespace vexxed {

class ControllerWatch {
public:
  // Once for each frame. `usesController`, `usesKeys`: the player does something with it now. True in the one frame in which it is gone.
  bool Update(bool isConnected, bool usesController, bool usesKeys) {
    const bool isGone = m_isInUse && !isConnected;
    if (!isConnected || usesKeys)
      m_isInUse = false;
    else if (usesController)
      m_isInUse = true;
    return isGone;
  }

private:
  bool m_isInUse = false;
};

} // namespace vexxed
