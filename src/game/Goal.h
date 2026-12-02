// GoalTracker: śledzi, czy cele są spełnione przez wymagany czas.

#pragma once

#include <string>
#include <utility>
#include <vector>

#include "game/Assembly.h"
#include "game/Level.h"

namespace game {

bool insideZone(Vec2 point, const Zone& zone);

// Śledzi cel: wszystkie warunki (ciało w strefie, światła) nieprzerwanie przez holdSeconds.
class GoalTracker {
public:
  void update(const Level&, const sim::Simulation&, const SimBindings&);  // po każdym kroku
  bool achieved() const { return achieved_; }
  double achievedAtS() const { return achievedAtS_; }
  double heldForS() const { return heldForS_; }
  bool bodyInZone() const { return inZone_; }
  bool failed() const { return failed_; }  // porażka przed końcem: zob. failReason()
  // Po polsku, bez kropki: światło przed goal.darkUntilS, spalona część (no_damage), pobór z sieci ponad limit,
  // obciążenie nie idzie za przyciskiem (follow), brak spawu do końca czasu (weld),
  // spalone radio, które miało przetrwać, albo całe radio do spalenia (pulse).
  const std::string& failReason() const { return failReason_; }

private:
  void fail(std::string reason);
  bool achieved_ = false, inZone_ = false, lightsOn_ = false, failed_ = false;
  bool held_ = false;  // warunki utrzymane przez holdSeconds (przy surviveUntilS przebieg trwa dalej)
  double achievedAtS_ = 0, heldForS_ = 0;
  std::string failReason_;
  double supplyWindowA_ = 0;  // Σ |I| źródeł przemiennych w bieżącym oknie
  int supplySteps_ = 0;
  double weldedAtS_ = -1;  // cel „spaw”: chwila powstania spawu
  std::vector<std::pair<double, double>> cellWindowA_;  // cel „zasilanie awaryjne”: Σ |I| i Σ I ogniw w oknie
  int cellSteps_ = 0;
  double burntAtS_ = -1;   // cel „impuls”: chwila spalenia ostatniego radia z `burn`
};

}  // namespace game
