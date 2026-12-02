// Układy analogowe.

#pragma once

#include "sim/circuit/Circuit.h"
#include "sim/circuit/Nonlinear.h"
#include "sim/world/Components.h"

namespace sim {

// Układy analogowe: wzmacniacz operacyjny, komparator z histerezą, stabilizator 7805.
// Modele są kawałkami liniowe (obcięcie do szyn, wyłączenie bez zasilania), więc Newton zbiega w kilku iteracjach;
// gładki jest tylko prąd spoczynkowy.
constexpr int kOpAmpLatchFlips = 3;  // skoki na przeciwną szynę w jednym rozwiązaniu, po których wyjście zostaje na szynie
constexpr double kOpAmpHeadroomV = 1.5;      // wyjście dochodzi do U_zas − 1,5 V przy każdej szynie
constexpr double kOpAmpEnableRampV = 0.5;    // stopień wyjściowy włącza się liniowo między U_zas = 3 V a 3,5 V
constexpr double kQuiescentKneeV = 1.0;      // I_q·tanh(U/1 V): bez zasilania prąd spoczynkowy znika
constexpr double kOpAmpMaxPowerW = 0.8;      // DIP-8: przy tej mocy ciągłej struktura dochodzi do kOpAmpMaxTempK
constexpr double kOpAmpMaxTempK = 423.15;    // 150 °C, powyżej układ się pali
constexpr double kRegulatorDropoutV = 2.0;   // 7805: U_wy ≤ U_we − 2 V
constexpr double kRegulatorOutOhms = 0.03;   // stabilizacja obciążenia: 15 mV przy 0,5 A
constexpr double kRegulatorQuiescentA = 5e-3;  // prąd spoczynkowy z IN do GND
constexpr double kRegulatorMaxPowerW = 2.0;    // TO-220 bez radiatora (ok. 63 K/W)
constexpr double kRegulatorShutdownK = 423.15; // zabezpieczenie termiczne: wyłącza wyjście przy 150 °C,
constexpr double kRegulatorRestartK = 403.15;  //   włącza je z powrotem poniżej 130 °C

// Wzmacniacz operacyjny albo komparator (zob. OpAmpParams). Elementy modelu (zmienne: U_d = U₊ − U₋,
// U_zas = V+ − V−, u = V_wy − V−; prąd wyjścia I = e(U_zas)·(U_cel − u)/R_wy):
//   gałąź V+ -> wy: max(I, 0), dwójnik zastępczy i dwa VCCS (sterowane U_d i U_zas),
//   gałąź wy -> V−: max(−I, 0), tak samo,
//   dwójnik V+ -> V−: prąd spoczynkowy I_q·tanh(U_zas/1 V),
// dwójniki + -> V− i − -> V−: upływ wejść kControlGmin (pływające wejście ma określony potencjał).
// Bilans energii i ciepło z circuitPowerW(); ciepło jest nieujemne, bo U_cel leży między szynami.
// Szybkość narastania: U_cel zmienia się w podkroku najwyżej o slewVPerS·h względem końca poprzedniego podkroku.
// Dla LM358 (0,5 V/µs, h = 1/960 s) to 520 V, więc przy zasilaniach gry ograniczenie nigdy nie działa.
class OpAmpDevice : public CompositeDevice {
public:
  OpAmpDevice(Circuit&, NodeId inP, NodeId inN, NodeId out, NodeId vPlus, NodeId vMinus, const OpAmpParams&,
              double substepS);

  void stamp(Circuit&, bool firstIteration) override;
  bool converged(const Circuit&) const override;
  double powerW(const Circuit&) const override;  // model w rozwiązanym punkcie; bilans księguje circuitPowerW()
  // Koniec podkroku (po rozwiązaniu obwodu): stan komparatora i punkt odniesienia szybkości narastania.
  void endSubstep(const Circuit&);

  double outputCurrent(const Circuit&) const;  // wypływający z wyjścia
  double outputVoltage(const Circuit& c) const { return c.nodeVoltage(out_) - c.nodeVoltage(vMinus_); }

private:
  struct Drive {
    double current, dVd, dS, dU;  // I i pochodne po U_d, U_zas (przy stałym u) i u
  };
  enum Region { Low = -1, Linear = 0, High = 1 };
  double vd(const Circuit& c) const { return c.nodeVoltage(inP_) - c.nodeVoltage(inN_); }
  double supply(const Circuit& c) const { return c.nodeVoltage(vPlus_) - c.nodeVoltage(vMinus_); }
  Region regionOf(double vd, double s) const;
  Region effectiveRegion(double vd, double s) const { return latched_ ? latchedRegion_ : regionOf(vd, s); }
  Drive drive(double vd, double s, double u, Region) const;

  OpAmpParams params_;
  NodeId inP_, inN_, out_, vPlus_, vMinus_;
  double maxStepV_;  // slewVPerS·h
  ElementId up_, upVd_, upS_, down_, downVd_, downS_, rails_, leakP_, leakN_;
  // punkt linearyzacji
  double vdLin_ = 0.0, sLin_ = 0.0, uLin_ = 0.0;
  Region region_ = Linear;
  Drive lin_{0.0, 0.0, 0.0, 0.0};
  double qLin_ = 0.0, qSlope_ = 0.0;
  // zatrzask wyjścia przy dodatnim sprzężeniu; liczą się tylko propozycje przeciwnej szyny, więc
  // wzmacniacz z ujemnym sprzężeniem (zbiega w obszarze liniowym) się nie zatrzaskuje.
  int regionFlips_ = 0;
  bool latched_ = false;
  Region latchedRegion_ = Linear;
  // stan między podkrokami
  bool high_ = false;
  bool hasPrevious_ = false;
  double previousTarget_ = 0.0;
};

// Stabilizator 7805: U_cel = min(volts, U_we − 2 V) względem GND za oporem kRegulatorOutOhms; prąd tylko
// z IN do OUT (nie wciąga prądu z wyjścia). Elementy: dwójnik IN -> OUT z VCCS sterowanym U_we (tranzystor
// przepustowy) i dwójnik IN -> GND z prądem spoczynkowym. Ciepło = (U_we − U_wy)·I + U_we·I_q.
class RegulatorDevice : public CompositeDevice {
public:
  RegulatorDevice(Circuit&, NodeId in, NodeId gnd, NodeId out, double volts);

  void stamp(Circuit&, bool firstIteration) override;
  bool converged(const Circuit&) const override;
  double powerW(const Circuit&) const override;

  double outputCurrent(const Circuit& c) const { return c.current(pass_) + c.current(passGain_); }
  double outputVoltage(const Circuit& c) const { return c.nodeVoltage(out_) - c.nodeVoltage(gnd_); }
  // Zabezpieczenie termiczne: wyłączony stabilizator nie przewodzi z IN do OUT.
  void setShutdown(bool on) { shutdown_ = on; }
  bool isShutdown() const { return shutdown_; }

private:
  double passCurrent(double in, double u, bool& on, double& dIn) const;

  NodeId in_, gnd_, out_;
  double volts_;
  ElementId pass_, passGain_, rest_;
  bool shutdown_ = false;
  double inLin_ = 0.0, uLin_ = 0.0;
  double iLin_ = 0.0, dInLin_ = 0.0, dULin_ = 0.0;
  double qLin_ = 0.0, qSlope_ = 0.0;
};

}  // namespace sim
