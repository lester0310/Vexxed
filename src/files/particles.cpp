#include "particles.hpp"

#include "tree_archive.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <utility>

namespace vexxed {
namespace {

constexpr int kMostLevels = 32; // of the links; far more than any file has, and safe for the stack

// In the order of the enums.
constexpr std::string_view kShapes[] = {
    "POINT", "LINE", "RECT", "RECT_EDGE", "TRI", "TRI_EDGE", "TRI_CENTER", "CIRCLE", "SPHERE", "SPHERE_EDGE", "BOX", "BOX_EDGE",
    "CYLINDER", "CYLINDER_EDGE", "CONE", "CONE_EDGE", "CONIC", "CONIC_EDGE", "ENAGON", "ENAGON_EDGE", "PYRAMID", "PYRAMID_EDGE"};
constexpr std::string_view kAligns[] = {"PARENT",    "SCREEN",      "SCREENEXACT", "COLLIDE",  "GLOBAL_Y",
                                        "GLOBAL_UP", "GLOBAL_DOWN", "DIR",         "POSITION", "PARENTSALIGN"};
constexpr std::string_view kPlays[] = {"LOOP",     "LOOP_RAND",     "ONCE", "ONCE_RAND", "TOEND",    "TOEND_RAND",
                                       "PINGPONG", "PINGPONG_RAND", "RAND", "LIFE",      "LIFE_RAND"};
constexpr std::string_view kAnchors[] = {"TOPLEFT",  "TOPMID",     "TOPRIGHT",  "MIDLEFT",    "CENTER",
                                         "MIDRIGHT", "BOTTOMLEFT", "BOTTOMMID", "BOTTOMRIGHT"};
constexpr std::string_view kBlends[] = {"NORMAL", "ADD", "SUBTRACT", "MULTIPLY", "SATURATEX2"};
constexpr std::string_view kColorPicks[] = {"NONE", "ONE", "TWO", "THREE", "FOUR", "FORMULA"};
constexpr std::string_view kColorRamps[] = {"LINEAR", "ACCEL", "DECEL"};
constexpr std::string_view kPulses[] = {"NONE", "LOOP", "LOOP_RAND", "PINGPONG", "PINGPONG_RAND", "RAND_HOLD"};
constexpr std::string_view kDrawOrders[] = {"DRAWORDER_BEHIND", "DRAWORDER_MIDDLE", "DRAWORDER_SORTED", "DRAWORDER_FRONT",
                                            "DRAWORDER_2NDRENDER"};

bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ','; }
bool IsDigit(char c) { return c >= '0' && c <= '9'; }

// Reads "-12.5". The files have no exponents. Does not depend on the language of the computer, as strtod does.
std::optional<double> ToNumber(std::string_view text) {
  const bool negative = !text.empty() && text[0] == '-';
  if (!text.empty() && (text[0] == '-' || text[0] == '+'))
    text.remove_prefix(1);
  double value = 0, unit = 1;
  bool point = false, digits = false;
  for (const char c : text) {
    if (c == '.' && !point) {
      point = true;
    } else if (IsDigit(c)) {
      digits = true;
      value = value * 10 + (c - '0');
      if (point)
        unit *= 10;
    } else {
      return std::nullopt;
    }
  }
  value /= unit;
  if (!digits || !std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max())
    return std::nullopt;
  return negative ? -value : value;
}

// Reads the values of a file one after another. After the first mistake all others are 0 or empty, and Error() is not empty.
class Reader {
public:
  explicit Reader(const std::vector<std::uint8_t>& file) : m_rest(reinterpret_cast<const char*>(file.data()), file.size()) { Next(); }

  // The start of the file: *NAME = {
  void Start(std::string_view name) {
    if (!Skip("*") || !Skip(name) || !Skip("=") || !Skip("{"))
      Fail("the start of the file");
  }
  void End() {
    if (!Skip("}") || m_kind != Kind::End)
      Fail("the end of the file");
  }
  bool AtEnd() const { return m_kind == Kind::Word && m_word == "}"; }
  bool Failed() const { return !m_error.empty(); }
  const std::string& Error() const { return m_error; }

  void Text(std::string& out, const char* what) {
    if (m_kind != Kind::Text)
      return Fail(what);
    out = m_word;
    Next();
  }

  void Flag(bool& out, const char* what) {
    if (m_kind != Kind::Text || (m_word != "TRUE" && m_word != "FALSE"))
      return Fail(what);
    out = m_word == "TRUE";
    Next();
  }

  template <typename Enum, std::size_t count>
  void Choice(Enum& out, const std::string_view (&names)[count], const char* what) {
    const auto* const found = std::find(std::begin(names), std::end(names), m_word);
    if (m_kind != Kind::Text || found == std::end(names))
      return Fail(what);
    out = static_cast<Enum>(found - std::begin(names));
    Next();
  }

  void Number(float& out, const char* what, float least = -std::numeric_limits<float>::max(),
              float most = std::numeric_limits<float>::max()) {
    const auto value = m_kind == Kind::Word ? ToNumber(m_word) : std::nullopt;
    if (!value || static_cast<float>(*value) < least || static_cast<float>(*value) > most)
      return Fail(what);
    out = static_cast<float>(*value);
    Next();
  }

  template <std::size_t count>
  void Numbers(std::array<float, count>& out, const char* what, float least = -std::numeric_limits<float>::max()) {
    for (float& value : out)
      Number(value, what, least);
  }

  // A number without a point, 0 or more.
  template <typename Whole>
  void Count(Whole& out, const char* what, Whole most = std::numeric_limits<Whole>::max()) {
    const auto value = m_kind == Kind::Word && m_word.find('.') == std::string_view::npos ? ToNumber(m_word) : std::nullopt;
    if (!value || *value < 0 || *value > static_cast<double>(most))
      return Fail(what);
    out = static_cast<Whole>(*value);
    Next();
  }

  void Color(Particle::Color& out, const char* what) {
    for (std::uint8_t& value : out)
      Count(value, what);
  }

  void Offset(ParticleOffset& out, const char* what) {
    Flag(out.used, what);
    Numbers(out.scale, what);
    Numbers(out.turn, what);
    Numbers(out.move, what);
  }

  // *NAME = value, *NAME = value { parts }, *NAME = { parts } or *NAME[ count ] = { parts }
  TextPart Named(int level = 0) {
    TextPart part;
    if (level > kMostLevels || !Skip("*") || m_kind != Kind::Word || IsMark(m_word[0])) {
      Fail("the name of a part of the links");
      return part;
    }
    part.name = m_word;
    std::transform(part.name.begin(), part.name.end(), part.name.begin(),
                   [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    Next();
    std::optional<std::uint32_t> count;
    if (Skip("[")) {
      Count(count.emplace(), "a count in the links");
      if (!Skip("]"))
        Fail("a count in the links");
    }
    if (!Skip("="))
      Fail("a part of the links");
    if (m_kind == Kind::Text) {
      part.text = m_word;
      Next();
    } else if (m_kind == Kind::Word && !IsMark(m_word[0])) {
      float number = 0;
      Number(number, "a number in the links");
      part.numbers.push_back(number);
    } else if (!Is("{")) {
      Fail("a part of the links");
    }
    if (Skip("{")) {
      while (!Failed() && !Is("}"))
        part.parts.push_back(Named(level + 1));
      Skip("}");
    }
    if (count && *count != part.parts.size())
      Fail("a count in the links");
    return part;
  }

  void Fail(const char* what) {
    if (m_error.empty())
      m_error = std::string(what) + (m_kind == Kind::End ? " is missing" : " is not valid, line " + std::to_string(m_line));
  }

private:
  enum class Kind { End, Text, Word }; // a text is in quotes

  static bool IsMark(char c) { return c == '*' || c == '=' || c == '[' || c == ']' || c == '{' || c == '}'; }
  bool Is(std::string_view word) const { return m_kind == Kind::Word && m_word == word; }
  bool Skip(std::string_view word) {
    if (Failed() || !Is(word))
      return false;
    Next();
    return true;
  }

  void Next() {
    // Spaces, and notes from ; to the end of the line.
    while (!m_rest.empty() && (IsSpace(m_rest[0]) || m_rest[0] == ';')) {
      if (m_rest[0] == ';')
        m_rest.remove_prefix(std::min(m_rest.find('\n'), m_rest.size()));
      if (!m_rest.empty()) {
        m_line += m_rest[0] == '\n' ? 1 : 0;
        m_rest.remove_prefix(1);
      }
    }
    m_kind = m_rest.empty() ? Kind::End : Kind::Word;
    m_word = {};
    if (m_rest.empty())
      return;
    std::size_t size = 1;
    if (m_rest[0] == '"') {
      size = m_rest.find_first_of("\"\r\n", 1);
      if (size == std::string_view::npos || m_rest[size] != '"') {
        Fail("a text without an end");
        m_rest = {};
        m_kind = Kind::End;
        return;
      }
      m_kind = Kind::Text;
      m_word = m_rest.substr(1, size - 1);
      ++size;
    } else {
      if (!IsMark(m_rest[0])) {
        while (size < m_rest.size() && !IsSpace(m_rest[size]) && !IsMark(m_rest[size]) && m_rest[size] != '"' && m_rest[size] != ';')
          ++size;
      }
      m_word = m_rest.substr(0, size);
    }
    m_rest.remove_prefix(size);
  }

  std::string_view m_rest;
  std::string_view m_word; // the current one
  Kind m_kind = Kind::End;
  int m_line = 1;
  std::string m_error;
};

// The original accepts older files that end early. No file of the game needs that, except for the values that are optional here.
ParticleEffect ReadEffect(Reader& in) {
  ParticleEffect out;
  int count = 0;
  in.Count(count, "the number of particles");
  if (count == 0)
    in.Fail("the number of particles");
  for (int i = 0; i < count && !in.Failed(); ++i) {
    ParticleEffect::Item& item = out.items.emplace_back();
    in.Text(item.particle, "the name of a particle");
    if (item.particle.empty())
      in.Fail("the name of a particle");
    in.Text(item.emitter, "the name of an emitter");
    in.Offset(item.offset, "the offset of a particle");
  }
  if (!in.AtEnd())
    in.Number(out.radius, "the radius");
  return out;
}

ParticleEmitter ReadEmitter(Reader& in) {
  ParticleEmitter out;
  in.Count(out.total, "the number of particles");
  in.Choice(out.shape, kShapes, "the shape");
  in.Flag(out.alignToShape, "the alignment to the shape");
  in.Flag(out.randomPoints, "the order of the points");
  in.Number(out.delay, "the delay", 0);
  in.Number(out.firstDelay, "the first delay", 0);
  in.Number(out.randomDelay, "the random delay", -std::numeric_limits<float>::max(), out.delay);
  in.Flag(out.newDelayEachTime, "the kind of the random delay");
  in.Numbers(out.shapeSize, "the size of the shape", 0);
  in.Number(out.randomAngle, "the random angle", 0);
  in.Offset(out.offset, "the offset");
  in.Number(out.chanceOfNone, "the chance of no particles", 0, 1);
  in.Number(out.chance, "the chance of a particle", 0, 1);
  in.Flag(out.emitsParticle, "the kind of what is emitted");
  in.Text(out.emits, "the name of what is emitted");
  in.Number(out.nearestSquared, "the nearest distance", 0);
  in.Number(out.farthestSquared, "the farthest distance", -1);
  in.Count(out.alive, "the number of particles at the same time");
  in.Count(out.points, "the number of points");
  if (!in.AtEnd())
    in.Flag(out.evenOutOfView, "the rule for emitters out of view");
  return out;
}

Particle ReadParticle(Reader& in) {
  Particle out;
  in.Flag(out.isModel, "the kind of the particle");
  in.Count(out.priority, "the priority", 5);
  in.Color(out.colors[0], "the first color");
  in.Number(out.speed, "the speed", 0);
  in.Number(out.randomSpeed, "the random speed", 0, out.speed);
  in.Count(out.previousCount, "the number of earlier positions");
  in.Count(out.previousStep, "the step between earlier positions");
  in.Number(out.lifetime, "the lifetime", 0);
  in.Number(out.randomLifetime, "the random lifetime", 0, out.lifetime);
  for (bool* flag : {&out.followsParent, &out.lifetimeUsesSpeed, &out.endsAfterLifetime, &out.endsWithoutChildren, &out.waitsForChildren,
                     &out.endsAllChildren, &out.levelGravity, &out.linearForces, &out.nonlinearForces, &out.showPrevious, &out.invisible,
                     &out.renderPositionOnly})
    in.Flag(*flag, "one of the twelve switches");
  in.Number(out.mass, "the mass");
  in.Number(out.randomMass, "the random mass");
  in.Number(out.bounceEnergy, "the bounce energy", 0);
  in.Count(out.ghosts, "the number of ghosts");
  in.Choice(out.align, kAligns, "the alignment");
  in.Text(out.texture, "the texture");
  in.Choice(out.play, kPlays, "the way of playing");
  in.Number(out.picturesPerSecond, "the pictures per second");
  in.Flag(out.synchronized, "the switch for the same time");
  in.Flag(out.speedChangesPictures, "the switch for the speed of the pictures");
  in.Numbers(out.scale, "the scale");
  in.Numbers(out.randomScale, "the random scale");
  in.Flag(out.stripScale, "the switch for strips");
  in.Flag(out.mirrorHeight, "the switch for mirrored height");
  in.Flag(out.mirrorWidth, "the switch for mirrored width");
  in.Choice(out.anchor, kAnchors, "the anchor");
  in.Choice(out.blend, kBlends, "the blending");
  in.Flag(out.physics, "the switch for physics");
  in.Numbers(out.velocity, "the velocity");
  in.Numbers(out.randomVelocity, "the random velocity");
  in.Number(out.maxVelocity, "the greatest velocity");
  in.Numbers(out.acceleration, "the acceleration");
  in.Numbers(out.turn, "the turn");
  in.Numbers(out.randomTurn, "the random turn");
  in.Numbers(out.turnSpeed, "the turning speed");
  in.Numbers(out.randomTurnSpeed, "the random turning speed");
  in.Numbers(out.turnAcceleration, "the turning acceleration");
  in.Number(out.maxTurnSpeed, "the greatest turning speed");
  in.Flag(out.addSourceVelocity, "the switch for the velocity of the source");
  in.Text(out.timeFormula, "the formula for the time");
  for (auto* formulas : {&out.positionFormula, &out.turnFormula, &out.scaleFormula}) {
    for (std::string& formula : *formulas)
      in.Text(formula, "a formula");
  }
  in.Text(out.alphaFormula, "the formula for alpha");
  in.Flag(out.useDropIn, "the switch for the ready formula");
  in.Text(out.dropIn, "the ready formula");
  std::array<float, 7> unused{};
  in.Numbers(unused, "a number of the ready formula");
  in.Offset(out.first, "the first position");
  in.Numbers(out.boundCenter, "the center");
  in.Number(out.boundRadius, "the radius");
  in.Text(out.swoosh, "the trail");
  in.Number(out.fadeOut, "the time to fade out");
  in.Number(out.fadeIn, "the time to fade in");
  in.Flag(out.fadesWithParent, "the switch for fading with the parent");
  in.Number(out.gravity, "the gravity");
  in.Number(out.randomGravity, "the random gravity");

  TextPart links = in.Named();
  if (links.name != "links" && links.name != "causes")
    in.Fail("the links");
  out.links = std::move(links.parts);
  if (in.Named().name != "linksend")
    in.Fail("the end of the links");

  for (std::string& formula : out.colorFormula)
    in.Text(formula, "the formula for a color");
  in.Choice(out.colorPick, kColorPicks, "the use of the colors");
  in.Choice(out.colorRamp, kColorRamps, "the change of the colors");
  in.Choice(out.pulse, kPulses, "the pulse");
  in.Number(out.pulsesPerSecond, "the pulses per second", 0);
  in.Number(out.pulseMiddle, "the middle of the pulse", 0);
  for (std::size_t i = 1; i < out.colors.size(); ++i)
    in.Color(out.colors[i], "a color");
  in.Choice(out.drawOrder, kDrawOrders, "the drawing order");
  in.Number(out.nearScale, "the scale near the camera");
  in.Number(out.farScale, "the scale far from the camera");
  in.Number(out.visibleNearSquared, "the nearest visible distance");
  in.Number(out.visibleFarSquared, "the farthest visible distance");
  in.Number(out.drag, "the drag");
  in.Number(out.nearDistance, "the near distance");
  in.Number(out.farDistance, "the far distance");
  for (std::uint32_t& bits : out.usedTextures)
    in.Count(bits, "the used textures");
  in.Numbers(out.endScale, "the scale at the end");
  in.Number(out.collisionRadius, "the radius for collisions");
  in.Flag(out.simple, "the switch for simple particles");
  in.Flag(out.postEffect, "the switch for late effects");
  in.Flag(out.hiddenFromMe, "the switch for the own view");
  in.Flag(out.hiddenFromOthers, "the switch for the view of others");
  in.Count(out.frames, "the number of pictures");
  out.frames = std::max(out.frames, 1);
  int perTexture = 0;
  in.Count(perTexture, "the pictures in a texture");
  out.sheetSide = 1;
  while (out.sheetSide < 16 && out.sheetSide * out.sheetSide < perTexture)
    out.sheetSide *= 2;
  if (out.sheetSide * out.sheetSide != perTexture)
    in.Fail("the pictures in a texture");
  in.Number(out.randomPicturesPerSecond, "the random pictures per second");
  in.Flag(out.alwaysUpdate, "the switch for updates");
  in.Count(out.firstFrame, "the first picture");
  return out;
}

bool StartsWith(const std::vector<std::uint8_t>& file, std::string_view start) {
  return file.size() >= start.size() && std::equal(start.begin(), start.end(), file.begin());
}

template <typename Read>
auto ParseWith(const std::vector<std::uint8_t>& file, std::string_view name, Read&& read, std::string& error)
    -> std::optional<decltype(read(std::declval<Reader&>()))> {
  Reader in(file);
  in.Start(name);
  auto result = read(in);
  in.End();
  if (in.Failed()) {
    error = in.Error();
    return std::nullopt;
  }
  return result;
}

} // namespace

bool ParticleEffect::IsEffect(const std::vector<std::uint8_t>& file) { return StartsWith(file, "*EFFECT"); }
bool ParticleEmitter::IsEmitter(const std::vector<std::uint8_t>& file) { return StartsWith(file, "*EMITDEF"); }
bool Particle::IsParticle(const std::vector<std::uint8_t>& file) { return StartsWith(file, "*PARTDEF"); }

std::optional<ParticleEffect> ParticleEffect::Parse(const std::vector<std::uint8_t>& file, std::string& error) {
  return ParseWith(file, "EFFECT", ReadEffect, error);
}
std::optional<ParticleEmitter> ParticleEmitter::Parse(const std::vector<std::uint8_t>& file, std::string& error) {
  return ParseWith(file, "EMITDEF", ReadEmitter, error);
}
std::optional<Particle> Particle::Parse(const std::vector<std::uint8_t>& file, std::string& error) {
  return ParseWith(file, "PARTDEF", ReadParticle, error);
}

std::string ParticleFile(std::string_view name) { return CleanFileName("data\\particle\\" + std::string(name) + ".parx"); }
std::string EmitterFile(std::string_view name) { return CleanFileName("data\\particle\\" + std::string(name) + ".emi"); }
std::string EffectFile(std::string_view name) { return CleanFileName("data\\particle\\" + std::string(name) + ".eff"); }
std::string ParticleModelFile(std::string_view name) { return CleanFileName("data\\particle\\meshes\\" + std::string(name)); }

std::string ParticleTextureFile(std::string_view name, int number) {
  const std::size_t dot = std::min(name.rfind('.'), name.size());
  char digits[16];
  std::snprintf(digits, sizeof(digits), "%03d", number);
  return CleanFileName("data\\textures\\particle\\" + std::string(name.substr(0, dot)) + digits + std::string(name.substr(dot)) + "x");
}

} // namespace vexxed
