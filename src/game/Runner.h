// Wynik przebiegu poziomu z wariantami.

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "game/Assembly.h"
#include "game/Level.h"

namespace game {

// Wynik jednego przebiegu poziomu z wariantami.
struct VariantOutcome {
  std::string name;
  bool success = false;
  std::string failReason;
  bool operator==(const VariantOutcome&) const = default;
};

struct RunResult {
  bool success = false;
  double timeS = 0;     // chwila spełnienia celu albo koniec przebiegu
  double energyJ = 0;   // energia oddana przez baterie
  double costZl = 0;
  int partCount = 0;
  std::string failReason;  // po polsku; pusty przy sukcesie
  // Poziom z wariantami: „podstawowy” i każdy wariant po kolei (pusty, gdy poziom nie ma wariantów). success, gdy
  // przeszły wszystkie; failReason pierwszego nieudanego wariantu zaczyna się od „wariant „nazwa”: ”. Czas
  // i energia (medale) pochodzą z przebiegu podstawowego.
  std::vector<VariantOutcome> variants;
};

double solutionCost(const Solution&);

// Poziom w wariancie: wciśnięcia przycisku i parametry części poziomu z wariantu, bez listy wariantów.
Level levelForVariant(const Level&, const LevelVariant&);
// Tylko warianty (bez przebiegu podstawowego), bez okna, dla ekranu wyniku w grze.
std::vector<VariantOutcome> runVariants(const Level&, const Solution&);

// Warianty liczone po kawałku (przegląd końcowy): ekran wyniku woła step() co klatkę z małym budżetem kroków
// symulacji, więc okno nie zamarza. Podział na kawałki nie zmienia wyniku, outcomes() po done() jest równe
// runVariants() dla tego samego poziomu i rozwiązania.
class VariantChecker {
public:
  VariantChecker(const Level&, const Solution&);
  ~VariantChecker();
  VariantChecker(const VariantChecker&) = delete;
  VariantChecker& operator=(const VariantChecker&) = delete;
  // Wykonuje co najwyżej maxSteps kroków symulacji (≥ 1); zwraca done().
  bool step(int maxSteps);
  bool done() const { return next_ >= level_.variants.size() && !current_; }
  const std::vector<VariantOutcome>& outcomes() const { return outcomes_; }
  size_t total() const { return level_.variants.size(); }

private:
  struct Run;
  Level level_;
  Solution solution_;
  size_t next_ = 0;
  std::unique_ptr<Run> current_;
  std::vector<VariantOutcome> outcomes_;
};

using StepObserver = std::function<void(const sim::Simulation&, const SimBindings&)>;
// Walidacja -> montaż -> kroki do spełnienia celu albo timeLimitS. Bez okna.
RunResult runLevel(const Level&, const Solution&, const StepObserver& onStep = {});

}  // namespace game
