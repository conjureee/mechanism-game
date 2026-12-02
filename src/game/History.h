// History / RunHistory: ograniczone bufory pomiarów biegu.

#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "game/Assembly.h"
#include "sim/world/Components.h"
#include "sim/world/Simulation.h"

namespace game {

// Ograniczona historia jednej serii (czas, wartość): pierścień, najstarsze wpisy wypadają po przepełnieniu.
class History {
public:
  explicit History(size_t capacity);
  void push(double t, double v);
  size_t size() const { return size_; }
  double t(size_t i) const { return at(i).t; }  // i = 0: najstarszy wpis
  double v(size_t i) const { return at(i).v; }
  void clear();

private:
  struct Sample {
    double t = 0, v = 0;
  };
  const Sample& at(size_t i) const { return data_[(head_ + i) % data_.size()]; }
  std::vector<Sample> data_;
  size_t head_ = 0, size_ = 0;
};

// Jednowierszowy bilans energii. Dostarczona = zmagazynowana + rozproszona + odchyłka.
// Zmagazynowana (w UI: zmiana zmagazynowanej, bo bywa ujemna): kondensatory oraz przyrost energii mechanicznej (kinetyczna, potencjalna, sprężysta).
// Rozproszona: ciepło Joule'a, złącza LED, tarcie silników oraz strata mechaniczna (zawiasy, kontakty i tłumienie
// numeryczne pierwszego rzędu), wszystko to „zniknęło” z energii użytecznej.
// Odchyłka: to, czego dziennik nie wyjaśnia (błąd rozwiązywania obwodu).
struct EnergyLine {
  double suppliedJ = 0, storedJ = 0, dissipatedJ = 0, residualJ = 0;
  double pinFrictionJ = 0;  // w tym tarcie w łożyskach sworzni (osobny wiersz w bilansie)
  bool mechanicalFromNothing = false;  // strata mechaniczna wyraźnie ujemna: energia mechaniczna z niczego
};
EnergyLine energyLine(const sim::EnergyLedger&);

// Próbkowanie wykresów co 8 kroków symulacji (30 Hz), 2 minuty historii. Idzie za krokami, nie za klatkami,
// więc pauza i zwolnione tempo zachowują się zgodnie z czasem symulacji.
inline constexpr int kSampleEverySteps = 8;
inline constexpr size_t kHistoryCapacity = 3600;

class RunHistory {
public:
  RunHistory();
  void clear();
  // Wywołać po każdym kroku symulacji. `selectedPart`/`selectedJoint`: zaznaczenie w edytorze (albo nic).
  void onStep(const sim::Simulation&, const SimBindings&, const PlacedPart* selectedPart,
              std::optional<int> selectedJoint);

  // Domyślne serie energii (J): kinetyczna, potencjalna (względem startu), ze źródeł (narastająco), rozproszona.
  History kinetic, potential, supplied, dissipated;
  // Serie zaznaczenia; czyszczone przy zmianie zaznaczenia.
  History speed;    // m/s, część z pozą
  History current;  // A, część elektryczna: największy |I| w odstępie próbki
  History force;    // N, złącze (najbardziej obciążony sworzeń)
  bool hasSpeed = false, hasCurrent = false, hasForce = false;

private:
  long steps_ = 0;
  double basePotentialJ_ = 0;
  int partKey_ = -1, jointKey_ = -1;
  std::optional<Vec2> lastPos_;
  double currentPeak_ = 0;  // największy |I| zaznaczonej części od poprzedniej próbki
  double lastT_ = 0;
};

}  // namespace game
