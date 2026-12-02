// DenseLu: rozwiązywanie układu A·x = b.

#pragma once

#include <vector>

namespace sim {

// Rozwiązuje A·x = b metodą Gaussa z częściowym wyborem elementu głównego.
// `a`, macierz n×n zapisana wierszami (niszczona), `b`, prawa strona, na wyjściu x.
// Zwraca false, gdy macierz jest osobliwa (element główny < 1e-300).
bool solveDense(std::vector<double>& a, std::vector<double>& b, int n);

}  // namespace sim
