#include "walked.hpp"

#include "files/tree_archive.hpp" // CleanFileName

#include <cstdio>
#include <sstream>

namespace vexxed::editor {

std::vector<WalkedStep> ReadWalked(const std::string& text, const std::string& level) {
  std::vector<WalkedStep> out;
  std::istringstream lines(text);
  bool isHere = false, isFirst = true;
  for (std::string line; std::getline(lines, line);) {
    if (line.starts_with("l ")) {
      isHere = CleanFileName(line.substr(2)) == CleanFileName(level);
      isFirst = true;
      continue;
    }
    WalkedStep step;
    char kind = 0;
    if (!isHere || std::sscanf(line.c_str(), "%c %f %f %f", &kind, &step.place[0], &step.place[1], &step.place[2]) != 4)
      continue;
    step.kind = kind == 'd' ? WalkedStep::Kind::Death : kind == 'a' ? WalkedStep::Kind::Air : WalkedStep::Kind::Ground;
    step.isFirst = isFirst;
    isFirst = step.kind == WalkedStep::Kind::Death; // the next one is where he begins again
    out.push_back(step);
  }
  return out;
}

} // namespace vexxed::editor
