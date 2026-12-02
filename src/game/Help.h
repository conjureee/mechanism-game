// Pomoc poziomu: podpowiedzi i rozwiązania wzorcowe.

#pragma once

#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

#include "game/Level.h"

namespace game {

// rodzina rozwiązań wzorcowych poziomu, plik i wczytane rozwiązanie (z nazwą i wyjaśnieniem).
struct ReferenceSolution {
  std::filesystem::path path;
  Solution solution;
};

// Rozwiązania do pokazania graczowi: solutions/<id>.json (pierwsze), potem <id>.<nazwa>.json w kolejności nazw,
// bez naiwnego (<id>.naive.json, ono przegrywa). Plik, którego nie da się wczytać, jest pomijany.
std::vector<ReferenceSolution> referenceSolutions(const std::filesystem::path& assets, std::string_view levelId);

// Reguła: bieg na rozwiązaniu pokazanym przyciskiem „Pokaż rozwiązanie”, bez żadnej zmiany, nie zalicza
// poziomu i nie daje medali. `shown`, rozwiązanie wczytane z wzorca (brak: nic nie pokazano).
bool runCounts(const Solution& run, const std::optional<Solution>& shown);

}  // namespace game
