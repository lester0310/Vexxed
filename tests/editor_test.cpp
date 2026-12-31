// Tests of the level editor without its window: changes with undo, copies, projects, mods, and what the mouse points at.
#include "editor/handles.hpp"
#include "editor/kinds.hpp"
#include "editor/level_document.hpp"
#include "editor/link_parts.hpp"
#include "editor/project.hpp"
#include "editor/setting_info.hpp"
#include "files/level.hpp"
#include "files/level_changes.hpp"
#include "files/mods.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

using namespace vexxed;
using namespace vexxed::editor;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static bool Near(float a, float b, float most = 0.01f) { return std::fabs(a - b) < most; }
static bool Near(const Vector& a, const Vector& b, float most = 0.01f) { return Near(a[0], b[0], most) && Near(a[1], b[1], most) && Near(a[2], b[2], most); }

static TextNode Object(long long id, const Vector& position, long long path = 0, long long target = 0) {
  TextNode node = NewObject("data\\actors\\pickups\\jar\\jar.atr", "Jar" + std::to_string(id), position);
  node.Find("id")->SetNumbers({static_cast<double>(id)});
  if (path)
    node.parts.push_back(TextNode::Whole("PATHID", path, 1));
  if (target) {
    TextNode event = TextNode::Group("EVENT", {TextNode::Whole("TARGETID", target, 4)}, 3);
    node.parts.push_back(TextNode::Group("LINK", {TextNode::Group("EVENTS", {event}, 2)}, 1));
  }
  return node;
}

static TextNode Path(long long id, bool isAbsolute) {
  const auto point = [](double x) { return TextNode::Group("NODE", {TextNode::Floats("POS", {x, 0, 0}, 3)}, 2); };
  TextNode node = TextNode::Group("PATH", {TextNode::Whole("ID", id, 1), TextNode::Whole("STARTATCLOSESTNODE", isAbsolute, 1),
                                          TextNode::Group("NODES", {point(0), point(10)}, 1)}, 0);
  node.head = 0x40 | TextNode::kNamedGroup;
  node.count.reset();
  node.text = "Way";
  return node;
}

// 0: a jar with a link to 1. 1: a jar. 2: follows path 100. 3 and 4: follow path 101. Then the paths: 5 is absolute, 6 is absolute, 7 is not and nobody uses it
static LevelDocument Sample() {
  TextDocument file{"ati", {Object(120, {1, 2, 3}, 0, 121), Object(121, {0, 0, 0}), Object(122, {5, 0, 0}, 100), Object(123, {}, 101),
                            Object(124, {}, 101), Path(100, true), Path(101, true), Path(102, false)}};
  std::string error;
  auto document = LevelDocument::Read(file.Write(), error);
  CHECK(document);
  return std::move(*document);
}

static double Target(const LevelDocument& document, Key key) {
  return document.Find(key)->Find("link")->Find("events")->parts.at(0).Find("targetid")->Number();
}

static void TestUndo() {
  LevelDocument level = Sample();
  const auto original = level.Write();
  const auto move = [](float x) { return [x](TextNode& node) { SetVector(node, "POS", {x, 0, 0}); }; };
  CHECK(!level.CanUndo() && !level.IsChanged());
  level.Change({0, 1}, move(5), "Move", 7);
  level.Change({0, 1}, move(6), "Move", 7); // the same pull
  level.Change({1}, move(8), "Move", 8);
  CHECK(level.IsChanged() && VectorOf(*level.Find(0), "pos")[0] == 6 && VectorOf(*level.Find(1), "pos")[0] == 8);
  level.Undo();
  CHECK(VectorOf(*level.Find(1), "pos")[0] == 6);
  level.Undo();
  CHECK(!level.CanUndo() && !level.IsChanged() && level.Write() == original);
  level.Redo();
  level.Redo();
  CHECK(VectorOf(*level.Find(1), "pos")[0] == 8 && !level.CanRedo());
  level.Remove({1});
  CHECK(!level.Find(1));
  level.Undo();
  CHECK(level.Find(1) && level.CanRedo());
  level.Change({0}, move(1), "Move");
  CHECK(!level.CanRedo());
  const unsigned revision = level.Revision();
  level.Change({0}, move(1), "Move"); // nothing new
  CHECK(level.Revision() == revision);
}

static void TestCopies() {
  LevelDocument level = Sample();
  CHECK(level.LinkedTo({1}) == std::vector<Key>{0} && level.LinkedTo({5}) == std::vector<Key>{2} && level.LinkedTo({0}).empty());
  CHECK(level.WithPaths({2}) == std::vector<Key>({2, 5}));
  CHECK(level.WithPaths({3}) == std::vector<Key>{3});               // another one follows this path too
  CHECK(level.WithPaths({3, 4}) == std::vector<Key>({3, 4, 6}));

  const auto alone = level.Duplicate({0});
  CHECK(alone.size() == 1 && IdOf(*level.Find(alone[0])) == 125 && Target(level, alone[0]) == 121);
  const auto both = level.Duplicate({0, 1});
  CHECK(both.size() == 2 && Target(level, both[0]) == IdOf(*level.Find(both[1])) && Target(level, 0) == 121);
  const auto platform = level.Duplicate({2}); // with a path of its own
  CHECK(platform.size() == 1);
  const auto path = level.FindId(static_cast<long long>(level.Find(platform[0])->Find("pathid")->Number()));
  CHECK(path && *path != 5 && IsPath(*level.Find(*path)) && level.WithPaths(platform).size() == 2);
  CHECK(IdOf(*level.Find(platform[0])) > 127); // no longer fits in one byte
  const Key added = level.Add(NewObject("data\\actors\\a\\b.atr", "New", {1, 2, 3}), "Add");
  CHECK(IdOf(*level.Find(added)) == 130 && TypeOf(*level.Find(added)) == "data\\actors\\a\\b.atr");
}

static void TestPaths() {
  TextNode path = Path(1, true);
  CHECK(PointsOf(path).size() == 2 && PointsOf(path)[1][0] == 10);
  MovePoint(path, 1, {1, 2, 3});
  CHECK(Near(PointsOf(path)[1], {1, 2, 3}) && PointsOf(path)[0][0] == 0);
}

static void TestProject() {
  LevelDocument level = Sample();
  level.Change({0}, [](TextNode& node) { SetVector(node, "POS", {0.1f, -7, 1e6f}); node.Find("name")->SetText("Caf\xE9"); }, "Change");
  level.Remove({1});
  level.Duplicate({2});
  const auto wanted = level.Write();
  Project project;
  project.name = "A \"test\"";
  project.openLevel = "a.atr";
  project.levels.emplace("data\\levels\\a\\a.atr", EditedLevel{"data\\levels\\a\\a.ati", level});
  project.levels.emplace("data\\levels\\b\\b.atr", EditedLevel{"data\\levels\\b\\b.ati", Sample()}); // unchanged
  const auto open = [](const std::string&, std::string&) { return std::optional(EditedLevel{"data\\levels\\a\\a.ati", Sample()}); };
  std::string error;
  const std::string text = project.Write();
  const auto again = Project::Read(text, open, error);
  CHECK(again && again->name == project.name && again->levels.size() == 1);
  if (again) {
    CHECK(again->levels.begin()->second.document.Write() == wanted);
    CHECK(again->Write() == text);
  }
  const auto other = [](const std::string&, std::string&) {
    TextDocument file{"ati", {Object(1, {})}};
    std::string ignored;
    return std::optional(EditedLevel{"x.ati", *LevelDocument::Read(file.Write(), ignored)});
  };
  CHECK(!Project::Read(text, other, error) && error.find("another version") != std::string::npos);
  CHECK(!Project::Read("{", open, error) && !Project::Read("[]", open, error) && !Project::Read("{\"format\":2}", open, error));
  std::string damaged = text;
  damaged.replace(damaged.find("\"at\""), 4, "\"xx\"");
  CHECK(!Project::Read(damaged, open, error));

  const fs::path folder = fs::temp_directory_path() / "vexxed-editor-test";
  fs::remove_all(folder);
  CHECK(ExportMod(project, folder, {}, error) && ReadModInfo(folder).name == project.name);
  const auto written = ReadWholeFile(folder / "data/levels/a/a.ati.changes", error); // not the level itself
  const auto changes = written ? LevelChanges::Read(*written) : std::nullopt;
  CHECK(changes && ApplyLevelChanges(Sample().Write(), {*changes}) == wanted);
  CHECK(!fs::exists(folder / "data/levels/a/a.ati") && !fs::exists(folder / "data/levels/b/b.ati.changes"));
  project.levels.begin()->second.document.Undo();
  project.levels.begin()->second.document.Undo();
  project.levels.begin()->second.document.Undo();
  CHECK(!project.IsChanged() && ExportMod(project, folder, {}, error) && !fs::exists(folder / "data/levels/a/a.ati.changes"));
  fs::remove_all(folder);
  fs::create_directories(folder);
  std::ofstream(folder / "letter.txt") << "mine";
  CHECK(!ExportMod(project, folder, {}, error) && !fs::exists(folder / "mod.txt"));
  fs::remove_all(folder);
  project.levels.begin()->second.list = "..\\..\\a.ati";
  project.levels.begin()->second.document.Remove({0});
  CHECK(!ExportMod(project, folder, {}, error));
  fs::remove_all(folder);
  CHECK(FolderName("My  Level: 2!") == "my-level-2" && FolderName("../") == "level");
}

static void TestHandles() {
  Lens lens;
  lens.view = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, -10}}}; // at z = 10
  lens.corner = {100, 50};
  lens.size = {800, 600};
  const auto middle = lens.Project({0, 0, 0});
  CHECK(middle && Near((*middle)[0], 500) && Near((*middle)[1], 350) && !lens.Project({0, 0, 11}));
  const Vector place{1.5f, -2, 3};
  const Ray ray = lens.Through(*lens.Project(place));
  CHECK(Near(ray.At(vector_math::Length(vector_math::operator-(place, ray.from))), place));

  const Ray down{{0.2f, 5, 0.2f}, {0, -1, 0}};
  const auto hit = HitTriangle(down, {0, 0, 0}, {1, 0, 0}, {0, 0, 1});
  CHECK(hit && Near(*hit, 5) && !HitTriangle({{0.8f, 5, 0.8f}, {0, -1, 0}}, {0, 0, 0}, {1, 0, 0}, {0, 0, 1}));
  CHECK(HitsBox(down, {0, 0, 0}, {1, 1, 1}, 100) && !HitsBox(down, {0, 0, 0}, {1, 1, 1}, 3) && !HitsBox(down, {1, 0, 1}, {2, 1, 2}, 100));

  const auto at = [&](const Vector& point) { return *lens.Project(point); };
  using Part = Handles::Part;
  CHECK(Handles::Find(lens, Tool::Move, {}, at({})) == Part::All && Handles::Find(lens, Tool::Move, {}, at({1, 0, 0})) == Part::X);
  CHECK(Handles::Find(lens, Tool::Move, {}, at({0, 1, 0})) == Part::Y && Handles::Find(lens, Tool::Move, {}, at({1, 1, 0})) == Part::None);
  CHECK(Near(Handles::Pull(lens, Tool::Move, Part::X, {}, at({1, 0, 0}), at({3, 0, 0})), {2, 0, 0}));
  CHECK(Near(Handles::Pull(lens, Tool::Move, Part::All, {}, at({0, 0, 0}), at({3, 1, 0})), {3, 1, 0}));
  CHECK(Near(Handles::Pull(lens, Tool::Scale, Part::Y, {}, at({0, 1, 0}), at({0, 2, 0})), {1, 2, 1}));
  CHECK(Near(Handles::Pull(lens, Tool::Turn, Part::Z, {}, at({1, 0, 0}), at({0, 1, 0})), {0, 0, 90}));
  CHECK(Near(Handles::Pull(lens, Tool::Move, Part::Z, {}, at({0, 0, 0}), at({0, 0, 0})), {0, 0, 0})); // it looks along it

  CHECK(Near(Snap(1.3f, 0.5f), 1.5f) && Snap(1.3f, 0) == 1.3f);
  CHECK(Near(TurnDegrees({0, 30, 0}, 1, 45), {0, 75, 0}));
  // It turns around the axis of the level, however it stands.
  const Vector degrees = TurnDegrees({20, 30, 40}, 0, 50);
  const Matrix wanted = Multiply(PlaceObject({}, {50, 0, 0}, {1, 1, 1}), PlaceObject({}, {20, 30, 40}, {1, 1, 1}));
  const Matrix got = PlaceObject({}, degrees, {1, 1, 1});
  for (std::size_t row = 0; row < 3; ++row)
    CHECK(Near(Vector{got[row][0], got[row][1], got[row][2]}, Vector{wanted[row][0], wanted[row][1], wanted[row][2]}, 0.001f));
}

static void TestKinds() {
  CHECK(KindOf("data\\actors\\creatures\\puggle\\puggle.atr") == Kind::Enemy && KindOf("data\\actors\\devices\\jinxstartpoint\\jinxstartpoint.atr") == Kind::Start);
  CHECK(KindOf("data\\actors\\pickups\\shards\\shards.atr") == Kind::Pickup && KindOf("x.atr") == Kind::Other);
  CHECK(LabelOf("data\\actors\\a_b\\soul_jar.atr") == "soul jar");
}

static void TestSettings() {
  CHECK(FindSetting("a_alp") && !FindSetting("nothing"));
  const SettingInfo* const kinds = FindSetting("collides");
  CHECK(kinds && kinds->show == Show::Bits && DescribeValue(*kinds, 8 | 64) == "Vexx, Enemies" && DescribeValue(*kinds, 0) == "Nothing");
  CHECK(DescribeValue(*kinds, 8 | 1 << 20) == "Vexx + 1048576" && DescribeValue(*kinds, 1 << 20) == "Number 1048576"); // nothing gets lost
  const SettingInfo* const harm = FindSetting("AD_DK");
  CHECK(harm && DescribeValue(*harm, 7) == "Fire" && DescribeValue(*harm, 99) == "Number 99");
  // The same letters mean something else in each kind of link.
  CHECK(std::string(FindSetting("TIME")->label) == "Seconds to get here" && std::string(FindSetting("time", "ChCh")->label) == "Takes");
  CHECK(FindSetting("A", "Timer") != FindSetting("A", "CounterE") && FindSetting("TYPES", "Disembarked by") && !FindSetting("TYPES") && !FindSetting("TIME", "Turn on"));
  CHECK(FindSetting("ED", "Anything") && FindSetting("w_tmn", "Wdgt."));
  // What the editor itself puts into new links has a name, and its choices know the numbers that it writes.
  constexpr std::string_view kRare[] = {"F", "TY", "SU"};
  for (const auto* const list : {&KnownCauses(), &KnownEvents()}) {
    for (const LinkKind& one : *list) {
      for (const TextNode& part : one.usual) {
        const SettingInfo* const info = FindSetting(part.name, one.kind);
        const bool isRare = std::find(std::begin(kRare), std::end(kRare), part.name) != std::end(kRare);
        if (!info && !isRare)
          std::printf("%s of %s has no name\n", part.name.c_str(), one.kind);
        CHECK(info || isRare);
        if (info && (info->show == Show::Choice || info->show == Show::Bits))
          CHECK(DescribeValue(*info, static_cast<long long>(part.Number())).find("umber 1") == std::string::npos);
      }
    }
  }
  for (const SettingInfo& one : AddableSettings())
    CHECK(FindSetting(one.name) && *one.label);
}

int main() {
  TestUndo();
  TestCopies();
  TestPaths();
  TestProject();
  TestHandles();
  TestKinds();
  TestSettings();
  if (failures == 0)
    std::printf("All tests passed.\n");
  return failures == 0 ? 0 : 1;
}
