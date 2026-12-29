// Vexxed: program entry. Opens a window through Aurora and runs the game.
#include "app/disc_change.hpp"
#include "app/program.hpp"

#include <aurora/main.h>

int main(int argc, char* argv[]) {
  return vexxed::RestartForDiscChange(vexxed::RunProgram(argc, argv), argc, argv);
}
