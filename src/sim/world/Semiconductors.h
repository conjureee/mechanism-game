// Półprzewodniki na modelu wykładniczym.

#pragma once

#include <vector>

#include "sim/circuit/Circuit.h"
#include "sim/circuit/Nonlinear.h"
#include "sim/world/Components.h"

namespace sim {

// Półprzewodniki na modelu wykładniczym: dioda prostownicza, Zenera i LED.
// Model nie zależy od temperatury złącza: U_T liczone w 300 K.
constexpr double kDiodeThermalVoltage = 0.025852;  // U_T = k·T/q w 300 K
constexpr double kZenerTestCurrent = 0.005;        // I_ZT: przy tym prądzie wstecznym napięcie to U_Z
constexpr double kLedEmission = 2.0;               // n diody LED

// Prąd złącza bez gmin: I_s·(exp(U/(n·U_T)) − 1) − I_ZT·exp(−(U + U_Z)/U_T).
double diodeJunctionCurrent(const DiodeParams&, double junctionVolts);
// dI/dU złącza (bez gmin).
double diodeJunctionConductance(const DiodeParams&, double junctionVolts);
// Parametry LED w modelu diody: I_s tak, by przy nominalCurrent napięcie z R_s wynosiło forwardVoltage.
DiodeParams ledDiodeParams(const LedParams&);

// Dioda w obwodzie: złącze (dwójnik zastępczy) anoda -> węzeł wewnętrzny i opór R_s węzeł wewnętrzny -> katoda.
// Prąd diody to prąd R_s (gałąź zwykła), napięcie zacisków to V_anoda − V_katoda.
class DiodeDevice : public NonlinearDevice {
public:
  DiodeDevice(Circuit&, NodeId anode, NodeId cathode, const DiodeParams&);

  void stamp(Circuit&, bool firstIteration) override;
  bool converged(const Circuit&) const override;
  // U_j·I(U_j) + I²·R_s w rozwiązanym punkcie; ważne dopiero po zbieżności. Simulation z tego nie korzysta:
  // bilans energii księguje z prądu obwodu przez dwójnik zastępczy i R_s, bo tylko on spełnia KCL także
  // po wyczerpaniu limitu Newtona.
  double powerW(const Circuit&) const override;

  ElementId junction() const { return junction_; }
  ElementId series() const { return series_; }
  double terminalVoltage(const Circuit& c) const { return c.nodeVoltage(anode_) - c.nodeVoltage(cathode_); }
  double junctionVoltage(const Circuit& c) const { return c.nodeVoltage(anode_) - c.nodeVoltage(internal_); }
  const DiodeParams& params() const { return params_; }

private:
  double modelCurrent(double v) const;  // prąd złącza razem z gmin (część modelu, zob. stampJunction)

  DiodeParams params_;
  NodeId anode_, cathode_, internal_;
  ElementId junction_, series_;
  double forwardVt_;       // n·U_T
  double forwardCrit_;     // U_crit kierunku przewodzenia
  double breakdownCrit_;   // U_crit przebicia (dla U' = −U − U_Z)
  double vLin_ = 0.0;      // punkt ostatniej linearyzacji; start następnego podkroku
  Companion comp_{0.0, 0.0};  // wstawiony dwójnik zastępczy (z gmin)
};

// --- Tranzystory ---
constexpr double kBjtReverseBeta = 1.0;         // β_R: wzmocnienie przy zamienionych C i E
constexpr double kMosfetRatedGateVolts = 5.0;   // |U_GS|, przy którym kanał ma opór R_on
constexpr double kMosfetMaxTempK = 448.15;      // 175 °C struktury
constexpr double kTransistorThermalTauS = 10.0; // stała czasowa nagrzewania obudowy do otoczenia
// Dioda pasożytnicza MOSFET-u (model diody bez R_s): ok. 0,8 V przy 1 A, n = 1,5.
// Pola cieplne nieużywane, dioda grzeje węzeł cieplny tranzystora.
constexpr DiodeParams kBodyDiode{1.1e-9, 1.5, 0.0, 0.0, kMosfetMaxTempK, 1.0, 0.01};

// Prąd kanału MOSFET w układzie kanału N (U_GS, U_DS; dla kanału P podać −U_GS i −U_DS) bez gmin,
// z pochodnymi: I_D = k·U_ov²·tanh(U_DS/(R_on·U_ovR·k·U_ov)), zob. MosfetParams.
struct ChannelPoint {
  double current, gds, gm;  // I_D, ∂I/∂U_DS, ∂I/∂U_GS
};
ChannelPoint mosfetChannel(const MosfetParams&, double vgs, double vds);

// Tranzystor w obwodzie: model zastępczy z dwójników zastępczych i VCCS (CompositeDevice); bilans energii i ciepło
// złącza z circuitPowerW(), spalony tranzystor rozwiera wszystkie elementy modelu (open()).
using TransistorDevice = CompositeDevice;

// BJT (Ebers-Moll uproszczony, zob. BjtParams). Elementy, w układzie NPN (PNP: napięcia i prądy z minusem):
//   dwójnik B->E: I_F/β,  dwójnik B->C: I_R/β_R  (złącza z gmin, tłumienie kroku jak w diodzie),
//   prąd transportu C->E: I_F − I_R = g_F·U_BE − g_R·U_BC + i₀, dwa VCCS C->E (sterowane U_BE i U_BC)
//   i dwójnik C->E o g = 0 z wyrazem stałym i₀.
class BjtDevice : public TransistorDevice {
public:
  BjtDevice(Circuit&, NodeId collector, NodeId base, NodeId emitter, const BjtParams&);

  void stamp(Circuit&, bool firstIteration) override;
  bool converged(const Circuit&) const override;
  // Moc z modelu w rozwiązanym punkcie; ważna po zbieżności. Simulation księguje circuitPowerW().
  double powerW(const Circuit&) const override;

  // Prąd wpływający do kolektora, z prądów obwodu (PNP: ujemny w obszarze aktywnym).
  double collectorCurrent(const Circuit&) const;
  double collectorEmitterVoltage(const Circuit& c) const { return c.nodeVoltage(collector_) - c.nodeVoltage(emitter_); }
  const BjtParams& params() const { return params_; }

private:
  BjtParams params_;
  NodeId collector_, base_, emitter_;
  double sign_;  // +1 NPN, −1 PNP
  double vcrit_;
  ElementId be_, bc_, transport_, gainF_, gainR_;
  double vbeLin_ = 0.0, vbcLin_ = 0.0;  // punkt linearyzacji w układzie NPN
  double iF_ = 0.0, gF_ = 0.0, iR_ = 0.0, gR_ = 0.0;
};

// MOSFET (zob. MosfetParams). Elementy, w układzie kanału N (P: z minusem):
//   dwójnik D->S: g_ds z gmin i wyraz stały,  VCCS D->S sterowany U_GS z transkonduktancją g_m,
// dwójnik G->S: upływ bramki kControlGmin (pływająca bramka ⇒ U_GS -> 0, tranzystor zamknięty),
// dioda pasożytnicza: kanał N anoda S, katoda D; kanał P anoda D, katoda S, dwójnik złącza
//   z modelem diody (kBodyDiode), tłumienie kroku jak w DiodeDevice.
// Wszystkie są elementami modelu tranzystora, więc wchodzą do circuitPowerW() (transistorJ)
// i grzeją ten sam węzeł cieplny.
class MosfetDevice : public TransistorDevice {
public:
  MosfetDevice(Circuit&, NodeId drain, NodeId gate, NodeId source, const MosfetParams&);

  void stamp(Circuit&, bool firstIteration) override;
  bool converged(const Circuit&) const override;
  double powerW(const Circuit&) const override;  // jak w BjtDevice: model, nie do bilansu

  double drainCurrent(const Circuit&) const;  // wpływający do drenu, z prądów obwodu
  double drainSourceVoltage(const Circuit& c) const { return c.nodeVoltage(drain_) - c.nodeVoltage(source_); }
  const MosfetParams& params() const { return params_; }

private:
  MosfetParams params_;
  NodeId drain_, gate_, source_;
  double sign_;  // +1 kanał N, −1 kanał P
  ElementId channel_, gain_, gateLeak_, body_;
  NodeId bodyAnode_, bodyCathode_;
  double bodyVt_, bodyCrit_;
  double vgsLin_ = 0.0, vdsLin_ = 0.0;
  ChannelPoint lin_{0.0, 0.0, 0.0};
  double bodyLin_ = 0.0;          // napięcie złącza diody w punkcie linearyzacji
  Companion bodyComp_{0.0, 0.0};  // model zastępczy diody bez gmin
};

}  // namespace sim
