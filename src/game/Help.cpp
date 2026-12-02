// Rodziny rozwiązań wzorcowych i stopniowane podpowiedzi.

#include "game/Help.h"

#include <algorithm>
#include <string>

#include "game/LevelIo.h"

namespace game {

std::vector<ReferenceSolution> referenceSolutions(const std::filesystem::path& assets, std::string_view levelId) {
  std::vector<ReferenceSolution> out;
  const auto tryLoad = [&](const std::filesystem::path& path) {
    try {
      out.push_back({path, loadSolution(path)});
    } catch (const LoadError&) {
    }
  };
  const std::filesystem::path main = solutionPath(assets, levelId);
  if (std::filesystem::exists(main)) tryLoad(main);
  std::vector<std::filesystem::path> others;
  const std::string prefix = std::string(levelId) + ".";
  std::error_code ec;
  for (const auto& entry : std::filesystem::directory_iterator(assets / "solutions", ec)) {
    const std::string stem = entry.path().stem().string();
    if (entry.path().extension() != ".json" || !stem.starts_with(prefix) || stem == prefix + "naive") continue;
    others.push_back(entry.path());
  }
  std::sort(others.begin(), others.end());
  for (const auto& path : others) tryLoad(path);
  return out;
}

bool runCounts(const Solution& run, const std::optional<Solution>& shown) {
  if (!shown) return true;
  return run.parts != shown->parts || run.wires != shown->wires || run.joints != shown->joints ||
         run.traces != shown->traces;
}

}  // namespace game
