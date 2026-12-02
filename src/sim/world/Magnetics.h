// Magnetics: indukcyjności i sprzężenia.

#pragma once

#include <map>
#include <utility>
#include <vector>

#include "sim/circuit/Circuit.h"

namespace sim {

constexpr double kMu0 = 1.25663706212e-6;  // H/m, przenikalność magnetyczna próżni

// Najmniejsza odległość, dla której liczy się wzór dipolowy: dwa promienie większej z pętli, nie mniej niż 1 cm.
double kMinDipoleDistance(double areaCoil, double areaLoop);

// Indukcyjność wzajemna cewki (N zwojów, pole A_c) i jednozwojowej pętli odbiorczej (pole A_p) leżących współosiowo
// w odległości r, z pola dipola magnetycznego na osi: B = μ₀·N·I·A_c / (2π r³), strumień przez pętlę B·A_p, więc
//   M = μ₀·N·A_c·A_p / (2π r³).
// Wzór obowiązuje dla r ≫ rozmiaru cewki i pętli (pole dalekie). Bliżej niż kMinDipoleDistance jest błędny
// (rośnie bez ograniczenia), więc r jest tam obcinane do tej odległości.
double mutualFromDipole(double turnsCoil, double areaCoil, double areaLoop, double distanceM);

// Cewki z oporem uzwojenia, sprzężone indukcyjnościami wzajemnymi, w modelu Eulera wstecz w podkroku h.
// Dla wektora prądów cewek i (macierz indukcyjności L z M poza przekątną, R diagonalna):
//   U = R·i_n + L·(i_n − i_{n−1})/h  ⇒  i_n = Y·U + Y·(L/h)·i_{n−1},  Y = (R + L/h)⁻¹.
// W obwodzie każda cewka k to gałąź z oporem 1/Y_kk i SEM −c_k/Y_kk (c = Y·(L/h)·i_{n−1}) oraz źródła VCCS
// o transkonduktancji Y_kj sterowane napięciem cewek j z tej samej grupy sprzężonych (Y wiąże też cewki sprzężone
// pośrednio). Cewka sprzężona ma upływ kControlGmin między zaciskami (R7, jej zaciski sterują źródłami VCCS).
// Energia (R6, z prądów obwodu): pobrana Σ U_k·i_k·h, zmagazynowana ½·iᵀ·L·i = Σ ½L_k·i_k² + Σ M·i_k·i_j;
// różnica to ciepło: I²R uzwojeń, rozpraszanie Eulera wstecz i, przy przerwanym obwodzie, łuk na styku.
class Magnetics {
public:
  int addInductor(Circuit&, NodeId a, NodeId b, double henry, double ohms);
  // Zwraca numer sprzężenia (do setCoupling). |M| obcinane do 0,999·√(L₁L₂) (współczynnik sprzężenia < 1).
  int addCoupling(Circuit&, int inductorA, int inductorB, double mutualHenry);
  void setCoupling(int coupling, double mutualHenry);

  // Przed rozwiązaniem podkroku: gałęzie i VCCS z prądów poprzedniego podkroku.
  void stamp(Circuit&, double h);
  // Po rozwiązaniu: prądy cewek z obwodu; zwraca ciepło podkroku [J] (pobrane − przyrost zmagazynowanej).
  double finishSubstep(const Circuit&, double h);

  int count() const { return static_cast<int>(coils_.size()); }
  ElementId branch(int i) const { return coils_[static_cast<size_t>(i)].branch; }
  double current(int i) const { return coils_[static_cast<size_t>(i)].current; }
  double voltage(const Circuit& c, int i) const;
  double windingOhms(int i) const { return coils_[static_cast<size_t>(i)].ohms; }
  double storedJ() const;

private:
  struct Coil {
    NodeId a, b;
    double henry, ohms;
    ElementId branch;
    ElementId leak{-1};  // kControlGmin, gdy cewka jest sprzężona
    double current = 0.0;
  };
  struct Coupling {
    int a, b;
    double henry;
  };
  double mutual(const Coupling&) const;
  double inductance(int i, int j) const;  // element macierzy L
  void rebuild(double h);

  std::vector<Coil> coils_;
  std::vector<Coupling> couplings_;
  std::map<std::pair<int, int>, ElementId> vccs_;  // (k, j): prąd cewki k sterowany napięciem cewki j
  std::vector<double> y_;  // Y = (R + L/h)⁻¹, n×n wierszami
  double h_ = 0.0;
  bool dirty_ = true;
};

}  // namespace sim
