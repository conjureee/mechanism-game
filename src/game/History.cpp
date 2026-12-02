// Historia serii pomiarów do wykresów i bilansu energii.

#include "game/History.h"

#include <algorithm>
#include <cmath>

namespace game {

History::History(size_t capacity) : data_(std::max<size_t>(capacity, 1)) {}

void History::push(double t, double v) {
  if (size_ < data_.size()) {
    data_[(head_ + size_) % data_.size()] = {t, v};
    ++size_;
  } else {
    data_[head_] = {t, v};  // nadpisuje najstarszy
    head_ = (head_ + 1) % data_.size();
  }
}

void History::clear() {
  head_ = 0;
  size_ = 0;
}

// WZÓR: zasada zachowania energii: E_dostarczona = E_zmagazynowana + E_rozproszona + błąd
EnergyLine energyLine(const sim::EnergyLedger& e) {
  EnergyLine line;
  line.suppliedJ = e.sourceJ;
  line.storedJ = e.storedJ + e.inductorJ + (e.mechanicalNowJ - e.mechanicalStartJ);
  line.dissipatedJ = e.jouleJ + e.diodeJ + e.transistorJ + e.analogJ + e.motorFrictionJ + e.mechanicalLossJ();
  // Odchyłka obejmuje stronę elektryczną (algebraiczny niedobór bilansu elektrycznego); stronę mechaniczną pilnuje znak
  // straty mechanicznej: ujemna ponad próg oznacza energię mechaniczną, która powstała z niczego.
  line.pinFrictionJ = e.pinFrictionJ;
  line.residualJ = line.suppliedJ - line.storedJ - line.dissipatedJ;
  const double gain = e.mechanicalNowJ - e.mechanicalStartJ;
  line.mechanicalFromNothing = e.mechanicalLossJ() < -std::max(1e-3, 1e-4 * std::max(e.sourceJ, std::abs(gain)));
  return line;
}

RunHistory::RunHistory()
    : kinetic(kHistoryCapacity),
      potential(kHistoryCapacity),
      supplied(kHistoryCapacity),
      dissipated(kHistoryCapacity),
      speed(kHistoryCapacity),
      current(kHistoryCapacity),
      force(kHistoryCapacity) {}

void RunHistory::clear() {
  for (History* h : {&kinetic, &potential, &supplied, &dissipated, &speed, &current, &force}) h->clear();
  hasSpeed = hasCurrent = hasForce = false;
  steps_ = 0;
  basePotentialJ_ = 0;
  partKey_ = jointKey_ = -1;
  lastPos_.reset();
  currentPeak_ = 0;
  lastT_ = 0;
}

void RunHistory::onStep(const sim::Simulation& sim, const SimBindings& bindings, const PlacedPart* part,
                        std::optional<int> joint) {
  ++steps_;
  const sim::EnergyLedger& e = sim.energy();
  // Zamrożona (płaszczyzna zatrzymania) bryła zachowuje swoją energię z chwili zatrzymania jako potencjalną:
  // kinetyczna spada wtedy skokowo do zera, a potencjalna rośnie o tyle samo (suma bez zmian, jak w dzienniku).
  const double kin = sim.physics().kineticEnergy();
  basePotentialJ_ = e.mechanicalStartJ;  // start w spoczynku: kinetyczna 0, więc kin + pot = zmiana energii mechanicznej

  const int partKey = part ? part->id : -1;
  const int jointKey = joint ? *joint : -1;
  if (partKey != partKey_ || jointKey != jointKey_) {  // nowe zaznaczenie: stare serie nie należą do niego
    speed.clear();
    current.clear();
    force.clear();
    lastPos_.reset();
    currentPeak_ = 0.0;
    partKey_ = partKey;
    jointKey_ = jointKey;
  }

  hasSpeed = part != nullptr;
  hasCurrent = part && bindings.components.contains(part->id);
  hasForce = joint && bindings.jointPins.contains(*joint);
  // prąd z każdego kroku, a na wykres największy |I| od poprzedniej próbki, krótki szczyt (prąd rozruchowy
  // zimnej żarówki trwa ok. 0,1 s) nie ginie między próbkami co 8 kroków
  if (hasCurrent) {
    currentPeak_ = std::max(currentPeak_, std::abs(sim.readout(bindings.components.at(part->id)).current));
  }

  if (steps_ % kSampleEverySteps != 0) return;
  const double t = sim.time();
  const EnergyLine line = energyLine(e);
  kinetic.push(t, kin);
  potential.push(t, e.mechanicalNowJ - kin - basePotentialJ_);
  supplied.push(t, line.suppliedJ);
  dissipated.push(t, line.dissipatedJ);

  if (part) {
    const PartPose pose = partPose(sim, bindings, *part);
    if (lastPos_ && t > lastT_) {
      speed.push(t, (pose.pos - *lastPos_).length() / (t - lastT_));
    }
    lastPos_ = pose.pos;
    lastT_ = t;
    if (hasCurrent) current.push(t, currentPeak_);
    currentPeak_ = 0.0;
  }
  if (joint) {
    if (const auto it = bindings.jointPins.find(*joint); it != bindings.jointPins.end()) {
      float newtons = 0.f;
      for (const sim::PinRef& pin : it->second) newtons = std::max(newtons, sim.physics().pinForce(pin));
      force.push(t, newtons);
    }
  }
}

}  // namespace game
