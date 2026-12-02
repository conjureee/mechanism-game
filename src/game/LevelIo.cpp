// Odczyt i zapis poziomów oraz rozwiązań w JSON.

#include "game/LevelIo.h"

#include <algorithm>
#include <fstream>

#include <nlohmann/json.hpp>

#include "game/PartCatalog.h"

namespace game {

using nlohmann::json;

namespace {

const char* materialName(sim::MaterialId m) {
  switch (m) {
    case sim::MaterialId::Steel: return "steel";
    case sim::MaterialId::Wood: return "wood";
    case sim::MaterialId::Plastic: return "plastic";
    case sim::MaterialId::Rubber: return "rubber";
    case sim::MaterialId::Copper: return "copper";
    case sim::MaterialId::Concrete: return "concrete";
  }
  return "concrete";
}

sim::MaterialId materialFromName(const std::string& name) {
  for (auto m : {sim::MaterialId::Steel, sim::MaterialId::Wood, sim::MaterialId::Plastic,
                 sim::MaterialId::Rubber, sim::MaterialId::Copper, sim::MaterialId::Concrete}) {
    if (name == materialName(m)) return m;
  }
  throw std::runtime_error("nieznany materiał: " + name);
}

json vecToJson(Vec2 v) { return json::array({v.x, v.y}); }
Vec2 vecFromJson(const json& j) { return {j.at(0).get<float>(), j.at(1).get<float>()}; }
Zone zoneFromJson(const json& j) { return {vecFromJson(j.at("center")), vecFromJson(j.at("half"))}; }

json partToJson(const PlacedPart& p) {
  json j = {{"id", p.id},         {"type", p.type},     {"pos", vecToJson(p.pos)},
            {"rotation", p.rotationQuarter}, {"closed", p.closed}, {"normally_open", p.normallyOpen}};
  if (!p.params.empty()) j["params"] = p.params;
  if (p.layer != 1) j["layer"] = p.layer;
  return j;
}
PlacedPart partFromJson(const json& j) {
  PlacedPart p{j.at("id").get<int>(), j.at("type").get<std::string>(), vecFromJson(j.at("pos"))};
  p.rotationQuarter = j.value("rotation", 0);
  p.closed = j.value("closed", true);
  p.normallyOpen = j.value("normally_open", false);
  if (j.contains("params")) p.params = j.at("params").get<std::map<std::string, double>>();
  p.layer = j.value("layer", 1);
  normalizeLegacyPart(p);  // stare pliki: gear_z10 -> gear{teeth:10} itd.
  return p;
}

json jointToJson(const Joint& jt) {
  json j = {{"id", jt.id}, {"kind", jt.kind == JointKind::Pin ? "pin" : "bolt"}, {"pos", vecToJson(jt.pos)},
            {"parts", jt.parts}};
  if (jt.anchored) j["anchored"] = true;
  return j;
}
Joint jointFromJson(const json& j) {
  const std::string kind = j.value("kind", "bolt");
  if (kind != "bolt" && kind != "pin") throw std::runtime_error("nieznany rodzaj złącza: " + kind);
  Joint jt{j.at("id").get<int>(), kind == "pin" ? JointKind::Pin : JointKind::Bolt, vecFromJson(j.at("pos")),
           j.at("parts").get<std::vector<int>>()};
  jt.anchored = j.value("anchored", false);
  return jt;
}
json jointsToJson(const std::vector<Joint>& joints) {
  json a = json::array();
  for (const Joint& jt : joints) a.push_back(jointToJson(jt));
  return a;
}
std::vector<Joint> jointsFromJson(const json& j, const char* key) {
  std::vector<Joint> joints;
  if (j.contains(key)) {
    for (const json& e : j.at(key)) joints.push_back(jointFromJson(e));
  }
  return joints;
}

json wireToJson(const WireDef& w) {
  json path = json::array();
  for (Vec2 v : w.path) path.push_back(vecToJson(v));
  return {{"id", w.id},
          {"a", {w.a.partId, w.a.terminal}},
          {"b", {w.b.partId, w.b.terminal}},
          {"path", path},
          {"cross_section_mm2", w.crossSectionMm2}};
}
WireDef wireFromJson(const json& j) {
  WireDef w{j.at("id").get<int>(),
            {j.at("a").at(0).get<int>(), j.at("a").at(1).get<int>()},
            {j.at("b").at(0).get<int>(), j.at("b").at(1).get<int>()},
            {},
            j.value("cross_section_mm2", 0.5)};
  for (const json& v : j.at("path")) w.path.push_back(vecFromJson(v));
  return w;
}

// Ścieżka PCB: otwory jako pary [kolumna, wiersz].
json traceToJson(const Trace& t) {
  json cells = json::array();
  for (const Hole& h : t.cells) cells.push_back(json::array({h.first, h.second}));
  return {{"id", t.id}, {"cells", cells}, {"width_mm", t.widthMm}};
}
Trace traceFromJson(const json& j) {
  Trace t{j.at("id").get<int>(), {}, j.value("width_mm", 1.0)};
  for (const json& c : j.at("cells")) t.cells.push_back({c.at(0).get<int>(), c.at(1).get<int>()});
  return t;
}

std::vector<ButtonPress> pressesFromJson(const json& j) {
  std::vector<ButtonPress> presses;
  for (const json& p : j) presses.push_back({p.at("part_id").get<int>(), p.at("t_on").get<double>(), p.at("t_off").get<double>()});
  return presses;
}

std::vector<SourceOff> sourceOffFromJson(const json& j) {
  std::vector<SourceOff> out;
  for (const json& p : j) out.push_back({p.at("part_id").get<int>(), p.at("t_off").get<double>()});
  return out;
}

json readJson(const std::filesystem::path& path) {
  std::ifstream in(path);
  if (!in) throw LoadError(path.string() + ": nie można otworzyć pliku");
  try {
    return json::parse(in);
  } catch (const json::exception& e) {
    throw LoadError(path.string() + ": błędny JSON (" + e.what() + ")");
  }
}

void writeJson(const std::filesystem::path& path, const json& j) {
  std::ofstream out(path);
  if (!out) throw LoadError(path.string() + ": nie można zapisać pliku");
  out << j.dump(2) << '\n';
}

// Wspólne opakowanie: każdy błąd struktury pliku zamieniamy na LoadError z nazwą pliku.
template <typename F>
auto parseOrThrow(const std::filesystem::path& path, F&& parse) {
  const json j = readJson(path);
  try {
    return parse(j);
  } catch (const std::exception& e) {
    throw LoadError(path.string() + ": " + e.what());
  }
}

}  // namespace

Level loadLevel(const std::filesystem::path& path) {
  return parseOrThrow(path, [](const json& j) {
    Level l;
    l.id = j.at("id").get<std::string>();
    l.name = j.at("name").get<std::string>();
    l.description = j.value("description", "");
    l.hints = j.value("hints", std::vector<std::string>{});
    l.ambientC = j.value("ambient_c", 20.0);
    l.bounds = zoneFromJson(j.at("bounds"));
    for (const json& t : j.at("terrain")) {
      l.terrain.push_back({vecFromJson(t.at("center")), vecFromJson(t.at("half")),
                           t.value("angle_deg", 0.0f), materialFromName(t.value("material", "concrete"))});
    }
    for (const json& p : j.at("fixed_parts")) l.fixedParts.push_back(partFromJson(p));
    for (const auto& [typeId, count] : j.at("inventory").get<std::map<std::string, int>>()) {
      l.inventory[normalizeLegacyTypeId(typeId)] += count;  // gear_z10 + gear_z30 -> gear
    }
    if (j.contains("param_limits")) {
      for (const auto& [key, range] : j.at("param_limits").items()) {
        l.paramLimits[key] = {range.at(0).get<double>(), range.at(1).get<double>()};
      }
    }
    l.wireBudgetM = j.at("wire_budget_m").get<double>();
    l.maxWireSectionMm2 = j.value("max_wire_section_mm2", 0.0);
    const json& g = j.at("goal");
    l.goal = {g.value("body_part_id", 0), zoneFromJson(g.at("zone")), g.at("hold_s").get<double>()};
    l.goal.darkUntilS = g.value("dark_until_s", 0.0);
    l.goal.surviveUntilS = g.value("survive_until_s", 0.0);
    for (const json& light : g.value("lights", json::array())) {
      l.goal.lights.push_back({light.at("part_id").get<int>(), light.at("min_light").get<double>()});
    }
    if (g.contains("follow")) {  // obciążenie idzie za przyciskiem
      const json& f = g.at("follow");
      l.goal.follow = FollowGoal{f.at("button_part_id").get<int>(), f.at("load_part_id").get<int>(),
                                 f.value("min_light", 0.1), f.value("settle_s", 0.25)};
    }
    l.goal.noDamage = g.value("no_damage", false);
    l.goal.noDamageAllowFuses = g.value("no_damage_allow_fuses", false);
    if (g.contains("weld")) {  // spaw i czas po nim
      const json& w = g.at("weld");
      l.goal.weld = WeldGoal{w.at("part_id").get<int>(), w.value("after_s", 2.0)};
    }
    if (g.contains("pulse")) {  // radia do spalenia i do oszczędzenia
      const json& p = g.at("pulse");
      l.goal.pulse = PulseGoal{p.value("burn", std::vector<int>{}), p.value("intact", std::vector<int>{}), p.value("after_s", 1.0)};
    }
    if (g.contains("backup")) {  // zasilanie awaryjne
      const json& b = g.at("backup");
      l.goal.backup = BackupGoal{b.at("lamp_part_id").get<int>(), b.at("source_part_id").get<int>(), b.value("min_light", 0.1),
                                 b.value("settle_s", 0.5), b.value("hold_s", 20.0), b.value("max_cell_a", 0.01)};
    }
    l.goal.maxSupplyA = g.value("max_supply_a", 0.0);
    l.timeLimitS = j.at("time_limit_s").get<double>();
    if (j.contains("medals")) {
      const json& m = j.at("medals");
      l.medals = {m.value("time_s", 0.0), m.value("energy_j", 0.0), m.value("cost_zl", 0.0)};
    }
    l.fixedJoints = jointsFromJson(j, "fixed_joints");
    l.sandbox = j.value("sandbox", false);
    l.gravity = j.value("gravity", 9.81);
    l.physicsSubsteps = j.value("physics_substeps", 1);
    l.pinDamping = j.value("pin_damping", 0.0);
    if (j.contains("plot_part_id")) l.plotPartId = j.at("plot_part_id").get<int>();
    if (j.contains("board")) {
      const json& b = j.at("board");
      l.board = Board{b.value("pitch_mm", 2.54) * 1e-3, b.at("w").get<int>(), b.at("h").get<int>()};
    }
    for (const json& t : j.value("traces", json::array())) l.traces.push_back(traceFromJson(t));
    if (j.contains("button_presses")) {  // przycisk wciskany przez poziom
      for (const json& p : j.at("button_presses")) {
        l.buttonPresses.push_back({p.at("part_id").get<int>(), p.at("t_on").get<double>(), p.at("t_off").get<double>()});
      }
    }
    if (j.contains("source_schedule")) l.sourceSchedule = sourceOffFromJson(j.at("source_schedule"));
    for (const json& v : j.value("variants", json::array())) {  // warianty poziomu
      LevelVariant variant{v.at("name").get<std::string>(), std::nullopt, {}};
      if (v.contains("button_presses")) variant.buttonPresses = pressesFromJson(v.at("button_presses"));
      if (v.contains("source_schedule")) variant.sourceSchedule = sourceOffFromJson(v.at("source_schedule"));
      const json params = v.value("params", json::object());  // items() trzyma referencję: nie z tymczasowego
      for (const auto& [id, values] : params.items()) {
        variant.params[std::stoi(id)] = values.get<std::map<std::string, double>>();
      }
      l.variants.push_back(std::move(variant));
    }
    return l;
  });
}

Solution loadSolution(const std::filesystem::path& path) {
  return parseOrThrow(path, [](const json& j) {
    Solution s;
    s.levelId = j.at("level_id").get<std::string>();
    s.format = j.value("format", 1);
    s.name = j.value("name", "");
    s.explanation = j.value("explanation", "");
    for (const json& p : j.at("parts")) s.parts.push_back(partFromJson(p));
    for (const json& w : j.at("wires")) s.wires.push_back(wireFromJson(w));
    s.joints = jointsFromJson(j, "joints");
    for (const json& t : j.value("traces", json::array())) s.traces.push_back(traceFromJson(t));
    return s;
  });
}

void saveSolution(const std::filesystem::path& path, const Solution& s) {
  json parts = json::array(), wires = json::array();
  for (const PlacedPart& p : s.parts) parts.push_back(partToJson(p));
  for (const WireDef& w : s.wires) wires.push_back(wireToJson(w));
  json out = {{"level_id", s.levelId}, {"format", s.format}, {"parts", parts}, {"wires", wires}};
  if (!s.name.empty()) out["name"] = s.name;
  if (!s.explanation.empty()) out["explanation"] = s.explanation;
  if (!s.joints.empty()) out["joints"] = jointsToJson(s.joints);
  if (!s.traces.empty()) {
    json traces = json::array();
    for (const Trace& t : s.traces) traces.push_back(traceToJson(t));
    out["traces"] = traces;
  }
  writeJson(path, out);
}

double wireLength(const WireDef& w) {
  double length = 0.0;
  for (size_t i = 1; i < w.path.size(); ++i) length += (w.path[i] - w.path[i - 1]).length();
  return length;
}

namespace {

// Tylko klucz „sandbox”; uszkodzony plik zostaje na liście, żeby gra pokazała błąd wczytania.
bool isSandboxFile(const std::filesystem::path& path) {
  try {
    return readJson(path).value("sandbox", false);
  } catch (const std::exception&) {
    return false;
  }
}

}  // namespace

std::vector<std::string> listLevelIds(const std::filesystem::path& levelsDir) {
  std::vector<std::string> ids;
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(levelsDir, ec)) {
    if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
    if (isSandboxFile(entry.path())) continue;  // piaskownica nie jest poziomem kampanii
    ids.push_back(entry.path().stem().string());
  }
  std::sort(ids.begin(), ids.end());
  return ids;
}

std::filesystem::path levelPath(const std::filesystem::path& assets, std::string_view id) {
  return assets / "levels" / (std::string(id) + ".json");
}

std::filesystem::path solutionPath(const std::filesystem::path& assets, std::string_view id) {
  return assets / "solutions" / (std::string(id) + ".json");
}

namespace {
constexpr std::string_view kDemoLevelSuffix = ".level.json";
}  // namespace

std::filesystem::path demoLevelPath(const std::filesystem::path& assets, std::string_view id) {
  return assets / "demos" / (std::string(id) + std::string(kDemoLevelSuffix));
}

std::filesystem::path demoSolutionPath(const std::filesystem::path& assets, std::string_view id) {
  return assets / "demos" / (std::string(id) + ".solution.json");
}

std::vector<DemoInfo> listDemos(const std::filesystem::path& assets) {
  std::vector<DemoInfo> demos;
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(assets / "demos", ec)) {
    const std::string file = entry.path().filename().string();
    if (!entry.is_regular_file() || file.size() <= kDemoLevelSuffix.size() ||
        file.compare(file.size() - kDemoLevelSuffix.size(), kDemoLevelSuffix.size(), kDemoLevelSuffix) != 0) {
      continue;
    }
    DemoInfo d;
    d.id = file.substr(0, file.size() - kDemoLevelSuffix.size());
    try {  // uszkodzony plik zostaje na liście, otwarcie pokaże błąd wczytania
      const json j = readJson(entry.path());
      d.name = j.value("name", d.id);
      d.watchFor = j.value("watch_for", "");
      d.enginePreview = j.value("engine_preview", false);
    } catch (const std::exception&) {
      d.name = d.id + " (błąd pliku)";
    }
    demos.push_back(std::move(d));
  }
  std::sort(demos.begin(), demos.end(), [](const DemoInfo& a, const DemoInfo& b) { return a.id < b.id; });
  return demos;
}

}  // namespace game
