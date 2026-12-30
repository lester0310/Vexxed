// How much can still be drawn in this frame.
//
// Aurora has a fixed amount of memory for each frame, and ends the program when it is full. The game's own models never come close, but the
// models of a mod can be large, and stand in many places. What does not fit is left out.
#pragma once

#include <cstddef>

namespace vexxed {

// Call it at the start of each frame.
void StartDrawBudget();
// Changes with each call of it. What has been drawn from before that is no longer needed.
unsigned DrawnFrame();

// Whether this still fits, and if so, takes it. `bytes`: of the commands for the graphics chip
bool TakeCommands(std::size_t bytes);
// The same for lists of points, which the commands select from
bool TakeLists(std::size_t bytes);

// How much of it this frame has asked for until now, 1: all. More than 1: something was left out.
// How much more says nothing, because what does not fit can ask several times.
float DrawnShare();

// Whether Aurora has built all that the frames so far need. Until then, it leaves out what is drawn with the missing materials.
bool IsEverythingPrepared();

} // namespace vexxed
