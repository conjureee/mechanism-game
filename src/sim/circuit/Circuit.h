// Circuit: solver obwodu metodą potencjałów węzłowych (MNA).

#pragma once

#include <cstddef>
#include <vector>

namespace sim {

using NodeId = int;
struct ElementId {
  int index = -1;
};

// Model zastępczy dwójnika w jednej iteracji Newtona: I_ab = g·(V_a − V_b) + i.
struct Companion {
  double g;
  double i;
};

class NonlinearDevice;

// Sieć elektryczna rozwiązywana metodą węzłową (MNA).
// Elementy: opór z SEM w szeregu, źródła sterowane napięciem (VCCS, VCVS)
// oraz dwójniki zastępcze elementów nieliniowych (Companion).
// Każdy węzeł ma przewodność gmin = 1e-12 S do potencjału 0.
class Circuit {
public:
  static constexpr double kNodeGmin = 1e-12;  // przewodność każdego węzła do potencjału 0

  NodeId addNode();
  ElementId addResistor(NodeId a, NodeId b, double ohms);
  // Źródło SEM w szereg z oporem: I_ab = (V_a − V_b − emf) / seriesOhms.
  // Bateria: a = plus, emf = U₀ (rozładowanie ⇒ I_ab < 0). Silnik: a = plus, emf = kₑ·ω.
  ElementId addSource(NodeId a, NodeId b, double emf, double seriesOhms);
  void setResistance(ElementId, double ohms);
  void setEmf(ElementId, double emf);

  // Źródło prądowe sterowane napięciem: I_out(a->b) = g·(V_ctrlA − V_ctrlB),
  // prąd płynie z węzła outA przez źródło do outB (jak element G w SPICE).
  ElementId addVccs(NodeId outA, NodeId outB, NodeId ctrlA, NodeId ctrlB, double siemens);
  void setVccs(ElementId, double siemens);
  // Dwójnik zastępczy elementu nieliniowego, początkowo {0, 0} (rozwarcie).
  ElementId addCompanion(NodeId a, NodeId b);
  void setCompanion(ElementId, Companion);

  // Zwraca false, gdy macierz jest osobliwa albo wynik zawiera NaN/inf,
  // wtedy napięcia węzłów zostają bez zmian.
  bool solve();
  // Pętla Newtona: stemple elementów -> solve() -> sprawdzenie zbieżności, najwyżej
  // maxIterations razy. Zwraca liczbę iteracji albo −1 po wyczerpaniu limitu
  // lub po nieudanym solve(), wtedy zostaje ostatnie skończone rozwiązanie
  // (bez wyjątku i bez NaN). Nieudane solve() nigdy nie daje zbieżności.
  // Po nieudanym solve() dwójniki zastępcze i transkonduktancje VCCS wracają do wartości, z którymi liczono
  // ostatnie rozwiązanie, current() elementów spełnia wtedy KCL (bilans energii).
  // Po wyczerpaniu limitu zostaje ostatnie rozwiązanie, gdy jest ograniczone (skok węzła do kNewtonFallbackJumpV)
  // i spełnia KCL; inaczej rozwiązanie pierwszej iteracji, a w ostateczności stemple sprzed wywołania.
  int solveNonlinear(std::vector<NonlinearDevice*>& devices, int maxIterations);
  static constexpr double kNewtonFallbackJumpV = 1000.0;

  int nodeCount() const { return static_cast<int>(voltages_.size()); }
  double nodeVoltage(NodeId n) const { return voltages_[n]; }
  double current(ElementId) const;        // I_ab: od a do b przez element
  double voltageAcross(ElementId) const;  // V_a − V_b

private:
  bool kclHolds() const;  // prądy elementów spełniają KCL w każdym węźle (względnie 1e-9)
  struct Snapshot {
    std::vector<double> voltages;
    std::vector<Companion> comps;
    std::vector<double> gains;
  };
  int newtonPass(std::vector<NonlinearDevice*>& devices, int maxIterations, Snapshot* first = nullptr);
  enum class Kind { Branch, Vccs, Companion };
  // Branch: I_ab = (V_a − V_b − emf)/ohms + gm·(V_ctrlA − V_ctrlB)  (opór, SEM, VCVS)
  // Vccs:   I_ab = gm·(V_ctrlA − V_ctrlB)
  // Companion: I_ab = comp.g·(V_a − V_b) + comp.i
  struct Element {
    NodeId a, b;
    double ohms;
    double emf;
    Kind kind = Kind::Branch;
    NodeId ctrlA = -1, ctrlB = -1;  // −1: brak sterowania
    double gm = 0.0;
    Companion comp{0.0, 0.0};
  };
  std::vector<Element> elements_;
  std::vector<double> voltages_;

  // Przestrzeń robocza solve(), używana ponownie między wywołaniami (bez alokacji w podkroku). Topologia (skupiska
  // i wyspy) zależy tylko od listy elementów i liczby węzłów, a te po dodaniu się nie zmieniają.
  // Uwaga: pamięć podręczna topologii (rep_, islandReps_) jest unieważniana tylko przez zmianę liczby elementów lub
  // węzłów. Setter, który zmieniłby końcówki (a, b) albo rodzaj (kind) istniejącego elementu, musi wyzerować
  // topoNodes_ = -1, inaczej solve() użyje starych skupisk i wysp.
  void updateTopology();
  size_t topoElements_ = 0;
  int topoNodes_ = -1;
  std::vector<int> rep_;         // reprezentant skupiska każdego węzła
  std::vector<int> islandReps_;  // reprezentant skupiska z korzeniem każdej wyspy (rosnąco po korzeniu)
  std::vector<double> matrix_, rhs_, solved_;
  std::vector<Companion> lastSolved_;
  std::vector<double> lastGains_;
  std::vector<double> startVoltages_;  // solveNonlinear: stan sprzed wywołania
  std::vector<Companion> startComps_;
  std::vector<double> startGains_;
  Snapshot firstIteration_;
  mutable std::vector<double> kclSum_, kclScale_;  // kclHolds: bufory bez alokacji
};

}  // namespace sim
