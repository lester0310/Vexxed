// Tests of the reader for particle effects, with files made here.
#include "files/particles.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static std::string error;

template <typename Type>
static auto Parse(const std::string& text) {
  return Type::Parse(std::vector<std::uint8_t>(text.begin(), text.end()), error);
}

// The same text with the first `from` replaced.
static std::string With(std::string text, const std::string& from, const std::string& to) {
  const std::size_t at = text.find(from);
  CHECK(at != std::string::npos);
  return at == std::string::npos ? text : text.replace(at, from.size(), to);
}

// No part of the file is a valid file, as long as the last brace is missing.
template <typename Type>
static void CheckCutOff(const std::string& text) {
  for (std::size_t size = 0; size <= text.rfind('}'); ++size) {
    error.clear();
    CHECK(!Parse<Type>(text.substr(0, size)) && !error.empty());
  }
}

static const std::string kEffect = "*EFFECT = \r\n{\r\n\t2,\r\n\r\n\t\"fire\\Smoke\"\r\n\t\"fire\\Every_Second\"\r\n\t\"TRUE\"\r\n"
                                   "\t1.0, 2.0, 3.0,\r\n\t0.0, -1.5, 0.0,\r\n\t4.0, 5.0, 6.25,\r\n"
                                   "\t\"spark\"\r\n\t\"\"\r\n\t\"FALSE\"\r\n\t1.0, 1.0, 1.0,\r\n\t0.0, 0.0, 0.0,\r\n\t0.0, 0.0, 0.0,\r\n"
                                   "\t7.5\r\n}\r\n";

static const std::string kEmitter = "*EMITDEF = \r\n{\r\n\t20,\r\n\t\"BOX_EDGE\"\r\n\t\"TRUE\"\r\n\t\"FALSE\"\r\n\t0.5,\r\n\t2.0,\r\n\t0.25,\r\n"
                                    "\t\"TRUE\"\r\n\t1.0, 2.0, 3.0, 4.0,\r\n\t0.1,\r\n\t\"TRUE\"\r\n\t1.0, 1.0, 2.0,\r\n\t0.0, 3.0, 0.0,\r\n"
                                    "\t0.0, 0.0, 9.0,\r\n\t0.125,\r\n\t0.75,\r\n\t\"FALSE\"\r\n\t\"fire\\all\"\r\n\t1.0,\r\n\t-1.0,\r\n\t6,\r\n"
                                    "\t3,\r\n\t\"TRUE\"\r\n}\r\n";

static const std::string kNoLinks = "*LINKS = \r\n{\r\n}\r\n";
// clang-format off
static const std::string kParticle =
    "*PARTDEF = \r\n{\r\n\"FALSE\" 3, 10, 20, 30, 255, 1.5, 0.5, 4, 2, 6.0, 1.0,\r\n"
    "\"TRUE\" \"FALSE\" \"TRUE\" \"FALSE\" \"TRUE\" \"FALSE\" \"TRUE\" \"FALSE\" \"TRUE\" \"FALSE\" \"FALSE\" \"TRUE\"\r\n"
    "1.25, 0.25, 0.0, 7, \"GLOBAL_UP\" \"fire\\smoke.tga\" \"PINGPONG\" 15.0, \"TRUE\" \"FALSE\"\r\n"
    "1.0, 2.0, 3.0, 0.1, 0.2, 0.3, \"FALSE\" \"TRUE\" \"FALSE\" \"BOTTOMMID\" \"ADD\" \"TRUE\"\r\n"
    "1.0, 2.0, 3.0, 4.0, 5.0, 6.0, -1.0, 0.0, -9.5, 0.0,\r\n"
    "0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0, 1.1, 1.2, 1.3, 1.4, 1.5, -2.0, \"TRUE\"\r\n"
    "\"ft\" \"fx\" \"fy\" \"fz\" \"rx\" \"ry\" \"rz\" \"sx\" \"sy\" \"sz\" \"fa\" \"FALSE\" \"drop\" 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0,\r\n"
    "\"TRUE\" 1.0, 1.0, 1.0, 0.0, 0.5, 0.0, 2.0, 0.0, 0.0, 0.0, 1.0, 0.0, 8.0, \"Punch\" 0.5, 0.25, \"TRUE\" 0.9, 0.05,\r\n" +
    kNoLinks +
    "*LINKSEND = \"\"\r\n\"fr\" \"fg\" \"fb\" \"FOUR\" \"DECEL\" \"RAND_HOLD\" 2.0, 50.0,\r\n"
    "1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, \"DRAWORDER_SORTED\" 1.5, 2.5, 100.0, 400.0, 0.3, 11.0, 12.0, 3, 4294967295,\r\n"
    "-1.0, -1.0, 0.5, 0.75, \"TRUE\" \"FALSE\" \"TRUE\" \"FALSE\" 12, 16, 1.5, \"FALSE\" 5,\r\n}\r\n";
// clang-format on

static void TestEffect() {
  const auto effect = Parse<ParticleEffect>(kEffect);
  CHECK(effect && effect->items.size() == 2 && effect->radius == 7.5f);
  if (effect && effect->items.size() == 2) {
    const auto& [particle, emitter, offset] = effect->items[0];
    CHECK(particle == "fire\\Smoke" && emitter == "fire\\Every_Second" && offset.used);
    CHECK((offset.scale == Vector{1, 2, 3}) && (offset.turn == Vector{0, -1.5f, 0}) && (offset.move == Vector{4, 5, 6.25f}));
    CHECK(effect->items[1].particle == "spark" && effect->items[1].emitter.empty() && !effect->items[1].offset.used);
  }
  CheckCutOff<ParticleEffect>(kEffect);

  const auto noRadius = Parse<ParticleEffect>(With(kEffect, "\t7.5\r\n", ""));
  CHECK(noRadius && noRadius->radius == 0);
  CHECK(Parse<ParticleEffect>(With(kEffect, "\t2,", "\t2 ; a note with \"signs\" }")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "\t2,", "\t0,")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "\t2,", "\t1,")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "\t2,", "\t3,")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "\t2,", "\t2000000000,")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "\t2,", "\t-2,")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "\t2,", "\t2.0,")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "\"spark\"", "\"\"")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "\"spark\"", "\"spark")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "\"TRUE\"", "\"true\"")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "6.25", "6.2.5")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "6.25", "-")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "6.25", "nan")));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "6.25", "1" + std::string(50, '0'))));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "6.25", "1" + std::string(500, '0'))));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "6.25", "1." + std::string(500, '0'))));
  CHECK(!Parse<ParticleEffect>(kEffect + "1"));
  CHECK(!Parse<ParticleEffect>(kEmitter));
  CHECK(!Parse<ParticleEffect>(With(kEffect, "1.0", "?")) && error == "the offset of a particle is not valid, line 8");
}

static void TestEmitter() {
  const auto emitter = Parse<ParticleEmitter>(kEmitter);
  CHECK(emitter.has_value());
  if (emitter) {
    CHECK(emitter->total == 20 && emitter->shape == ParticleEmitter::Shape::BoxEdge && emitter->alignToShape && !emitter->randomPoints);
    CHECK(emitter->delay == 0.5f && emitter->firstDelay == 2 && emitter->randomDelay == 0.25f && emitter->newDelayEachTime);
    CHECK((emitter->shapeSize == std::array<float, 4>{1, 2, 3, 4}) && emitter->randomAngle == 0.1f);
    CHECK(emitter->offset.used && emitter->offset.scale[2] == 2 && emitter->offset.turn[1] == 3 && emitter->offset.move[2] == 9);
    CHECK(emitter->chanceOfNone == 0.125f && emitter->chance == 0.75f && !emitter->emitsParticle && emitter->emits == "fire\\all");
    CHECK(emitter->nearestSquared == 1 && emitter->farthestSquared == -1 && emitter->alive == 6 && emitter->points == 3);
    CHECK(emitter->evenOutOfView);
  }
  CheckCutOff<ParticleEmitter>(kEmitter);

  const auto old = Parse<ParticleEmitter>(With(kEmitter, "\t3,\r\n\t\"TRUE\"\r\n", "\t3,\r\n"));
  CHECK(old && old->points == 3 && !old->evenOutOfView);
  CHECK(Parse<ParticleEmitter>(With(kEmitter, "BOX_EDGE", "PYRAMID_EDGE"))->shape == ParticleEmitter::Shape::PyramidEdge);
  CHECK(!Parse<ParticleEmitter>(With(kEmitter, "BOX_EDGE", "STAR")));
  CHECK(!Parse<ParticleEmitter>(With(kEmitter, "0.25", "0.75"))); // more than the delay
  CHECK(!Parse<ParticleEmitter>(With(kEmitter, "0.125", "1.125")));
  CHECK(!Parse<ParticleEmitter>(With(kEmitter, "0.125", "-0.125")));
  CHECK(!Parse<ParticleEmitter>(With(kEmitter, "2.0, 3.0, 4.0", "2.0, -3.0, 4.0")));
  CHECK(!Parse<ParticleEmitter>(With(kEmitter, "-1.0", "-2.0")));
}

static void TestParticle() {
  const auto found = Parse<Particle>(kParticle);
  CHECK(found.has_value());
  if (found) {
    const Particle& p = *found;
    CHECK(!p.isModel && p.priority == 3 && p.speed == 1.5f && p.randomSpeed == 0.5f && p.previousCount == 4 && p.previousStep == 2);
    CHECK((p.colors[0] == Particle::Color{10, 20, 30, 255}) && (p.colors[1] == Particle::Color{1, 2, 3, 4}));
    CHECK((p.colors[3] == Particle::Color{9, 10, 11, 12}) && p.lifetime == 6 && p.randomLifetime == 1);
    CHECK(p.followsParent && !p.lifetimeUsesSpeed && p.endsAfterLifetime && !p.endsWithoutChildren && p.waitsForChildren);
    CHECK(!p.endsAllChildren && p.levelGravity && !p.linearForces && p.nonlinearForces && !p.showPrevious && !p.invisible);
    CHECK(p.renderPositionOnly && p.mass == 1.25f && p.randomMass == 0.25f && p.ghosts == 7);
    CHECK(p.align == Particle::Align::GlobalUp && p.texture == "fire\\smoke.tga" && p.play == Particle::Play::PingPong);
    CHECK(p.picturesPerSecond == 15 && p.synchronized && !p.speedChangesPictures);
    CHECK((p.scale == Vector{1, 2, 3}) && (p.randomScale == Vector{0.1f, 0.2f, 0.3f}));
    CHECK(!p.stripScale && p.mirrorHeight && !p.mirrorWidth && p.anchor == Particle::Anchor::Bottom && p.blend == Particle::Blend::Add);
    CHECK(p.physics && p.velocity[2] == 3 && p.randomVelocity[0] == 4 && p.maxVelocity == -1 && p.acceleration[1] == -9.5f);
    CHECK(p.turn[0] == 0.1f && p.randomTurn[0] == 0.4f && p.turnSpeed[0] == 0.7f && p.randomTurnSpeed[0] == 1.0f);
    CHECK(p.turnAcceleration[0] == 1.3f && p.maxTurnSpeed == -2 && p.addSourceVelocity);
    CHECK(p.timeFormula == "ft" && p.positionFormula[0] == "fx" && p.turnFormula[1] == "ry" && p.scaleFormula[2] == "sz");
    CHECK(p.alphaFormula == "fa" && !p.useDropIn && p.dropIn == "drop" && p.first.used && p.first.turn[1] == 0.5f && p.first.move[0] == 2);
    CHECK(p.boundCenter[1] == 1 && p.boundRadius == 8 && p.swoosh == "Punch" && p.fadeOut == 0.5f && p.fadeIn == 0.25f);
    CHECK(p.fadesWithParent && p.gravity == 0.9f && p.randomGravity == 0.05f && p.links.empty());
    CHECK(p.colorFormula[0] == "fr" && p.colorFormula[2] == "fb" && p.colorPick == Particle::ColorPick::Four);
    CHECK(p.colorRamp == Particle::ColorRamp::Decelerate && p.pulse == Particle::Pulse::RandomHold && p.pulsesPerSecond == 2);
    CHECK(p.pulseMiddle == 50 && p.drawOrder == Particle::DrawOrder::Sorted && p.nearScale == 1.5f && p.farScale == 2.5f);
    CHECK(p.visibleNearSquared == 100 && p.visibleFarSquared == 400 && p.drag == 0.3f && p.nearDistance == 11 && p.farDistance == 12);
    CHECK(p.usedTextures[0] == 3 && p.usedTextures[1] == 0xFFFFFFFFu && p.endScale[0] == -1 && p.endScale[2] == 0.5f);
    CHECK(p.collisionRadius == 0.75f && p.simple && !p.postEffect && p.hiddenFromMe && !p.hiddenFromOthers);
    CHECK(p.frames == 12 && p.sheetSide == 4 && p.randomPicturesPerSecond == 1.5f && !p.alwaysUpdate && p.firstFrame == 5);
  }
  CheckCutOff<Particle>(kParticle);

  CHECK(Parse<Particle>(With(kParticle, " 12, 16, 1.5", " 0, 1, 1.5"))->frames == 1);
  CHECK(Parse<Particle>(With(kParticle, " 12, 16, 1.5", " 12, 256, 1.5"))->sheetSide == 16);
  for (const char* wrong : {" 12, 0, 1.5", " 12, 2, 1.5", " 12, 1024, 1.5", " -1, 16, 1.5"})
    CHECK(!Parse<Particle>(With(kParticle, " 12, 16, 1.5", wrong)));
  CHECK(!Parse<Particle>(With(kParticle, "4294967295", "4294967296")));
  CHECK(!Parse<Particle>(With(kParticle, "30, 255", "30, 256")));
  CHECK(!Parse<Particle>(With(kParticle, "\"FALSE\" 3,", "\"FALSE\" 6,")));
  CHECK(!Parse<Particle>(With(kParticle, "6.0, 1.0", "6.0, 7.0")));
  CHECK(!Parse<Particle>(With(kParticle, "BOTTOMMID", "MIDDLE")));
}

static void TestLinks() {
  const std::string links = "*LINKS[ 2 ] = \r\n{\r\n*LINK = \r\n{\r\n*CAUSE = \"Collided\"\r\n{\r\n*cR = 0.5\r\n*MAny = 4\r\n}\r\n"
                            "*EVENTS[ 1 ] = \r\n{\r\n*EVENT = \"SpawnParticle\"\r\n{\r\n*Name = \"$\\Data\\Particle\\a.par\"\r\n}\r\n}\r\n}\r\n"
                            "*LINK = \r\n{\r\n}\r\n}\r\n";
  const std::string text = With(kParticle, kNoLinks, links);
  const auto particle = Parse<Particle>(text);
  CHECK(particle && particle->links.size() == 2 && particle->links[0].parts.size() == 2 && particle->firstFrame == 5);
  if (particle && particle->links.size() == 2) {
    const TextPart* cause = particle->links[0].Find("cause");
    CHECK(cause && cause->text == "Collided" && cause->Find("cr") && cause->Find("cr")->Number() == 0.5 && cause->Find("many")->Number() == 4);
    const TextPart* events = particle->links[0].Find("events");
    CHECK(events && events->parts.size() == 1 && events->parts[0].name == "event" && events->parts[0].text == "SpawnParticle");
    CHECK(events && events->parts[0].Find("name")->text == "$\\Data\\Particle\\a.par");
  }
  CheckCutOff<Particle>(text);

  CHECK(!Parse<Particle>(With(text, "[ 2 ]", "[ 3 ]")));
  CHECK(!Parse<Particle>(With(text, "[ 2 ]", "[ 2 ")));
  CHECK(!Parse<Particle>(With(text, "[ 2 ]", "[ x ]")));
  CHECK(!Parse<Particle>(With(text, "*LINKS[", "*OTHER[")));
  CHECK(!Parse<Particle>(With(text, "*LINKSEND", "*LINKS")));
  CHECK(!Parse<Particle>(With(text, "*cR = 0.5", "*cR = ")));
  CHECK(!Parse<Particle>(With(text, "*cR = 0.5", "*cR 0.5")));
  std::string deep; // must not use up the stack
  for (int i = 0; i < 100000; ++i)
    deep += "*A = {";
  CHECK(!Parse<Particle>(With(kParticle, kNoLinks, deep)));
}

static void TestNames() {
  CHECK(ParticleFile("Fire\\Smoke") == "data\\particle\\fire\\smoke.parx");
  CHECK(EmitterFile("fire/All") == "data\\particle\\fire\\all.emi" && EffectFile("a") == "data\\particle\\a.eff");
  CHECK(ParticleModelFile("Misc\\Ring.mtf") == "data\\particle\\meshes\\misc\\ring.mtf");
  CHECK(ParticleTextureFile("Fire\\Smoke.tga", 7) == "data\\textures\\particle\\fire\\smoke007.tgax");
  CHECK(ParticleTextureFile("Smoke.tga", 123) == "data\\textures\\particle\\smoke123.tgax");
}

int main() {
  TestEffect();
  TestEmitter();
  TestParticle();
  TestLinks();
  TestNames();
  std::printf(failures == 0 ? "All tests passed\n" : "%d checks failed\n", failures);
  return failures == 0 ? 0 : 1;
}
