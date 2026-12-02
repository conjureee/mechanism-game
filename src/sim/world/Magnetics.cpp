// Cewki, sprzężenia magnetyczne i transformatory.

#include "sim/world/Magnetics.h"

#include <algorithm>
#include <cmath>

#include "core/Units.h"
#include "sim/circuit/DenseLu.h"
#include "sim/circuit/Nonlinear.h"

namespace sim {

namespace {
constexpr double kMinWindingOhms = 1e-6;  // Y = (R + L/h)⁻¹ zawsze istnieje
constexpr double kMaxCouplingK = 0.999;   // |M| ≤ k·√(L₁L₂): macierz L dodatnio określona
}  // namespace

double kMinDipoleDistance(double areaCoil, double areaLoop) {
  const double radius = std::sqrt(std::max(areaCoil, areaLoop) / kPi);
  return std::max(0.01, 2.0 * radius);
}

// WZÓR: pole dipola magnetycznego na osi: B = μ0 * N * I * A / (2π * r³)
// Indukcyjność wzajemna: M = Φ / I = μ0 * N * A_c * A_p / (2π * r³)
double mutualFromDipole(double turnsCoil, double areaCoil, double areaLoop, double distanceM) {
  const double r = std::max(distanceM, kMinDipoleDistance(areaCoil, areaLoop));
  return kMu0 * turnsCoil * areaCoil * areaLoop / (2.0 * kPi * r * r * r);
}

int Magnetics::addInductor(Circuit& c, NodeId a, NodeId b, double henry, double ohms) {
  Coil coil{a, b, std::max(henry, 0.0), std::max(ohms, kMinWindingOhms), c.addResistor(a, b, 1.0)};
  coils_.push_back(coil);
  dirty_ = true;
  return count() - 1;
}

int Magnetics::addCoupling(Circuit& c, int inductorA, int inductorB, double mutualHenry) {
  couplings_.push_back({inductorA, inductorB, mutualHenry});
  for (const int i : {inductorA, inductorB}) {
    Coil& coil = coils_[static_cast<size_t>(i)];
    if (coil.leak.index < 0) coil.leak = c.addResistor(coil.a, coil.b, 1.0 / kControlGmin);  // R7
  }
  // Grupy cewek sprzężonych (także pośrednio): Y wiąże każdą parę w grupie, więc każda para dostaje swoje VCCS.
  const int n = count();
  std::vector<int> group(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) group[static_cast<size_t>(i)] = i;
  bool changed = true;
  while (changed) {
    changed = false;
    for (const Coupling& k : couplings_) {
      const int lo = std::min(group[static_cast<size_t>(k.a)], group[static_cast<size_t>(k.b)]);
      for (const int i : {k.a, k.b}) {
        if (group[static_cast<size_t>(i)] != lo) {
          group[static_cast<size_t>(i)] = lo;
          changed = true;
        }
      }
    }
  }
  for (int k = 0; k < n; ++k) {
    for (int j = 0; j < n; ++j) {
      if (k == j || group[static_cast<size_t>(k)] != group[static_cast<size_t>(j)] || vccs_.count({k, j}) > 0) continue;
      const Coil& out = coils_[static_cast<size_t>(k)];
      const Coil& ctrl = coils_[static_cast<size_t>(j)];
      vccs_[{k, j}] = c.addVccs(out.a, out.b, ctrl.a, ctrl.b, 0.0);
    }
  }
  dirty_ = true;
  return static_cast<int>(couplings_.size() - 1);
}

void Magnetics::setCoupling(int coupling, double mutualHenry) {
  couplings_[static_cast<size_t>(coupling)].henry = mutualHenry;
  dirty_ = true;
}

// WZÓR: ograniczenie indukcyjności wzajemnej: |M| <= k * √(L1 * L2)
double Magnetics::mutual(const Coupling& k) const {
  const double limit = kMaxCouplingK * std::sqrt(coils_[static_cast<size_t>(k.a)].henry * coils_[static_cast<size_t>(k.b)].henry);
  return std::clamp(std::isfinite(k.henry) ? k.henry : 0.0, -limit, limit);
}

double Magnetics::inductance(int i, int j) const {
  if (i == j) return coils_[static_cast<size_t>(i)].henry;
  double m = 0.0;
  for (const Coupling& k : couplings_) {
    if ((k.a == i && k.b == j) || (k.a == j && k.b == i)) m += mutual(k);
  }
  return m;
}

// WZÓR: cewki sprzężone (prawo indukcji Faradaya): U = R * i + L * di/dt, L to macierz indukcyjności
void Magnetics::rebuild(double h) {
  const int n = count();
  const size_t nn = static_cast<size_t>(n);
  y_.assign(nn * nn, 0.0);
  for (int col = 0; col < n; ++col) {
    std::vector<double> z(nn * nn);
    for (int i = 0; i < n; ++i) {
      for (int j = 0; j < n; ++j) {
        z[static_cast<size_t>(i) * nn + static_cast<size_t>(j)] =
            inductance(i, j) / h + (i == j ? coils_[static_cast<size_t>(i)].ohms : 0.0);
      }
    }
    std::vector<double> e(nn, 0.0);
    e[static_cast<size_t>(col)] = 1.0;
    if (!solveDense(z, e, n)) continue;  // Z jest dodatnio określona (R > 0, |k| < 1), nie powinno się zdarzyć
    for (int i = 0; i < n; ++i) y_[static_cast<size_t>(i) * nn + static_cast<size_t>(col)] = e[static_cast<size_t>(i)];
  }
  h_ = h;
  dirty_ = false;
}

void Magnetics::stamp(Circuit& c, double h) {
  if (coils_.empty()) return;
  if (dirty_ || h != h_) rebuild(h);
  const int n = count();
  const size_t nn = static_cast<size_t>(n);
  // c = Y·(L/h)·i_{n−1}
  std::vector<double> flux(nn, 0.0);
  for (int i = 0; i < n; ++i) {
    for (int j = 0; j < n; ++j) flux[static_cast<size_t>(i)] += inductance(i, j) / h * coils_[static_cast<size_t>(j)].current;
  }
  for (int i = 0; i < n; ++i) {
    double ci = 0.0;
    for (int j = 0; j < n; ++j) ci += y_[static_cast<size_t>(i) * nn + static_cast<size_t>(j)] * flux[static_cast<size_t>(j)];
    const double g = y_[static_cast<size_t>(i) * nn + static_cast<size_t>(i)];
    // I = (U − emf)·g = g·U + c_i ⇒ emf = −c_i/g
    c.setResistance(coils_[static_cast<size_t>(i)].branch, 1.0 / g);
    c.setEmf(coils_[static_cast<size_t>(i)].branch, -ci / g);
  }
  for (const auto& [kj, e] : vccs_) {
    c.setVccs(e, y_[static_cast<size_t>(kj.first) * nn + static_cast<size_t>(kj.second)]);
  }
}

double Magnetics::voltage(const Circuit& c, int i) const {
  const Coil& coil = coils_[static_cast<size_t>(i)];
  return c.nodeVoltage(coil.a) - c.nodeVoltage(coil.b);
}

double Magnetics::finishSubstep(const Circuit& c, double h) {
  if (coils_.empty()) return 0.0;
  const double before = storedJ();
  double absorbedJ = 0.0;
  for (int i = 0; i < count(); ++i) {
    Coil& coil = coils_[static_cast<size_t>(i)];
    double current = c.current(coil.branch);
    for (const auto& [kj, e] : vccs_) {
      if (kj.first == i) current += c.current(e);
    }
    coil.current = current;
    const double u = voltage(c, i);
    absorbedJ += u * current * h;
    if (coil.leak.index >= 0) absorbedJ += u * c.current(coil.leak) * h;  // upływ ciepło
  }
  return absorbedJ - (storedJ() - before);
}

// WZÓR: energia pola magnetycznego cewek: E = ½ * suma L_jk * i_j * i_k
double Magnetics::storedJ() const {
  double e = 0.0;
  for (int i = 0; i < count(); ++i) {
    for (int j = 0; j < count(); ++j) {
      e += 0.5 * inductance(i, j) * coils_[static_cast<size_t>(i)].current * coils_[static_cast<size_t>(j)].current;
    }
  }
  return e;
}

}  // namespace sim
