// Wzmacniacz operacyjny, komparator, stabilizator: modele.

#include "sim/world/Analog.h"

#include <algorithm>
#include <cmath>

namespace sim {

namespace {
bool closeCurrent(double iTrue, double iLin) { return std::abs(iTrue - iLin) < 1e-9 + 1e-6 * std::abs(iTrue); }

// Prąd spoczynkowy I_q·tanh(U/1 V) i jego pochodna: przy zasilaniu ponad ok. 2 V to stałe I_q, bez zasilania
// zero, przy zasilaniu odwrotnym prąd też odwrotny, moc U·I zawsze nieujemna.
double quiescentCurrent(double amps, double volts) { return amps * std::tanh(volts / kQuiescentKneeV); }
double quiescentSlope(double amps, double volts) {
  const double t = std::tanh(volts / kQuiescentKneeV);
  return amps / kQuiescentKneeV * (1.0 - t * t);
}
}  // namespace

// --- wzmacniacz operacyjny i komparator ---

OpAmpDevice::OpAmpDevice(Circuit& c, NodeId inP, NodeId inN, NodeId out, NodeId vPlus, NodeId vMinus,
                         const OpAmpParams& p, double substepS)
    : params_(p),
      inP_(inP),
      inN_(inN),
      out_(out),
      vPlus_(vPlus),
      vMinus_(vMinus),
      maxStepV_(p.slewVPerS * substepS),
      up_(addCompanion(c, vPlus, out)),
      upVd_(addVccs(c, vPlus, out, inP, inN)),
      upS_(addVccs(c, vPlus, out, vPlus, vMinus)),
      down_(addCompanion(c, out, vMinus)),
      downVd_(addVccs(c, out, vMinus, inP, inN)),
      downS_(addVccs(c, out, vMinus, vPlus, vMinus)),
      rails_(addCompanion(c, vPlus, vMinus)),
      leakP_(addCompanion(c, inP, vMinus)),
      leakN_(addCompanion(c, inN, vMinus)) {
  c.setCompanion(leakP_, {kControlGmin, 0.0});
  c.setCompanion(leakN_, {kControlGmin, 0.0});
}

OpAmpDevice::Region OpAmpDevice::regionOf(double vd, double s) const {
  if (params_.comparatorHysteresisV > 0.0) return high_ ? High : Low;
  const double y = 0.5 * s + params_.gain * vd;
  if (y >= s - kOpAmpHeadroomV) return High;
  if (y <= kOpAmpHeadroomV) return Low;
  return Linear;
}

// WZÓR: wzmacniacz operacyjny: U_wy = U_zas/2 + A * (U+ - U-), ograniczone napięciem zasilania
OpAmpDevice::Drive OpAmpDevice::drive(double vd, double s, double u, Region region) const {
  const double enable = std::clamp((s - 2.0 * kOpAmpHeadroomV) / kOpAmpEnableRampV, 0.0, 1.0);
  if (enable <= 0.0) return {0.0, 0.0, 0.0, 0.0};  // bez zasilania stopień wyjściowy jest wyłączony
  const double dEnable = enable < 1.0 ? 1.0 / kOpAmpEnableRampV : 0.0;
  double target = 0.0, dVd = 0.0, dS = 0.0;  // U_cel względem V− i pochodne
  switch (region) {
    case High:
      target = s - kOpAmpHeadroomV;
      dS = 1.0;
      break;
    case Low:
      target = kOpAmpHeadroomV;
      break;
    case Linear:
      target = 0.5 * s + params_.gain * vd;
      dVd = params_.gain;
      dS = 0.5;
      break;
  }
  if (hasPrevious_) {  // szybkość narastania względem końca poprzedniego podkroku
    const double lo = previousTarget_ - maxStepV_, hi = previousTarget_ + maxStepV_;
    if (target < lo || target > hi) {
      target = std::clamp(target, lo, hi);
      dVd = dS = 0.0;
    }
  }
  const double g = 1.0 / std::max(params_.outOhms, 1e-6);
  return {enable * g * (target - u), enable * g * dVd, dEnable * g * (target - u) + enable * g * dS, -enable * g};
}

void OpAmpDevice::stamp(Circuit& c, bool firstIteration) {
  // Jak inne elementy: każda iteracja rusza z ostatniego rozwiązania obwodu. Wzmacniacz w pętli z ujemnym
  // sprzężeniem, linearyzowany w nasyceniu, przeskakuje z szyny na szynę (wzmocnienie 0 w nasyceniu). Gdy nowy
  // punkt leży w nasyceniu po przeciwnej stronie niż poprzedni, linearyzuje się w obszarze liniowym (U_d = 0),
  // tam model jest dokładnie liniowy, więc następne rozwiązanie trafia w punkt pracy.
  const double s = c.nodeVoltage(vPlus_) - c.nodeVoltage(vMinus_);
  double vdNow = vd(c);
  if (firstIteration) {
    latched_ = false;
    regionFlips_ = 0;
  }
  Region region = regionOf(vdNow, s);
  // Dodatnie sprzężenie (przerzutnik Schmitta na wzmacniaczu): Newton raz po raz proponuje szynę przeciwną do
  // poprzedniej (wzmacniacz z ujemnym sprzężeniem po jednym takim skoku zbiega w obszarze liniowym). Po
  // kOpAmpLatchFlips takich skokach w jednym rozwiązaniu wyjście zostaje na szynie wskazanej znakiem U_d,
  // prawdziwy wzmacniacz przechodzi z szyny na szynę w mikrosekundy, krótko wobec podkroku.
  if (!latched_ && !firstIteration && region != Linear && region == -region_ && params_.comparatorHysteresisV <= 0.0 &&
      ++regionFlips_ > kOpAmpLatchFlips) {
    latched_ = true;
    latchedRegion_ = vdNow >= 0.0 ? High : Low;
  }
  if (latched_) {
    region = latchedRegion_;
  } else if (region != Linear && region == -region_ && params_.comparatorHysteresisV <= 0.0) {
    region = Linear;
    vdNow = 0.0;
  }
  vdLin_ = vdNow;
  sLin_ = s;
  uLin_ = outputVoltage(c);
  region_ = region;
  lin_ = drive(vdLin_, sLin_, uLin_, region_);

  // I = I₀ + ∂I/∂U_d·ΔU_d + ∂I/∂U_zas·ΔU_zas + ∂I/∂u·Δu. Gałąź V+ -> wy ma napięcie w = U_zas − u, gałąź wy -> V−
  // napięcie u; przewodność dwójnika −∂I/∂u ≥ 0, reszta przez VCCS sterowane U_d i U_zas.
  const Drive& d = lin_;
  if (d.current >= 0.0) {
    const double w = sLin_ - uLin_;
    c.setCompanion(up_, {-d.dU, d.current - d.dVd * vdLin_ - (d.dS + d.dU) * sLin_ + d.dU * w});
    c.setVccs(upVd_, d.dVd);
    c.setVccs(upS_, d.dS + d.dU);
    c.setCompanion(down_, {0.0, 0.0});
    c.setVccs(downVd_, 0.0);
    c.setVccs(downS_, 0.0);
  } else {
    c.setCompanion(down_, {-d.dU, -d.current + d.dVd * vdLin_ + d.dS * sLin_ + d.dU * uLin_});
    c.setVccs(downVd_, -d.dVd);
    c.setVccs(downS_, -d.dS);
    c.setCompanion(up_, {0.0, 0.0});
    c.setVccs(upVd_, 0.0);
    c.setVccs(upS_, 0.0);
  }
  qLin_ = quiescentCurrent(params_.quiescentA, sLin_);
  qSlope_ = quiescentSlope(params_.quiescentA, sLin_);
  c.setCompanion(rails_, {qSlope_, qLin_ - qSlope_ * sLin_});
  c.setCompanion(leakP_, {kControlGmin, 0.0});
  c.setCompanion(leakN_, {kControlGmin, 0.0});
}

bool OpAmpDevice::converged(const Circuit& c) const {
  const double vdNow = vd(c), s = supply(c), u = outputVoltage(c);
  if (std::abs(vdNow - vdLin_) >= 1e-6 || std::abs(s - sLin_) >= 1e-6 || std::abs(u - uLin_) >= 1e-6) return false;
  const double iTrue = drive(vdNow, s, u, effectiveRegion(vdNow, s)).current;
  const double iLin =
      lin_.current + lin_.dVd * (vdNow - vdLin_) + lin_.dS * (s - sLin_) + lin_.dU * (u - uLin_);
  const bool sourcing = lin_.current >= 0.0;
  return closeCurrent(std::max(iTrue, 0.0), sourcing ? iLin : 0.0) &&
         closeCurrent(std::max(-iTrue, 0.0), sourcing ? 0.0 : -iLin) &&
         closeCurrent(quiescentCurrent(params_.quiescentA, s), qLin_ + qSlope_ * (s - sLin_));
}

double OpAmpDevice::powerW(const Circuit& c) const {
  const double vdNow = vd(c), s = supply(c), u = outputVoltage(c);
  const double i = drive(vdNow, s, u, effectiveRegion(vdNow, s)).current;
  const double inP = c.nodeVoltage(inP_) - c.nodeVoltage(vMinus_), inN = c.nodeVoltage(inN_) - c.nodeVoltage(vMinus_);
  return std::max(i, 0.0) * (s - u) + std::max(-i, 0.0) * u + quiescentCurrent(params_.quiescentA, s) * s +
         kControlGmin * (inP * inP + inN * inN);
}

void OpAmpDevice::endSubstep(const Circuit& c) {
  // Cel wyjścia z rozwiązanego podkroku, w stanie komparatora, z którym go liczono: odniesienie szybkości narastania.
  const double vdNow = vd(c), s = supply(c);
  const Drive d = drive(vdNow, s, outputVoltage(c), effectiveRegion(vdNow, s));
  const double g = 1.0 / std::max(params_.outOhms, 1e-6);
  const double enable = std::clamp((s - 2.0 * kOpAmpHeadroomV) / kOpAmpEnableRampV, 0.0, 1.0);
  if (enable > 0.0) {
    previousTarget_ = outputVoltage(c) + d.current / (enable * g);
    hasPrevious_ = true;
  }
  // Komparator: stan zmienia się tylko tu, raz na podkrok, więc w obrębie podkroku nie drga, a próg jest
  // przekroczony najwyżej o zmianę wejścia w jednym podkroku.
  const double half = 0.5 * params_.comparatorHysteresisV;
  if (params_.comparatorHysteresisV > 0.0) {
    if (vdNow > half) high_ = true;
    if (vdNow < -half) high_ = false;
  }
}

double OpAmpDevice::outputCurrent(const Circuit& c) const {
  return c.current(up_) + c.current(upVd_) + c.current(upS_) - c.current(down_) - c.current(downVd_) -
         c.current(downS_);
}

// --- stabilizator ---

RegulatorDevice::RegulatorDevice(Circuit& c, NodeId in, NodeId gnd, NodeId out, double volts)
    : in_(in),
      gnd_(gnd),
      out_(out),
      volts_(volts),
      pass_(addCompanion(c, in, out)),
      passGain_(addVccs(c, in, out, in, gnd)),
      rest_(addCompanion(c, in, gnd)) {}

// WZÓR: stabilizator liniowy: U_wy = min(U_nast, U_we - U_dropout)
double RegulatorDevice::passCurrent(double in, double u, bool& on, double& dIn) const {
  const double g = 1.0 / kRegulatorOutOhms;
  const bool regulating = in - kRegulatorDropoutV >= volts_;
  const double target = regulating ? volts_ : in - kRegulatorDropoutV;
  const double x = g * (target - u);
  on = !shutdown_ && x > 0.0;  // tranzystor przepustowy nie wciąga prądu z wyjścia
  dIn = on && !regulating ? g : 0.0;
  return on ? x : 0.0;
}

void RegulatorDevice::stamp(Circuit& c, bool /*firstIteration*/) {
  inLin_ = c.nodeVoltage(in_) - c.nodeVoltage(gnd_);
  uLin_ = outputVoltage(c);
  bool on = false;
  double dIn = 0.0;
  iLin_ = passCurrent(inLin_, uLin_, on, dIn);
  const double g = on ? 1.0 / kRegulatorOutOhms : 0.0;
  dInLin_ = dIn;
  dULin_ = -g;
  // I = I₀ + ∂I/∂U_we·ΔU_we − g·Δu; napięcie gałęzi IN -> OUT w = U_we − u: dwójnik g, VCCS (∂I/∂U_we − g)·U_we
  const double w = inLin_ - uLin_;
  c.setCompanion(pass_, {g, iLin_ - (dIn - g) * inLin_ - g * w});
  c.setVccs(passGain_, dIn - g);
  qLin_ = quiescentCurrent(kRegulatorQuiescentA, inLin_);
  qSlope_ = quiescentSlope(kRegulatorQuiescentA, inLin_);
  c.setCompanion(rest_, {qSlope_, qLin_ - qSlope_ * inLin_});
}

bool RegulatorDevice::converged(const Circuit& c) const {
  const double in = c.nodeVoltage(in_) - c.nodeVoltage(gnd_), u = outputVoltage(c);
  if (std::abs(in - inLin_) >= 1e-6 || std::abs(u - uLin_) >= 1e-6) return false;
  bool on = false;
  double dIn = 0.0;
  const double iTrue = passCurrent(in, u, on, dIn);
  return closeCurrent(iTrue, iLin_ + dInLin_ * (in - inLin_) + dULin_ * (u - uLin_)) &&
         closeCurrent(quiescentCurrent(kRegulatorQuiescentA, in), qLin_ + qSlope_ * (in - inLin_));
}

double RegulatorDevice::powerW(const Circuit& c) const {
  const double in = c.nodeVoltage(in_) - c.nodeVoltage(gnd_), u = outputVoltage(c);
  bool on = false;
  double dIn = 0.0;
  return passCurrent(in, u, on, dIn) * (in - u) + quiescentCurrent(kRegulatorQuiescentA, in) * in;
}

}  // namespace sim
