#include "spares.hpp"
#include "level_effects.hpp"

#include <algorithm>

namespace vexxed {

int CountSpares(const std::string& file, int makers) {
  struct Kind {
    const char* folder;
    int count;
  };
  constexpr int kForEach = -1; // one for each object that makes them
  static constexpr Kind kKinds[] = { // the first that fits
      {"\\shard_picked\\", 12},      // each is there for a second
      {"\\pickups\\health\\", 6},
      {"\\level3\\sumo\\", 2},      // the rocks of the Sumo: each flies for 3 seconds
      {"\\shadowwraith\\", 14},     // Yabu makes ten more when fewer than four are left
      {"\\shadowwraith2\\", 20},
      {"\\goobeast\\", 12},          // see Creatures::kMostExtra
      {"\\climbingobstacle\\", 4},  // boulders that fall down a climbing wall: one each 3 seconds, gone after one or two
      {"\\bigfireballs\\big1\\", 2},
      {"\\monsteryabubigfireball\\", 3}, // each flies for a moment
      {"\\mummyball\\", 1},
      {"\\mummycursor\\", 1},
      {"\\smfireball\\", 8},
      {"\\crosshair\\", 8},
      {"\\firedamage\\", 8},
      {"\\warpfireball\\", 1},      // carries him along a path; it has no model, only links and effects
      {"\\vexxfireball\\", 12},     // each flies for up to 4 seconds
      {"\\gauntletcharged\\", 2},   // the fire on both claws
      {"\\jinx\\powerups\\", 1},    // the rock that closes around him, and his wings
      {"\\heartcameraposition\\", 1}, // the camera that goes around Vexx when he takes a heart,
      {"\\devices\\dummyactor\\", 1}, // and what turns it
      {"\\cinema_actors\\", 1},   // the Vexx of the scene in the hub, who throws the power of the first heart
      {"\\pickups\\power\\", 8},    // one for each blow; each is there for a moment
      {"\\multiplayer_ring\\", 64}, // some lie there when the next 20 come, and blows shake more out of the players
      {"\\tracking_fireball\\", 4}, // balls of fire or ice that follow Vexx for up to 8 seconds
      {"\\deathicecube\\", 1},      // the ice around Vexx after such a ball
      {"\\ghost_ship\\cannon_ball\\", 24}, // 9 each 17 seconds, and they roll on until they hit something
      {"\\smashedasteroid\\", 24},  // 8 of each asteroid, for 7 seconds
      {"\\asteroid_smashing\\", 7},
      {"\\w4_boulder_lg_broken\\", 10}, // the pieces of a broken boulder: gone after one or two seconds
      {"\\w4_boulder_md_broken\\", 10},
      {"\\catacombs\\window_", 2},
      {LinkedLevel::kRubble, 36},   // half of each block that Vexx has broken in the Block Puzzle stays in the wall
      {"\\wall_block_pieces\\", 12}, // the other pieces: gone after half a second
      {LinkedLevel::kRottenTile, 64}, // one for each tile of the small game: each is there for 3 seconds
      {"\\screeneffects\\", 1},     // rain, snow and sand before the camera
      {"\\devices\\cannon\\cannonball\\", 12}, // of Vexx's cannon on the airship: each flies for 5 seconds
      {"\\warpfireball_no_links\\", 1}, // the camera follows it into the maze and out again
      {"\\test\\torch\\", 4},       // the pieces of a torch that Vexx has hit: gone after a second
      {"\\galvatron\\", 1},        // parts of the machine in the garden that shine while it attacks
      {"\\explodingrock4\\", 8},   // smoke, and a rock that bursts
      {"\\cylinder_up_ball\\", 1}, // light around a button
      {"\\monsterleg\\monsterleg\\", 1}, // what comes out of Yabu when he changes
      {"\\monsteryabu\\shadow\\", 1}, // on the ground, where he comes down
      {"\\hub\\emitter\\", 2},    // light around a door of the hub that opens: there for a second
      {"\\hub\\emitter_nothub\\", kForEach}, // the same for a rift in a world
      {"\\hub\\portalregion\\", kForEach}, // a rift opens when he comes near
      {"\\hub\\portalexit\\", kForEach},   // and closes when he goes
      {"\\exclamation\\", kForEach},    // over a Shrieker that has seen him
      {"\\soundring2\\", 3 * kForEach}, // around one that screams
      {"\\breathing_sphere\\", 3 * kForEach}, // air under water: each place makes one in 4 seconds, and it lives for 10
      {"\\astani_spiritstone_fragment\\", 2 * kForEach},
      {"\\souljarred_pickedup\\", kForEach},
      {"\\whisperdumb\\", kForEach},    // the light behind a ghost
      {"\\blueglow\\", kForEach},
      {"\\fish_pond\\fake_button\\", 1},
      {LinkedLevel::kHeldGlow, 2},  // at his hands while something holds him,
      {"\\joystick_icon\\", 1},    // and the stick that the player must shake
  };
  for (const Kind& kind : kKinds)
    if (file.find(kind.folder) != std::string::npos)
      return kind.count < 0 ? kind.count * -makers : kind.count;
  const auto isIn = [&](const char* folder) { return file.find(folder) != std::string::npos; };
  constexpr int kMost = 128; // the first level makes 100 shards at once
  return isIn("\\pickups\\") || isIn("\\shardheartget\\") || isIn("\\shards_newdefaults\\") ? std::clamp(makers, 1, kMost) : 0;
}

} // namespace vexxed
