// Rozkład LU z częściowym wyborem elementu głównego.

#include "sim/circuit/DenseLu.h"

#include <cmath>
#include <utility>

namespace sim {

// WZÓR: eliminacja Gaussa z częściowym wyborem elementu głównego (układ A * x = b)
bool solveDense(std::vector<double>& a, std::vector<double>& b, int n) {
  auto at = [&](int r, int c) -> double& { return a[static_cast<size_t>(r) * n + c]; };

  for (int col = 0; col < n; ++col) {
    // wybór elementu głównego: największy moduł w kolumnie
    int pivot = col;
    for (int r = col + 1; r < n; ++r) {
      if (std::abs(at(r, col)) > std::abs(at(pivot, col))) pivot = r;
    }
    if (std::abs(at(pivot, col)) < 1e-300) return false;
    if (pivot != col) {
      for (int c = 0; c < n; ++c) std::swap(at(col, c), at(pivot, c));
      std::swap(b[col], b[pivot]);
    }
    // eliminacja poniżej przekątnej
    for (int r = col + 1; r < n; ++r) {
      const double f = at(r, col) / at(col, col);
      if (f == 0.0) continue;
      for (int c = col; c < n; ++c) at(r, c) -= f * at(col, c);
      b[r] -= f * b[col];
    }
  }
  // podstawianie wsteczne
  for (int r = n - 1; r >= 0; --r) {
    double s = b[r];
    for (int c = r + 1; c < n; ++c) s -= at(r, c) * b[c];
    b[r] = s / at(r, r);
  }
  return true;
}

}  // namespace sim
