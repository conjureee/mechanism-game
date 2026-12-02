// NonlinearDevice / CompositeDevice: elementy nieliniowe dla Newtona.

#pragma once

#include <cmath>
#include <vector>

#include "sim/circuit/Circuit.h"

namespace sim {

// Element nieliniowy rozwiązywany pętlą Newtona (Circuit::solveNonlinear).
// W każdej iteracji zastępuje się go modelem liniowym (Companion) wyznaczonym
// w bieżącym punkcie pracy; element sam pamięta punkt, w którym linearyzował.
class NonlinearDevice {
public:
  virtual ~NonlinearDevice() = default;
  // Ustawia elementy zastępcze z bieżących napięć węzłów (po tłumieniu kroku).
  // firstIteration: początek podkroku, punkt startowy wybiera element.
  virtual void stamp(Circuit&, bool firstIteration) = 0;
  // Czy rozwiązanie zgadza się z punktem linearyzacji:
  // |ΔU| < 1e-6 V i |ΔI| < 1e-9 A + 1e-6·|I|.
  virtual bool converged(const Circuit&) const = 0;
  // Moc pobierana w rozwiązanym punkcie pracy (do bilansu energii).
  virtual double powerW(const Circuit&) const = 0;
};

// Przewodność gmin równolegle do każdego złącza (jak GMIN w SPICE). Przewodność
// złącza w zaporze maleje wykładniczo praktycznie do zera; gmin daje jej dolną
// granicę, więc węzeł między dwoma zatkanymi złączami nie wisi wyłącznie na gmin
// węzła do masy, a macierz Newtona nie traci rzędu.
// Gmin jest częścią modelu elementu: jego prąd to I(U) + kJunctionGmin·U
// i tak samo liczą go converged() i powerW() (bilans energii).
constexpr double kJunctionGmin = 1e-12;

// Zasada każdy element ze źródłem sterowanym (VCCS, VCVS) wiąże swoje węzły sterujące przewodnością
// kControlGmin. Węzeł używany tylko do sterowania nie wymienia prądu z niczym, więc trafia do osobnej wyspy
// obwodu i dostaje dowolny potencjał odniesienia, stan elementu zależałby wtedy od numeracji węzłów, nie od
// fizyki. kControlGmin jest 1000 razy większe od gmin węzła do masy (Circuit::kNodeGmin), więc pływające
// wejście ustala się praktycznie na napięciu swojego węzła odniesienia (np. U_GS ≈ 0), a nie w połowie drogi
// do potencjału 0. Prąd przez tę przewodność jest częścią modelu (bilans energii).
// MOSFET: upływ bramka-źródło 1 nS (1 GΩ). BJT nie potrzebuje osobnego: pary sterujące (B, E) i (B, C)
// są już połączone dwójnikami złączy B-E i B-C (z gmin). Wzmacniacz (Analog.h) dodaje go od każdego wejścia do V−.
constexpr double kControlGmin = 1e-9;

// Element nieliniowy złożony z dwójników zastępczych (Companion) i źródeł sterowanych (VCCS): tranzystory,
// wzmacniacz, stabilizator. Bilans energii liczy się z prądów obwodu przez te elementy, nie z powerW():
//   P = Σ_e (V_a − V_b)·I_ab po elementach modelu = Σ_zacisków V_t·I_t (prądy wpływające do elementu),
// bo każdy element zabiera prąd z jednego zacisku i oddaje do drugiego. Z tej samej mocy grzeje się obudowa.
class CompositeDevice : public NonlinearDevice {
public:
  double circuitPowerW(const Circuit& c) const {
    double w = 0.0;
    for (const ElementId e : companions_) w += c.voltageAcross(e) * c.current(e);
    for (const ElementId e : sources_) w += c.voltageAcross(e) * c.current(e);
    return w;
  }
  // Spalony element: wszystkie elementy modelu rozwarte (zostaje gmin węzłów), Newton go pomija.
  void open(Circuit& c) {
    open_ = true;
    for (const ElementId e : companions_) c.setCompanion(e, {0.0, 0.0});
    for (const ElementId e : sources_) c.setVccs(e, 0.0);
  }
  bool isOpen() const { return open_; }
  ElementId modelElement() const { return companions_.front(); }  // dowolny element modelu (Component::element)

protected:
  ElementId addCompanion(Circuit& c, NodeId a, NodeId b) {
    companions_.push_back(c.addCompanion(a, b));
    return companions_.back();
  }
  ElementId addVccs(Circuit& c, NodeId outA, NodeId outB, NodeId ctrlA, NodeId ctrlB) {
    sources_.push_back(c.addVccs(outA, outB, ctrlA, ctrlB, 0.0));
    return sources_.back();
  }

private:
  std::vector<ElementId> companions_, sources_;
  bool open_ = false;
};

inline double junctionGminCurrent(double v) { return kJunctionGmin * v; }

// Ustawia dwójnik zastępczy złącza z dodanym gmin; wołane z NonlinearDevice::stamp().
inline void stampJunction(Circuit& c, ElementId junction, Companion model) {
  c.setCompanion(junction, {model.g + kJunctionGmin, model.i});
}

// WZÓR: napięcie krytyczne złącza p-n (jak w SPICE): U_kr = n*U_T * ln(n*U_T / (√2 * I_s))
// Napięcie krytyczne złącza (SPICE: vcrit), powyżej niego krok Newtona jest tłumiony.
// thermalVoltage to n·U_T (z uwzględnieniem współczynnika emisji).
inline double junctionCriticalVoltage(double saturationCurrent, double thermalVoltage) {
  return thermalVoltage * std::log(thermalVoltage / (std::sqrt(2.0) * saturationCurrent));
}

// Tłumienie kroku napięcia złącza (SPICE pnjlim, wariant z 2·U_T):
//   jeśli U_new > U_crit i U_new − U_0 > 2·U_T, to U = U_0 + 2·U_T·ln(1 + (U_new − U_0)/(2·U_T)),
//   gdzie U_0 = max(U_old, 0), złącze wychodzące z zaporowego rusza od zera, nie od −10 V.
// Kroki w dół nie są tłumione (wykładnik maleje, nic nie wybucha).
// Wynik niebędący liczbą skończoną zastępuje U_old.
inline double limitJunctionStep(double vNew, double vOld, double thermalVoltage, double vCrit) {
  if (!std::isfinite(vNew)) return vOld;
  const double twoVt = 2.0 * thermalVoltage;
  const double base = vOld > 0.0 ? vOld : 0.0;
  if (vNew > vCrit && vNew - base > twoVt) return base + twoVt * std::log(1.0 + (vNew - base) / twoVt);
  return vNew;
}

}  // namespace sim
