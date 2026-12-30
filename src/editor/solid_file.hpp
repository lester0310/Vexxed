// Writes the collision of a model that is not from the game, as a .mtf file that both the game and the port can read. The form of the file is
// described in files/collision.hpp.
#pragma once

#include "files/collision.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace vexxed::editor {

// Marks the edges and corners where the surface goes on flat or bends towards whoever stands on it. Without that, Vexx gets caught on the
// edges between the triangles of a floor. The rule is that of the game's own files.
void MarkSmoothEdges(CollisionMesh& mesh);

// Sorts the triangles into a tree of cubes, so that the game only looks at those near an object.
void BuildTree(CollisionMesh& mesh);

// `mesh`: with its tree. `materials`: the text about its materials, or empty. A mesh without triangles gives a model that is not solid.
std::vector<std::uint8_t> WriteSolidFile(const CollisionMesh& mesh, const std::string& materials);

} // namespace vexxed::editor
