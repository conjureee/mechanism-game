// Zapis postępu gracza: rekordy i medale.

#include "game/Progress.h"
#include "game/Validate.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <system_error>

#include <nlohmann/json.hpp>

#include "game/LevelIo.h"

namespace game {

using nlohmann::json;

namespace {

bool earned(double threshold, double value) { return threshold > 0.0 && value <= threshold + 1e-9; }

json outcomeToJson(const RunOutcome& o) { return {{"time_s", o.timeS}, {"energy_j", o.energyJ}, {"cost_zl", o.costZl}}; }
RunOutcome outcomeFromJson(const json& j) {
  return {j.value("time_s", 0.0), j.value("energy_j", 0.0), j.value("cost_zl", 0.0)};
}

json medalsToJson(const Medals& m) { return {{"time", m.time}, {"energy", m.energy}, {"cost", m.cost}}; }
Medals medalsFromJson(const json& j) { return {j.value("time", false), j.value("energy", false), j.value("cost", false)}; }

}  // namespace

Medals availableMedals(const MedalThresholds& t) { return {t.timeS > 0.0, t.energyJ > 0.0, t.costZl > 0.0}; }

int starsFor(bool completed, const Medals& earned, const MedalThresholds& t) {
  if (!completed) return 0;
  const int total = availableMedals(t).count();
  const int got = earnedAvailable(earned, t).count();
  if (total == 0 || got == total) return 3;
  return 2 * got >= total ? 2 : 1;
}

Medals earnedAvailable(const Medals& e, const MedalThresholds& t) {
  const Medals a = availableMedals(t);
  return {e.time && a.time, e.energy && a.energy, e.cost && a.cost};
}

Medals medalsFor(const MedalThresholds& t, const RunOutcome& o) {
  return {earned(t.timeS, o.timeS), earned(t.energyJ, o.energyJ), earned(t.costZl, o.costZl)};
}

WinReport recordWin(Progress& progress, const Level& level, const RunOutcome& outcome) {
  LevelRecord& r = progress.levels[level.id];
  WinReport report;
  report.medals = medalsFor(level.medals, outcome);
  report.firstWin = !r.completed;
  if (report.firstWin) {
    r.best = outcome;
  } else {
    report.newRecordTime = outcome.timeS < r.best.timeS;
    report.newRecordEnergy = outcome.energyJ < r.best.energyJ;
    report.newRecordCost = outcome.costZl < r.best.costZl;
    r.best = {std::min(r.best.timeS, outcome.timeS), std::min(r.best.energyJ, outcome.energyJ),
              std::min(r.best.costZl, outcome.costZl)};
  }
  r.completed = true;
  r.medals = {r.medals.time || report.medals.time, r.medals.energy || report.medals.energy,
              r.medals.cost || report.medals.cost};
  return report;
}

Progress loadProgress(const std::filesystem::path& path) {
  Progress p;
  std::ifstream in(path);
  if (!in) return p;
  try {
    const json j = json::parse(in);
    for (const auto& [savedId, level] : j.at("levels").items()) {
      const std::string id = currentLevelId(savedId);
      if (id != savedId && j.at("levels").contains(id)) continue;  // zapis pod nowym id ma pierwszeństwo
      p.levels[id] = {level.value("completed", false), outcomeFromJson(level.value("best", json::object())),
                      medalsFromJson(level.value("medals", json::object()))};
    }
  } catch (const std::exception&) {
    return {};  // uszkodzony zapis nie może zablokować gry, zaczynamy od zera
  }
  return p;
}

bool saveProgress(const std::filesystem::path& path, const Progress& p) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  json levels = json::object();
  for (const auto& [id, r] : p.levels) {
    levels[id] = {{"completed", r.completed}, {"best", outcomeToJson(r.best)}, {"medals", medalsToJson(r.medals)}};
  }
  // najpierw plik tymczasowy, potem podmiana, przerwany zapis nie niszczy poprzedniego postępu
  std::filesystem::path temp = path;
  temp += ".tmp";
  {
    std::ofstream out(temp);
    out << json{{"version", 1}, {"levels", levels}}.dump(2) << '\n';
    if (!out) return false;
  }
  std::filesystem::rename(temp, path, ec);
  return !ec;
}

UiState loadUiState(const std::filesystem::path& path) {
  UiState state;
  std::ifstream in(path);
  if (!in) return state;
  try {
    const json j = json::parse(in);
    for (const auto& id : j.value("collapsed_groups", json::array())) state.collapsedGroups.insert(id.get<std::string>());
    if (const auto k = sandboxKindFromName(j.value("sandbox_kind", std::string()))) state.sandboxKind = *k;
    if (const auto s = sandboxSupplyFromName(j.value("sandbox_supply", std::string()))) state.sandboxSupply = *s;
  } catch (const std::exception&) {
    return {};
  }
  return state;
}

bool saveUiState(const std::filesystem::path& path, const UiState& state) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::filesystem::path temp = path;
  temp += ".tmp";
  {
    std::ofstream out(temp);
    out << json{{"version", 1}, {"collapsed_groups", state.collapsedGroups},
                 {"sandbox_kind", sandboxKindName(state.sandboxKind)},
                 {"sandbox_supply", sandboxSupplyName(state.sandboxSupply)}}.dump(2) << '\n';
    if (!out) return false;
  }
  std::filesystem::rename(temp, path, ec);
  return !ec;
}

std::filesystem::path uiStatePath(const std::filesystem::path& saveDir) { return saveDir / "interfejs.json"; }

std::filesystem::path defaultSaveDir() {
  std::string appData;
#if defined(_MSC_VER)
  char* value = nullptr;
  size_t length = 0;
  if (_dupenv_s(&value, &length, "APPDATA") == 0 && value != nullptr) appData = value;
  std::free(value);
#elif defined(_WIN32)
  // MinGW: brak _dupenv_s przy linkowaniu
  if (const char* value = std::getenv("APPDATA")) appData = value;
#else
  if (const char* value = std::getenv("HOME")) appData = std::string(value) + "/.local/share";
#endif
  return appData.empty() ? std::filesystem::path("zapis") : std::filesystem::path(appData) / "Mechanizm";
}

std::filesystem::path progressPath(const std::filesystem::path& saveDir) { return saveDir / "postep.json"; }

namespace {
// Dawne id poziomów i ich obecne nazwy. Dzięki temu stare zapisy gracza dalej działają.
const std::map<std::string, std::string> kRenamedLevels{
    {"02_dioda", "02_diode"},       {"05_spawarka", "05_welder"},  {"06_impuls", "06_impulse"},
    {"06_pamiec", "03_pamiec"},     {"08_przetwornica", "08_converter"},
};
}  // namespace

std::string currentLevelId(const std::string& savedId) {
  const auto it = kRenamedLevels.find(savedId);
  return it == kRenamedLevels.end() ? savedId : it->second;
}

void migratePlayerSolutions(const std::filesystem::path& saveDir) {
  for (const auto& [oldId, newId] : kRenamedLevels) {
    const std::filesystem::path from = playerSolutionPath(saveDir, oldId);
    const std::filesystem::path to = playerSolutionPath(saveDir, newId);
    std::error_code ec;
    if (!std::filesystem::exists(from, ec)) continue;
    if (!std::filesystem::exists(to, ec)) {
      try {
        json j;
        {
          std::ifstream in(from);
          j = json::parse(in);
        }
        j["level_id"] = newId;
        std::ofstream out(to);
        out << j.dump(2) << '\n';
        if (!out) continue;
      } catch (const std::exception&) {
        continue;  // uszkodzony stary zapis zostaje, gdzie był
      }
    }
    std::filesystem::remove(from, ec);
  }
}

std::filesystem::path playerSolutionPath(const std::filesystem::path& saveDir, std::string_view levelId) {
  return saveDir / "rozwiazania" / (std::string(levelId) + ".json");
}

PlayerSolution loadPlayerSolution(const std::filesystem::path& saveDir, const Level& level) {
  PlayerSolution out{Solution{level.id}, {}};
  const std::filesystem::path saved = playerSolutionPath(saveDir, level.id);
  std::error_code ec;
  if (!std::filesystem::exists(saved, ec)) return out;
  // przeniesienie obok pod nazwą <id>.<tag>.json (kolejne: <id>.<tag>-2.json…); poprzednia kopia zostaje
  const auto setAside = [&](const std::string& tag, std::string_view info) {
    std::filesystem::path backup = saveDir / "rozwiazania" / (level.id + "." + tag + ".json");
    for (int n = 2; std::filesystem::exists(backup, ec); ++n) {
      backup = saveDir / "rozwiazania" / (level.id + "." + tag + "-" + std::to_string(n) + ".json");
    }
    std::filesystem::rename(saved, backup, ec);
    if (!ec) out.info = std::string(info);  // nie dało się przenieść: i tak nie wczytujemy
    return out;
  };
  Solution s;
  try {
    s = loadSolution(saved);
  } catch (const std::exception&) {
    return setAside("uszkodzony", kCorruptSolutionSetAsideInfo);
  }
  if (s.levelId != level.id) return out;
  if (level.board && s.format < kSolutionFormat) return setAside("stara-plytka", kOldSolutionSetAsideInfo);
  if (!validate(level, s).empty()) return setAside("nie-pasuje", kMismatchedSolutionSetAsideInfo);
  out.solution = std::move(s);
  return out;
}

}  // namespace game
