// What the program has to do differently on some systems.
#pragma once

namespace vexxed {

// Call first. On Android nobody sees stdout and stderr, so their lines go to the log of the system, with the tag "Vexxed".
void PreparePlatform();

} // namespace vexxed
