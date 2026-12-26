// Builds the parts of links, for the tests.
#pragma once

#include "files/compiled_text.hpp"

#include <string>
#include <utility>
#include <vector>

using Parts = std::vector<vexxed::TextPart>;

inline vexxed::TextPart Value(const std::string& name, double number) { return {name, "", {number}, {}}; }
inline vexxed::TextPart Words(const std::string& name, const std::string& text) { return {name, text, {}, {}}; }
inline vexxed::TextPart Group(const std::string& name, Parts parts, const std::string& text = "") {
  return {name, text, {}, std::move(parts)};
}
inline vexxed::TextPart Cause(const std::string& name, Parts parts = {}) { return Group("cause", std::move(parts), name); }
inline vexxed::TextPart Event(const std::string& name, Parts parts = {}) { return Group("event", std::move(parts), name); }
inline vexxed::TextPart LinkOf(vexxed::TextPart cause, Parts events) {
  return Group("link", {std::move(cause), Group("events", std::move(events))});
}
