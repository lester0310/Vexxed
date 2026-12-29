// Finding the installed game at the start, and changing it to that of another disc: the program closes and starts again with the setup
// screen, as neither the graphics nor the disc can be opened twice.
#pragma once

#include "app/options.hpp"

namespace vexxed {

// Sets the disc of `options` if the command line names none. False when the player closes setup.
bool FindGame(Options& options);
// Ends the program, to start it again for another disc
void AskForDiscChange();
// Call with the result of the program. Starts it again if it was asked for. Returns the result of this run.
int RestartForDiscChange(int result, int argc, char* argv[]);

} // namespace vexxed
