// Turns solid surfaces into a model, to look at them.
#pragma once

#include "files/collision.hpp"
#include "files/model.hpp"

namespace vexxed {

// Green: flat enough to stand on. Orange: steep. Blue: seen from below. Pink: slippery.
Model MakeVisible(const CollisionMesh& mesh);

} // namespace vexxed
