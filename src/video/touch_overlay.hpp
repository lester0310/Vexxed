// Draws the buttons and the stick for fingers. While Vexx is played, each big button shows what it would do now (see TouchHints), the
// power of his claws is a button that fills, and the stick is a shard whose flame the thumb drags.
#pragma once

#include "input/touch_controls.hpp"
#include "menu/action_buttons.hpp"

#include <filesystem>

namespace vexxed {

// The painted pictures of the moves and the film of the shard are made from the game's own files, so they are not part of the program:
// they lie in this folder of the player, as jump.png and so on (see kTouchIconNames), stick-ring.png and stick-flame.png. What is missing
// is drawn with simple signs that are made here. Call it once, before the first frame.
void LoadTouchPictures(const std::filesystem::path& folder);

// On top of everything else. Nothing if they are hidden. `passed`: seconds since the last frame
void DrawTouchControls(const TouchControls& touch, float passed);

// For the texts and menus: a move as it looks on its button, or a sign, around this place. The setting for the opacity of the buttons does
// not count here.
void DrawTouchPicture(const ActionPicture& picture, float x, float y, float radius, float opacity = 1);
// Light behind an answer, so that it looks like something to tap
void DrawTouchAnswer(const TouchAnswer& answer);

} // namespace vexxed
