// CurrentLimitedSource: zasilacz z ograniczeniem prądu.

#pragma once

#include <algorithm>
#include <cmath>

#include "sim/circuit/Nonlinear.h"

namespace sim {

// zasilacz stabilizowany z ograniczeniem prądu (tryb stałoprądowy). Charakterystyka wyjścia, prąd oddawany
// z plusa: I = min((E − U)/R_w, I_lim). Poniżej progu U = E − R_w·I_lim to zwykłe źródło z oporem wewnętrznym;
// powyżej obciążenie dostaje stały prąd I_lim, a napięcie na zaciskach spada (przy zwarciu do I_lim·R_obc).
// Element jest dwójnikiem zastępczym (Companion) rozwiązywanym przez Newtona, a charakterystyka jest ciągła i
// kawałkami liniowa. Prąd przez element liczy się z obwodu (KCL), więc bilans energii księguje moc oddaną na zaciskach.
class CurrentLimitedSource : public NonlinearDevice {
public:
  CurrentLimitedSource(Circuit& c, NodeId plus, NodeId minus, double volts, double ohms, double limitA)
      : plus_(plus), minus_(minus), volts_(volts), ohms_((std::max)(ohms, 1e-6)), limitA_(limitA),
        element_(c.addCompanion(plus, minus)) {
    c.setCompanion(element_, linear(false));
  }

  void stamp(Circuit& c, bool /*firstIteration*/) override {
    if (open_) return;
    limited_ = terminalVolts(c) < volts_ - ohms_ * limitA_;
    c.setCompanion(element_, linear(limited_));
  }
  bool converged(const Circuit& c) const override {
    if (open_) return true;
    const double u = terminalVolts(c);
    const Companion lin = linear(limited_);
    const double iLin = lin.g * u + lin.i, iTrue = trueCurrentIab(u);
    return std::abs(iTrue - iLin) < 1e-9 + 1e-6 * std::abs(iTrue);
  }
  double powerW(const Circuit& c) const override { return -terminalVolts(c) * trueCurrentIab(terminalVolts(c)); }

  // Zasilacz wyłączony: zaciski rozwarte.
  void open(Circuit& c) {
    open_ = true;
    limited_ = false;
    c.setCompanion(element_, {0.0, 0.0});
  }
  bool isOpen() const { return open_; }
  ElementId element() const { return element_; }
  double limitA() const { return limitA_; }
  double volts() const { return volts_; }
  double terminalVolts(const Circuit& c) const { return c.nodeVoltage(plus_) - c.nodeVoltage(minus_); }

private:
  Companion linear(bool limited) const {
    return limited ? Companion{0.0, -limitA_} : Companion{1.0 / ohms_, -volts_ / ohms_};
  }
  // WZÓR: zasilacz z ograniczeniem prądu: I = min((E - U) / R_w, I_lim)
  double trueCurrentIab(double u) const { return (std::max)((u - volts_) / ohms_, -limitA_); }

  NodeId plus_, minus_;
  double volts_, ohms_, limitA_;
  ElementId element_;
  bool open_ = false;
  bool limited_ = false;
};

}  // namespace sim
