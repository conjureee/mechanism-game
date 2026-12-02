// Interfejs wczytywania i zapisu poziomów/rozwiązań.

#pragma once

#include <filesystem>
#include <stdexcept>

#include "game/Level.h"

namespace game {

// Błąd odczytu pliku poziomu lub rozwiązania; what() zaczyna się od nazwy pliku.
struct LoadError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

Level loadLevel(const std::filesystem::path&);
Solution loadSolution(const std::filesystem::path&);
void saveSolution(const std::filesystem::path&, const Solution&);

double wireLength(const WireDef&);  // długość łamanej path, m

// Id poziomów w katalogu (pliki *.json bez rozszerzenia), posortowane.
std::vector<std::string> listLevelIds(const std::filesystem::path& levelsDir);
// Ścieżki plików poziomu i rozwiązania wzorcowego w katalogu zasobów: levels/<id>.json, solutions/<id>.json.
std::filesystem::path levelPath(const std::filesystem::path& assets, std::string_view id);
std::filesystem::path solutionPath(const std::filesystem::path& assets, std::string_view id);

// Pokazy: gotowe sceny piaskownicy w assets/demos, <id>.level.json i <id>.solution.json.
// watchFor to pole „watch_for” poziomu: jedno zdanie „na co patrzeć” na karcie.
struct DemoInfo {
  std::string id, name, watchFor;
  bool enginePreview = false;  // JSON `engine_preview`: scena mechaniczna, podgląd silnika
};
std::vector<DemoInfo> listDemos(const std::filesystem::path& assets);  // posortowane po id
std::filesystem::path demoLevelPath(const std::filesystem::path& assets, std::string_view id);
std::filesystem::path demoSolutionPath(const std::filesystem::path& assets, std::string_view id);

}  // namespace game
