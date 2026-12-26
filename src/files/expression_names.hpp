// Which facial expressions belong to an animation. This is in the type of the object (.atr), see level.hpp:
//   MODES > MODE > ANIM > MORPH_FILE  the expression that plays together with ANIM_FILE; usually only in films
//   MMDS > MRPH with a name, in it FILE  the expressions that events can show at any time, such as "blink"
//   LINK_LISTS > LINKS with the name of an animation > LINK > CAUSE "Time" with TIME, and EVENTS, in it EVENT "MorphExpr":
//     N name of the expression, M its strength, and in pictures of the expression: A until it is at full strength, S how long it
//     stays, R until it is gone. P changes nothing. TARGETID: it is for another object
// Vexx also blinks from time to time: LINKS > LINK > CAUSE "Setup" with the event "Name." starts the links with this NAME. One of
// them shows the expression and has the same event again. ED seconds later it happens, up to EX more or less.
// The rules follow actor_type_data.cpp, link_event.cpp and CMorphLinkEvent in scene_particles_link_events_suite.cpp of Vexx Decompiled.
#pragma once

#include "compiled_text.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

struct ExpressionNames {
  struct Cue {
    std::string file;
    float time = 0; // seconds from the start of the animation
    float strength = 1;
    float fadeIn = 0, hold = 0, fadeOut = 0; // in pictures of the expression
  };

  std::string file; // plays together with the animation; empty: none
  std::vector<Cue> cues;

  bool IsEmpty() const { return file.empty() && cues.empty(); }

  // `actor`: the whole type, `animation`: its ANIM
  static ExpressionNames Read(const TextPart& actor, const TextPart& animation);
  // The files of the expressions that events can show, by their names in small letters
  static std::map<std::string, std::string> Files(const TextPart& actor);
};

// An expression that comes again and again, at random moments
struct BlinkNames {
  ExpressionNames::Cue cue;
  // In seconds. Each round shows the expression after `delay`, and begins the next round after `again`; `...Range`: up to so much
  // more or less
  float delay = 0, delayRange = 0, again = 0, againRange = 0;

  static std::optional<BlinkNames> Read(const TextPart& actor);
};

} // namespace vexxed
