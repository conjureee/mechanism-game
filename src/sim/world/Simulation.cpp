// Sprzężenie obwodu, mechaniki i ciepła w jednym kroku.

#include "sim/world/Simulation.h"

#include <algorithm>
#include <cmath>

#include "core/Units.h"

namespace sim {

namespace {
constexpr double kClosedOhms = 0.01;      // styk zamknięty
constexpr double kOpenOhms = 1e9;         // styk otwarty, przepalony przewód, spalone uzwojenie
constexpr double kFrictionOmegaScale = 0.5;  // rad/s, wygładzenie tarcia wokół ω = 0
constexpr double kWireHeatTransfer = 10.0;   // W/(m²·K), konwekcja swobodna
constexpr double kInsulationThickness = 0.0016;  // m, dodawane do średnicy żyły
constexpr double kRoomK = 293.15;           // temperatura odniesienia oporu włókna
constexpr double kLedHeatFraction = 0.8;    // reszta U_j·I wychodzi jako światło
constexpr double kLedGlowFraction = 0.01;   // LED świeci, gdy I > 1 % prądu znamionowego (przewodzi)
constexpr double kCapacitorOverV = 1.25;    // ×U_max, kondensator puchnie i otwiera się
constexpr double kSubstepDt = kStepDt / kCircuitSubsteps;

double frictionTorque(const MotorParams& m, double omega) {
  // WZÓR: tarcie Coulomba w silniku wygładzone funkcją tanh: M_t = M_0 * tanh(ω / ω_0)
  return m.frictionTorque * std::tanh(omega / kFrictionOmegaScale);
}
// dτ_f/dω, wchodzi do półniejawnego tłumienia razem z częścią elektryczną
double frictionSlope(const MotorParams& m, double omega) {
  const double t = std::tanh(omega / kFrictionOmegaScale);
  return m.frictionTorque / kFrictionOmegaScale * (1.0 - t * t);
}
}  // namespace

Simulation::Simulation() = default;

ComponentRef Simulation::add(Component c) {
  c.thermal.temperatureK = ambientK_;
  components_.push_back(c);
  return {static_cast<int>(components_.size() - 1)};
}

void Simulation::setOhms(Component& c, double ohms) {
  c.activeOhms = std::max(ohms, 1e-6);
  circuit_.setResistance(c.element, c.activeOhms);
}

ComponentRef Simulation::addBattery(NodeId plus, NodeId minus, const BatteryParams& p) {
  Component c{Kind::Battery, circuit_.addSource(plus, minus, p.emf, p.internalOhms)};
  c.ohms = c.activeOhms = p.internalOhms;
  c.battery = p;
  c.emf = p.emf;
  return add(c);
}

ComponentRef Simulation::addWire(NodeId a, NodeId b, const WireParams& p) {
  const Material& m = material(p.material);
  // WZÓR: drugie prawo Ohma (opór przewodu): R = ρ * l / S
  const double ohms = m.resistivity * p.lengthM / p.crossSectionM2;
  Component c{Kind::Wire, circuit_.addResistor(a, b, ohms)};
  c.ohms = c.activeOhms = ohms;
  const double outerDiameter = 2.0 * std::sqrt(p.crossSectionM2 / kPi) + kInsulationThickness;
  // WZÓR: pojemność cieplna przewodu: C = m * c_w = d * S * l * c_w
  c.thermal.heatCapacity = m.density * p.crossSectionM2 * p.lengthM * m.specificHeat;
  // WZÓR: prawo stygnięcia Newtona, przewodność cieplna do otoczenia: G = α * A (A = pole boku walca)
  c.thermal.conductanceToAmbient = kWireHeatTransfer * kPi * outerDiameter * p.lengthM;
  c.burnTempK = p.burnTempK;
  return add(c);
}

ComponentRef Simulation::addSwitch(NodeId a, NodeId b, bool closed) {
  const double ohms = closed ? kClosedOhms : kOpenOhms;
  Component c{Kind::Switch, circuit_.addResistor(a, b, ohms)};
  c.ohms = kClosedOhms;
  c.activeOhms = ohms;
  c.closed = closed;
  return add(c);
}

ComponentRef Simulation::addLimitSwitch(NodeId a, NodeId b, const LimitSwitchParams& p) {
  const bool closed = !p.normallyOpen;  // czujnik pusty do pierwszego kroku
  const double ohms = closed ? kClosedOhms : kOpenOhms;
  Component c{Kind::LimitSwitch, circuit_.addResistor(a, b, ohms)};
  c.ohms = kClosedOhms;
  c.activeOhms = ohms;
  c.closed = closed;
  c.limit = p;
  return add(c);
}

ComponentRef Simulation::addMotor(NodeId plus, NodeId minus, AxleRef axle, const MotorParams& p) {
  const double ohms = p.nominalVoltage / p.stallCurrent;
  Component c{Kind::Motor, circuit_.addSource(plus, minus, 0.0, ohms)};
  c.ohms = c.activeOhms = ohms;
  c.motor = p;
  c.axle = axle;
  // WZÓR: stała silnika prądu stałego: k_e = U_n / ω_0 (SEM wsteczna E = k_e * ω)
  c.ke = p.nominalVoltage / rpmToRadPerSec(p.noLoadRpm);
  c.thermal.heatCapacity = p.heatCapacity;
  c.thermal.conductanceToAmbient = p.coolingWPerK;
  return add(c);
}

ComponentRef Simulation::addResistor(NodeId a, NodeId b, const ResistorParams& p) {
  Component c{Kind::Resistor, circuit_.addResistor(a, b, p.ohms)};
  c.ohms = c.activeOhms = std::max(p.ohms, 1e-6);
  c.thermal.heatCapacity = p.heatCapacity;
  c.thermal.conductanceToAmbient = p.coolingWPerK;
  c.maxTempK = p.maxTempK;
  return add(c);
}

ComponentRef Simulation::addLamp(NodeId a, NodeId b, const LampParams& p) {
  // WZÓR: opór z mocy znamionowej: R = U² / P
  // WZÓR: opór włókna wolframowego od temperatury: R(T) = R_20 * (T / T_20)^1,2
  // na gorąco R = U²/P; zimne włókno: R(T) = R₂₀·(T/T₂₀)^1,2 ⇒ R₂₀ = R_gor / (T_w/T₂₀)^1,2
  const double hotOhms = p.nominalVoltage * p.nominalVoltage / p.nominalPowerW;
  const double coldOhms = hotOhms / std::pow(p.filamentK / kRoomK, 1.2);
  Component c{Kind::Lamp, circuit_.addResistor(a, b, coldOhms)};
  c.ohms = c.activeOhms = coldOhms;
  c.lamp = p;
  c.coldOhms = coldOhms;
  // WZÓR: prawo Stefana-Boltzmanna (moc promieniowania): P = k * (T⁴ - T_ot⁴)
  c.radiation = p.nominalPowerW / (std::pow(p.filamentK, 4) - std::pow(ambientK_, 4));
  // stała czasowa włókna ~0,1 s przy temperaturze pracy: C = τ·dP/dT = τ·4kT³
  c.thermal.heatCapacity = 0.1 * 4.0 * c.radiation * std::pow(p.filamentK, 3);
  c.thermal.conductanceToAmbient = 0.0;
  return add(c);
}

ComponentRef Simulation::addSemiconductor(Kind kind, NodeId anode, NodeId cathode, const DiodeParams& p) {
  diodes_.emplace_back(circuit_, anode, cathode, p);
  Component c{kind, diodes_.back().series()};
  c.ohms = c.activeOhms = std::max(p.seriesOhms, 1e-6);
  c.diode = static_cast<int>(diodes_.size() - 1);
  c.thermal.heatCapacity = p.heatCapacity;
  c.thermal.conductanceToAmbient = p.coolingWPerK;
  c.maxTempK = p.maxTempK;
  return add(c);
}

ComponentRef Simulation::addLed(NodeId anode, NodeId cathode, const LedParams& p) {
  const ComponentRef ref = addSemiconductor(Kind::Led, anode, cathode, ledDiodeParams(p));
  components_[ref.index].led = p;
  components_[ref.index].heatFraction = kLedHeatFraction;
  return ref;
}

ComponentRef Simulation::addDiode(NodeId anode, NodeId cathode, const DiodeParams& p) {
  return addSemiconductor(Kind::Diode, anode, cathode, p);
}

namespace {
// Węzeł cieplny tranzystora: przy maxPowerW ciągłej mocy złącze dochodzi do maxTempK w otoczeniu symulacji.
ThermalNode transistorThermal(double maxPowerW, double maxTempK, double ambientK) {
  const double conductance = maxPowerW / std::max(maxTempK - ambientK, 1.0);
  return {conductance * kTransistorThermalTauS, conductance, ambientK};
}
}  // namespace

ComponentRef Simulation::addBjt(NodeId collector, NodeId base, NodeId emitter, const BjtParams& p) {
  bjts_.emplace_back(circuit_, collector, base, emitter, p);
  Component c{Kind::Bjt, bjts_.back().modelElement()};
  c.transistor = static_cast<int>(bjts_.size() - 1);
  c.thermal = transistorThermal(p.maxPowerW, p.maxTempK, ambientK_);
  c.maxTempK = p.maxTempK;
  return add(c);
}

ComponentRef Simulation::addMosfet(NodeId drain, NodeId gate, NodeId source, const MosfetParams& p) {
  mosfets_.emplace_back(circuit_, drain, gate, source, p);
  Component c{Kind::Mosfet, mosfets_.back().modelElement()};
  c.transistor = static_cast<int>(mosfets_.size() - 1);
  c.thermal = transistorThermal(p.maxPowerW, kMosfetMaxTempK, ambientK_);
  c.maxTempK = kMosfetMaxTempK;
  return add(c);
}

TransistorDevice& Simulation::transistorOf(const Component& c) {
  const size_t i = static_cast<size_t>(c.transistor);
  return c.kind == Kind::Bjt ? static_cast<TransistorDevice&>(bjts_[i]) : mosfets_[i];
}

const TransistorDevice& Simulation::transistorOf(const Component& c) const {
  const size_t i = static_cast<size_t>(c.transistor);
  return c.kind == Kind::Bjt ? static_cast<const TransistorDevice&>(bjts_[i]) : mosfets_[i];
}

double Simulation::transistorCurrent(const Component& c) const {
  const size_t i = static_cast<size_t>(c.transistor);
  return c.kind == Kind::Bjt ? bjts_[i].collectorCurrent(circuit_) : mosfets_[i].drainCurrent(circuit_);
}

ComponentRef Simulation::addOpAmp(NodeId inP, NodeId inN, NodeId out, NodeId vPlus, NodeId vMinus,
                                  const OpAmpParams& p) {
  opAmps_.emplace_back(circuit_, inP, inN, out, vPlus, vMinus, p, kSubstepDt);
  Component c{Kind::OpAmp, opAmps_.back().modelElement()};
  c.analog = static_cast<int>(opAmps_.size() - 1);
  c.thermal = transistorThermal(kOpAmpMaxPowerW, kOpAmpMaxTempK, ambientK_);
  c.maxTempK = kOpAmpMaxTempK;
  return add(c);
}

ComponentRef Simulation::addRegulator(NodeId in, NodeId gnd, NodeId out, double volts) {
  regulators_.emplace_back(circuit_, in, gnd, out, volts);
  Component c{Kind::Regulator, regulators_.back().modelElement()};
  c.analog = static_cast<int>(regulators_.size() - 1);
  c.thermal = transistorThermal(kRegulatorMaxPowerW, kRegulatorShutdownK, ambientK_);
  return add(c);
}

CompositeDevice& Simulation::analogOf(const Component& c) {
  const size_t i = static_cast<size_t>(c.analog);
  return c.kind == Kind::OpAmp ? static_cast<CompositeDevice&>(opAmps_[i]) : regulators_[i];
}

const CompositeDevice& Simulation::analogOf(const Component& c) const {
  const size_t i = static_cast<size_t>(c.analog);
  return c.kind == Kind::OpAmp ? static_cast<const CompositeDevice&>(opAmps_[i]) : regulators_[i];
}

double Simulation::analogCurrent(const Component& c) const {
  const size_t i = static_cast<size_t>(c.analog);
  return c.kind == Kind::OpAmp ? opAmps_[i].outputCurrent(circuit_) : regulators_[i].outputCurrent(circuit_);
}

ComponentRef Simulation::addCapacitor(NodeId plus, NodeId minus, const CapacitorParams& p) {
  // WZÓR: równanie kondensatora I = C * dU/dt (niejawna metoda Eulera)
  // Euler wstecz w podkroku h: I = C·(U_n − U_{n−1})/h ⇒ źródło U_{n−1} w szeregu z h/C (+ ESR)
  const double ohms = kSubstepDt / p.farads + p.esrOhms;
  Component c{Kind::Capacitor, circuit_.addSource(plus, minus, 0.0, ohms)};
  c.ohms = c.activeOhms = ohms;
  c.cap = p;
  const ComponentRef ref = add(c);
  // Odwrotna polaryzacja: warstwa tlenku elektrolitu przewodzi jak dioda (od „−” do „+”). Do ok. 1 V upływ jest
  // znikomy, wyżej rośnie wykładniczo; moc upływu grzeje kondensator (węzeł cieplny tej „diody”), a powyżej
  // 105 °C elektrolit się gotuje i kondensator otwiera. Krótkie odwrócenie o kilka woltów z małym prądem przeżyje,
  // odwrócony na pełnym napięciu źródła, pali się w ułamku sekundy.
  const ComponentRef leak = addDiode(minus, plus, kElectrolyticReverse);
  components_[ref.index].capLeak = leak.index;
  return ref;
}

ComponentRef Simulation::addRelay(NodeId coilA, NodeId coilB, NodeId com, NodeId no, NodeId nc, const RelayParams& p) {
  Component coil{Kind::RelayCoil, circuit_.addResistor(coilA, coilB, p.coilOhms)};
  coil.ohms = coil.activeOhms = p.coilOhms;
  coil.relay = p;
  coil.closed = false;
  const ComponentRef coilRef = add(coil);
  for (const bool isNo : {true, false}) {
    Component contact{Kind::RelayContact, circuit_.addResistor(com, isNo ? no : nc, isNo ? kOpenOhms : kClosedOhms)};
    contact.ohms = kClosedOhms;
    contact.activeOhms = isNo ? kOpenOhms : kClosedOhms;
    contact.coilIndex = coilRef.index;
    contact.normallyOpen = isNo;
    contact.ratedA = p.contactRatedA;
    contact.closed = !isNo;
    add(contact);
  }
  return coilRef;
}

ComponentRef Simulation::addInductor(NodeId a, NodeId b, double henry, double ohms) {
  const int coil = magnetics_.addInductor(circuit_, a, b, henry, ohms);
  Component c{Kind::Inductor, magnetics_.branch(coil)};
  c.ohms = c.activeOhms = magnetics_.windingOhms(coil);
  c.coil = coil;
  return add(c);
}

int Simulation::addCoupling(ComponentRef l1, ComponentRef l2, double mutualHenry) {
  return magnetics_.addCoupling(circuit_, components_[l1.index].coil, components_[l2.index].coil, mutualHenry);
}

void Simulation::setCoupling(int coupling, double mutualHenry) { magnetics_.setCoupling(coupling, mutualHenry); }

ComponentRef Simulation::addFuse(NodeId a, NodeId b, double ratedA) {
  const double ohms = kFuseOhmsAmp / std::max(ratedA, 1e-3);
  Component c{Kind::Fuse, circuit_.addResistor(a, b, ohms)};
  c.ohms = c.activeOhms = ohms;
  c.ratedA = ratedA;
  return add(c);
}

ComponentRef Simulation::addPushButton(NodeId a, NodeId b, double ratedA) {
  Component c{Kind::PushButton, circuit_.addResistor(a, b, kOpenOhms)};
  c.ohms = kClosedOhms;
  c.activeOhms = kOpenOhms;
  c.closed = false;
  c.ratedA = ratedA;
  return add(c);
}

void Simulation::pressButton(ComponentRef ref, bool pressed) {
  Component& c = components_[ref.index];
  if (c.kind != Kind::PushButton) return;
  c.pressed = pressed;
}

void Simulation::scheduleButtonPress(ComponentRef ref, double tOnS, double tOffS) {
  Component& c = components_[ref.index];
  if (c.kind == Kind::PushButton) c.presses.emplace_back(tOnS, tOffS);
}

void Simulation::scheduleSourceOff(ComponentRef ref, double tOffS) {
  Component& c = components_[ref.index];
  if (c.kind == Kind::AcSource) c.acOffAtS = std::min(c.acOffAtS, tOffS);
}

ComponentRef Simulation::addBridgeRectifier(NodeId acA, NodeId acB, NodeId plus, NodeId minus, const DiodeParams& d) {
  const int first = static_cast<int>(components_.size());
  addDiode(acA, plus, d);
  addDiode(acB, plus, d);
  addDiode(minus, acA, d);
  addDiode(minus, acB, d);
  // element odczytu napięcia wyjścia: upływ obudowy plus-minus (opór otwartego styku), liczony do jouleJ
  Component c{Kind::Bridge, circuit_.addResistor(plus, minus, kOpenOhms)};
  c.ohms = c.activeOhms = kOpenOhms;
  c.bridgeFirst = first;
  return add(c);
}

ComponentRef Simulation::addAcSource(NodeId a, NodeId b, double amplitudeV, double hz, double ohms) {
  Component c{Kind::AcSource, circuit_.addSource(a, b, 0.0, ohms)};
  c.ohms = c.activeOhms = std::max(ohms, 1e-6);
  c.acAmplitude = amplitudeV;
  c.acHz = hz;
  return add(c);
}

ComponentRef Simulation::addAcSupply(NodeId a, NodeId b, const AcSupplyParams& p) {
  // WZÓR: amplituda napięcia sinusoidalnego: U_m = U_sk * √2
  const ComponentRef ref = addAcSource(a, b, p.rmsV * std::sqrt(2.0), p.hz, p.windingOhms);
  Component& c = components_[static_cast<size_t>(ref.index)];
  c.thermalSupply = true;
  c.burnTempK = p.burnTempK;
  c.thermal = {p.heatCapacity, p.coolingWPerK, ambientK_};
  return ref;
}

ComponentRef Simulation::addDcSupply(NodeId plus, NodeId minus, const DcSupplyParams& p) {
  supplies_.emplace_back(circuit_, plus, minus, p.volts, p.internalOhms, p.limitA);
  Component c{Kind::DcSupply, supplies_.back().element()};
  c.ohms = c.activeOhms = 0.0;  // jouleJ 0: moc oddana na zaciskach idzie wprost do sourceJ (prąd I_ab z obwodu)
  c.supply = p;
  c.emf = p.volts;
  c.supplyIndex = static_cast<int>(supplies_.size() - 1);
  return add(c);
}

ComponentRef Simulation::addWeldContact(NodeId a, NodeId b, const WeldParams& p) {
  Component c{Kind::WeldContact, circuit_.addResistor(a, b, kOpenOhms)};
  c.ohms = p.contactOhms;
  c.activeOhms = kOpenOhms;
  c.closed = false;
  c.weld = p;
  c.thermal = {p.heatCapacity, p.coolingWPerK, ambientK_};
  return add(c);
}

void Simulation::scheduleWeldApproach(ComponentRef ref, double gapM, double speedMps) {
  Component& c = components_[ref.index];
  if (c.kind != Kind::WeldContact) return;
  c.weldGap0 = c.weldGap = std::max(0.0, gapM);
  c.weldSpeed = std::max(0.0, speedMps);
}

void Simulation::attachSwitchSensor(ComponentRef ref, BodyRef body) {
  Component& c = components_[ref.index];
  if (c.kind != Kind::LimitSwitch) return;
  c.mount = body;
  c.mountAngle = physics_.bodyAngle(body);
  c.localPoint = (c.limit.center - physics_.bodyPosition(body)).rotated(-c.mountAngle);
}

void Simulation::solveSubstep() {
  std::vector<NonlinearDevice*>& devices = substepDevices_;
  devices.clear();
  devices.reserve(diodes_.size() + supplies_.size() + bjts_.size() + mosfets_.size() + opAmps_.size() + regulators_.size());
  for (DiodeDevice& d : diodes_) devices.push_back(&d);
  for (CurrentLimitedSource& s : supplies_) devices.push_back(&s);
  for (BjtDevice& t : bjts_) {
    if (!t.isOpen()) devices.push_back(&t);  // spalony tranzystor jest rozwarty na stałe
  }
  for (MosfetDevice& t : mosfets_) {
    if (!t.isOpen()) devices.push_back(&t);
  }
  for (OpAmpDevice& a : opAmps_) {
    if (!a.isOpen()) devices.push_back(&a);
  }
  for (RegulatorDevice& r : regulators_) devices.push_back(&r);
  if (devices.empty()) {
    circuit_.solve();
    return;
  }
  // po wyczerpaniu limitu zostaje ostatnie skończone rozwiązanie
  circuit_.solveNonlinear(devices, kNewtonIterationLimit);
}

void Simulation::updateSwitches() {
  for (Component& c : components_) {
    if (c.kind == Kind::AcSource) {  // zanik sieci, zaciski rozwarte od acOffAtS (stan na początku kroku)
      setOhms(c, c.broken || time_ >= c.acOffAtS - 1e-9 ? kOpenOhms : c.ohms);
      continue;
    }
    if (c.kind == Kind::DcSupply) continue;  // zabezpieczenie rozwiera zaciski w applyHeatAndDamage
    if (c.kind == Kind::PushButton) {
      bool scheduled = false;
      for (const auto& [on, off] : c.presses) scheduled = scheduled || (time_ >= on - 1e-9 && time_ < off - 1e-9);
      c.closed = !c.broken && (c.pressed || scheduled);  // wypalone styki już nie zwierają
      setOhms(c, c.closed ? kClosedOhms : kOpenOhms);
      continue;
    }
    if (c.kind == Kind::WeldContact) {
      // ruchomy kawałek dojeżdża do stałego i na nim się zatrzymuje; stan na początku kroku
      c.weldGap = c.welded ? 0.0 : std::max(0.0, c.weldGap0 - c.weldSpeed * time_);
      c.closed = c.welded || c.weldGap <= 1e-12;
      setOhms(c, c.welded ? c.weld.weldedOhms : c.closed ? c.weld.contactOhms : kOpenOhms);
      continue;
    }
    if (c.kind != Kind::LimitSwitch && c.kind != Kind::RelayContact) continue;
    if (c.kind == Kind::RelayContact) {
      const bool energized = components_[c.coilIndex].energized;
      c.closed = !c.broken && (c.normallyOpen ? energized : !energized);  // wypalony styk nie zwiera
      setOhms(c, c.closed ? kClosedOhms : kOpenOhms);
      continue;
    }
    bool triggered;
    if (c.mount.raw == kWorldBody.raw) {
      triggered = physics_.overlapsMoving(c.limit.center, c.limit.halfExtents);
    } else {
      const float angle = physics_.bodyAngle(c.mount);
      triggered = physics_.overlapsFromBody(c.mount, physics_.bodyPosition(c.mount) + c.localPoint.rotated(angle),
                                            c.limit.halfExtents, angle - c.mountAngle);
    }
    c.closed = c.limit.normallyOpen ? triggered : !triggered;
    setOhms(c, c.closed ? kClosedOhms : kOpenOhms);
  }
}

// Prędkość przewidywana ω*: moment silnika ma składową tłumiącą
// −b·ω, więc liczymy ją niejawnie. b wyznaczamy numerycznie z dwóch rozwiązań obwodu. SEM i tarcie zależą od
// prędkości wału względem nośnika. Bezwładność nośnika jest tu pominięta: predykcja służy stabilności obwodu.
void Simulation::predictMotorSpeeds() {
  std::vector<Component*> motors;
  for (Component& c : components_) {
    if (c.kind == Kind::Motor) motors.push_back(&c);
  }
  if (motors.empty()) return;

  std::vector<double> omega(motors.size()), current0(motors.size());
  for (size_t i = 0; i < motors.size(); ++i) {
    omega[i] = physics_.axleRelativeOmega(motors[i]->axle);
    circuit_.setEmf(motors[i]->element, motors[i]->ke * omega[i]);
  }
  circuit_.solve();
  for (size_t i = 0; i < motors.size(); ++i) current0[i] = circuit_.current(motors[i]->element);

  for (size_t i = 0; i < motors.size(); ++i) {
    Component& m = *motors[i];
    circuit_.setEmf(m.element, m.ke * (omega[i] + 1.0));
    circuit_.solve();
    const double current1 = circuit_.current(m.element);
    circuit_.setEmf(m.element, m.ke * omega[i]);

    const double b = std::max(0.0, m.ke * (current0[i] - current1)) + frictionSlope(m.motor, omega[i]);
    const double tau0 = m.ke * current0[i] - frictionTorque(m.motor, omega[i]);
    // bezwładność całego zazębionego układu; zakleszczony (J = ∞) ⇒ ω* = ω. Wał zatrzymany pod płaszczyzną
    // zatrzymania stoi (ω = 0, momentu nie przyjmuje), więc silnik jest zablokowany: ω* = 0, SEM wsteczna 0,
    // shaftJ i tarcie nie rosną, cała moc idzie w ciepło uzwojenia, bilans energii zostaje dokładny.
    const double inertia = physics_.axleEffectiveInertia(m.axle);
    const bool held = std::isinf(inertia) || physics_.axleFrozen(m.axle);
    const double dtOverJ = held ? 0.0 : kStepDt / inertia;
    m.omegaStar = omega[i] + tau0 * dtOverJ / (1.0 + b * dtOverJ);
  }
  for (Component* m : motors) circuit_.setEmf(m->element, m->ke * m->omegaStar);
}

void Simulation::solveCircuitSubsteps() {
  const double h = kSubstepDt;
  for (Component& c : components_) c.meanCurrent = c.meanJouleW = c.meanDiodeW = c.peakVoltage = 0.0;

  for (int s = 0; s < kCircuitSubsteps; ++s) {
    for (Component& c : components_) {
      if (c.kind == Kind::Capacitor && !c.broken) circuit_.setEmf(c.element, c.capVoltage);
      if (c.kind == Kind::AcSource) {
        // WZÓR: napięcie przemienne: u(t) = U_m * sin(2π * f * t)
        // Euler wstecz: SEM w chwili końca podkroku
        c.emf = c.broken || time_ >= c.acOffAtS - 1e-9 ? 0.0 : c.acAmplitude * std::sin(2.0 * kPi * c.acHz * (time_ + (s + 1) * h));
        circuit_.setEmf(c.element, c.emf);
      }
    }
    magnetics_.stamp(circuit_, h);
    solveSubstep();
    // ciepło cewek z prądów obwodu, pobrana energia minus przyrost zmagazynowanej (I²R uzwojeń, rozpraszanie
    // Eulera wstecz, łuk na otwartym styku przy przerwanym prądzie)
    energy_.jouleJ += magnetics_.finishSubstep(circuit_, h);
    for (OpAmpDevice& a : opAmps_) a.endSubstep(circuit_);  // stan komparatorów zmienia się tylko między podkrokami
    for (Component& c : components_) {
      const bool device = c.transistor >= 0 || c.analog >= 0;  // prąd i moc z modelu, nie z oporu elementu
      const double current = c.transistor >= 0 ? transistorCurrent(c)
                             : c.analog >= 0   ? analogCurrent(c)
                             : c.coil >= 0     ? magnetics_.current(c.coil)
                                               : circuit_.current(c.element);
      // WZÓR: prawo Joule'a-Lenza (moc cieplna): P = I² * R
      // cewka: ciepło już zaksięgowane z Magnetics; tu tylko I²R uzwojenia do odczytu mocy
      double joule = device ? 0.0 : current * current * c.activeOhms;
      if (c.kind == Kind::Capacitor && !c.broken) {
        // h/C w modelu to nie opór: do ½CU² idzie U_{n−1}·I·h + ½I²h²/C, a ½I²h²/C to rozpraszanie
        // Eulera wstecz, liczone razem z ESR, żeby bilans energii był dokładny
        joule = current * current * (c.cap.esrOhms + h / (2.0 * c.cap.farads));
        // WZÓR: ładowanie kondensatora: ΔU = I * Δt / C
        c.capVoltage += current * h / c.cap.farads;
      }
      if (c.diode >= 0) {
        // moc złącza z prądu obwodu przez element zastępczy, nie z powerW(), po wyczerpaniu
        // limitu Newtona (−1) tylko prądy obwodu spełniają KCL, więc tylko one domykają bilans energii.
        const DiodeDevice& d = diodes_[static_cast<size_t>(c.diode)];
        const double diodeW = circuit_.voltageAcross(d.junction()) * circuit_.current(d.junction());
        c.meanDiodeW += diodeW / kCircuitSubsteps;
        energy_.diodeJ += diodeW * h;
      }
      if (c.transistor >= 0) {
        // P = Σ_e (V_a − V_b)·I_ab po elementach modelu (dwójniki zastępcze i VCCS) z prądów obwodu,
        // czyli Σ_zacisków V_t·I_t. To samo P grzeje złącze.
        const double transistorW = transistorOf(c).circuitPowerW(circuit_);
        const double v = c.kind == Kind::Bjt ? bjts_[static_cast<size_t>(c.transistor)].collectorEmitterVoltage(circuit_)
                                             : mosfets_[static_cast<size_t>(c.transistor)].drainSourceVoltage(circuit_);
        c.peakVoltage = std::max(c.peakVoltage, std::abs(v));
        c.meanDiodeW += transistorW / kCircuitSubsteps;
        energy_.transistorJ += transistorW * h;
      }
      if (c.analog >= 0) {
        // R6 jak w tranzystorze: Σ_e (V_a − V_b)·I_ab po elementach modelu = Σ_zacisków V_t·I_t, z prądem
        // spoczynkowym i upływem wejść. To samo P grzeje obudowę.
        const double analogW = analogOf(c).circuitPowerW(circuit_);
        c.meanDiodeW += analogW / kCircuitSubsteps;
        energy_.analogJ += analogW * h;
      }
      c.meanCurrent += current / kCircuitSubsteps;
      c.meanJouleW += joule / kCircuitSubsteps;
      if (c.coil < 0) energy_.jouleJ += joule * h;
      if (c.kind == Kind::Battery || c.kind == Kind::AcSource) energy_.sourceJ += c.emf * -current * h;
      if (c.kind == Kind::DcSupply) {  // moc oddana na zaciskach (prąd I_ab z plusa do minusa przez element)
        energy_.sourceJ += -circuit_.voltageAcross(c.element) * current * h;
      }
      // WZÓR: moc mechaniczna silnika: P = E * I = k_e * ω * I
      if (c.kind == Kind::Motor) energy_.shaftJ += c.ke * c.omegaStar * current * h;
    }
  }
  for (Component& c : components_) {
    if (c.kind == Kind::Battery) c.chargeC += std::max(0.0, -c.meanCurrent) * kStepDt;
  }
}

void Simulation::applyHeatAndDamage() {
  for (Component& c : components_) {
    if (c.kind == Kind::Wire) {
      stepThermal(c.thermal, c.meanJouleW, ambientK_, kStepDt);
      if (!c.broken && c.thermal.temperatureK > c.burnTempK) {
        c.broken = true;
        setOhms(c, kOpenOhms);
      }
    } else if (c.kind == Kind::Motor) {
      const double frictionW = frictionTorque(c.motor, c.omegaStar) * c.omegaStar;
      stepThermal(c.thermal, c.meanJouleW + frictionW, ambientK_, kStepDt);
      if (!c.broken && c.thermal.temperatureK > c.motor.maxTempK) {
        c.broken = true;
        setOhms(c, kOpenOhms);
      }
    } else if (c.kind == Kind::RelayCoil) {
      const double current = std::abs(c.meanCurrent);
      const bool wants = c.energized ? current > c.relay.dropOutA : current >= c.relay.pullInA;
      c.relayTimer = wants != c.energized ? c.relayTimer + kStepDt : 0.0;
      if (c.relayTimer >= c.relay.delayS - 1e-12) {
        c.energized = wants;
        c.relayTimer = 0.0;
      }
      c.closed = c.energized;
    } else if (c.kind == Kind::Resistor) {
      stepThermal(c.thermal, c.meanJouleW, ambientK_, kStepDt);
      if (!c.broken && c.thermal.temperatureK > c.maxTempK) {
        c.broken = true;
        setOhms(c, kOpenOhms);
      }
    } else if (c.kind == Kind::Led || c.kind == Kind::Diode) {
      stepThermal(c.thermal, c.meanJouleW + c.heatFraction * c.meanDiodeW, ambientK_, kStepDt);
      if (!c.broken && c.thermal.temperatureK > c.maxTempK) {
        c.broken = true;  // spalone złącze otwiera obwód
        setOhms(c, kOpenOhms);
      }
      if (c.kind == Kind::Led) {
        const bool conducting = c.meanCurrent > kLedGlowFraction * c.led.nominalCurrent;
        c.light = (c.broken || !conducting) ? 0.0 : std::clamp(c.meanCurrent / c.led.nominalCurrent, 0.0, 2.0);
      }
    } else if (c.kind == Kind::Bjt || c.kind == Kind::Mosfet) {
      stepThermal(c.thermal, c.meanDiodeW, ambientK_, kStepDt);
      if (!c.broken && c.thermal.temperatureK > c.maxTempK) {
        c.broken = true;  // spalona struktura rozwiera wszystkie zaciski
        transistorOf(c).open(circuit_);
      }
    } else if (c.kind == Kind::OpAmp) {
      stepThermal(c.thermal, c.meanDiodeW, ambientK_, kStepDt);
      if (!c.broken && c.thermal.temperatureK > c.maxTempK) {
        c.broken = true;  // spalony układ rozwiera wszystkie piny
        analogOf(c).open(circuit_);
      }
    } else if (c.kind == Kind::Regulator) {
      // 7805 się nie pali: zabezpieczenie termiczne wyłącza wyjście i włącza je po ostygnięciu
      stepThermal(c.thermal, c.meanDiodeW, ambientK_, kStepDt);
      RegulatorDevice& r = regulators_[static_cast<size_t>(c.analog)];
      if (c.thermal.temperatureK > kRegulatorShutdownK) r.setShutdown(true);
      if (c.thermal.temperatureK < kRegulatorRestartK) r.setShutdown(false);
      c.closed = !r.isShutdown();
    } else if (c.kind == Kind::Lamp) {
      // promieniowanie zlinearyzowane wokół bieżącej T (półniejawnie), stabilne przy dużym prądzie rozruchu
      double& t = c.thermal.temperatureK;
      // WZÓR: bilans cieplny włókna z promieniowaniem: C * dT/dt = P_el - k * (T⁴ - T_ot⁴)
      const double radiated = c.radiation * (std::pow(t, 4) - std::pow(ambientK_, 4));
      const double slope = 4.0 * c.radiation * std::pow(t, 3);
      t += kStepDt * (c.meanJouleW - radiated) / (c.thermal.heatCapacity + kStepDt * slope);
      if (!c.broken && t > c.lamp.burnK) {
        c.broken = true;
        setOhms(c, kOpenOhms);
      }
      if (!c.broken) setOhms(c, c.coldOhms * std::pow(t / kRoomK, 1.2));
      // WZÓR: jasność żarówki (model przybliżony): J = (T / T_pracy)^8
      // jasność widzialna rośnie stromo z temperaturą włókna: ~ (T/T_w)^8, przy U_n = 1
      c.light = c.broken ? 0.0 : std::pow(t / c.lamp.filamentK, 8.0);
    } else if ((c.kind == Kind::Fuse || ((c.kind == Kind::PushButton || c.kind == Kind::RelayContact) && c.ratedA > 0.0)) &&
               !c.broken) {
      // WZÓR: całka Joule'a I²t bezpiecznika z oddawaniem ciepła (stała czasowa τ)
      // I²t z ostyganiem, dokładnie dla stałego I² w kroku: H ← H·e^(−dt/τ) + I²·τ·(1 − e^(−dt/τ))
      const double i2 = c.meanJouleW / c.activeOhms;
      const double decay = std::exp(-kStepDt / kFuseTauS);
      c.fuseHeat = c.fuseHeat * decay + i2 * kFuseTauS * (1.0 - decay);
      if (c.fuseHeat / kFuseTauS >= fuseMeltLevel(kFuseTauS) * c.ratedA * c.ratedA) {
        c.broken = true;  // wkładka stopiona, otwarta do wymiany (przycisk, przekaźnik: styki wypalone)
        c.closed = false;
        setOhms(c, kOpenOhms);
        if (c.kind == Kind::RelayContact) components_[static_cast<size_t>(c.coilIndex)].broken = true;
      }
    } else if (c.kind == Kind::WeldContact) {
      // I²R styku (z prądów obwodu, już w jouleJ) grzeje plamkę; powyżej wrzenia nadmiar odlatuje z odpryskami
      stepThermal(c.thermal, c.meanJouleW, ambientK_, kStepDt);
      c.thermal.temperatureK = std::min(c.thermal.temperatureK, c.weld.maxTempK);
      if (!c.welded) {
        c.weldHoldS = c.closed && c.thermal.temperatureK >= c.weld.weldTempK ? c.weldHoldS + kStepDt : 0.0;
        if (c.weldHoldS >= c.weld.holdS - 1e-9) {
          c.welded = true;  // kawałki złączone: opór spawu od następnego kroku
          c.weldedAtS = time_ + kStepDt;
          setOhms(c, c.weld.weldedOhms);
        }
      }
    } else if (c.kind == Kind::AcSource && c.thermalSupply) {
      // I²R uzwojenia (już w jouleJ) grzeje transformator; po przepaleniu uzwojenie stygnie rozwarte
      stepThermal(c.thermal, c.meanJouleW, ambientK_, kStepDt);
      if (!c.broken && c.thermal.temperatureK >= c.burnTempK) {
        c.broken = true;
        setOhms(c, kOpenOhms);
      }
    } else if (c.kind == Kind::DcSupply && !c.broken) {
      // ograniczenie prądu: zasilacz stojący na limicie przez tripS wyłącza się na stałe
      const CurrentLimitedSource& src = supplies_[static_cast<size_t>(c.supplyIndex)];
      c.limited = -c.meanCurrent >= src.limitA() * (1.0 - 1e-6);
      c.overloadS = c.limited ? c.overloadS + kStepDt : 0.0;
      if (c.overloadS >= c.supply.tripS - 1e-9) {
        c.broken = true;
        c.limited = false;
        supplies_[static_cast<size_t>(c.supplyIndex)].open(circuit_);
      }
    } else if (c.kind == Kind::Bridge) {
      for (int d = 0; d < 4; ++d) c.broken = c.broken || components_[static_cast<size_t>(c.bridgeFirst + d)].broken;
    } else if (c.kind == Kind::Capacitor && !c.broken) {
      const bool boiled = c.capLeak >= 0 && components_[static_cast<size_t>(c.capLeak)].broken;
      if (c.capVoltage > kCapacitorOverV * c.cap.maxVoltage || boiled) {
        if (c.capLeak >= 0 && !boiled) {  // przebity kondensator nie przewodzi już ani wprost, ani wstecz
          Component& leak = components_[static_cast<size_t>(c.capLeak)];
          leak.broken = true;
          setOhms(leak, kOpenOhms);
        }
        c.broken = true;  // energia zgromadzona rozprasza się w uszkodzeniu
        // WZÓR: energia naładowanego kondensatora: E = ½ * C * U²
        energy_.jouleJ += 0.5 * c.cap.farads * c.capVoltage * c.capVoltage;
        c.capVoltage = 0.0;
        setOhms(c, kOpenOhms);
        circuit_.setEmf(c.element, 0.0);
      }
    }
  }
  energy_.inductorJ = magnetics_.storedJ();
  energy_.storedJ = 0.0;
  for (const Component& c : components_) {
    if (c.kind == Kind::Capacitor && !c.broken) energy_.storedJ += 0.5 * c.cap.farads * c.capVoltage * c.capVoltage;
  }
}

void Simulation::applyTorques() {
  for (Component& c : components_) {
    if (c.kind != Kind::Motor) continue;
    const double friction = frictionTorque(c.motor, c.omegaStar);
    // WZÓR: moment silnika: M = k * I - M_tarcia
    c.torque = c.ke * c.meanCurrent - friction;
    physics_.applyAxleTorque(c.axle, static_cast<float>(c.torque));
    // WZÓR: trzecia zasada dynamiki Newtona, obudowa dostaje moment przeciwny
    physics_.applyTorque(physics_.axleCarrier(c.axle), static_cast<float>(-c.torque));  // obudowa oddaje moment (III zasada)
    energy_.motorFrictionJ += friction * c.omegaStar * kStepDt;
  }
}

void Simulation::step() {
  if (!started_) {
    energy_.mechanicalStartJ = physics_.mechanicalEnergy();
    started_ = true;
  }
  updateSwitches();
  for (Component& c : components_) {
    if (c.kind != Kind::Battery) continue;
    // WZÓR: ładunek baterii: Q = pojemność [Ah] * 3600; SEM spada liniowo z pobranym ładunkiem
    const double capacityC = c.battery.capacityAh * 3600.0;
    // napięcie maleje liniowo do zera przy pełnym rozładowaniu; pusta bateria nie daje prądu
    const double left = capacityC > 0.0 ? std::max(0.0, 1.0 - c.chargeC / capacityC) : 0.0;
    if (!c.depleted && left * left < kDepletedFraction) c.depleted = true;
    // po przekroczeniu progu SEM gaśnie liniowo w kilku krokach, potem źródło nie daje prądu
    const double cut =
        c.depleted ? std::max(0.0, 1.0 - static_cast<double>(c.depletedSteps++) / kDepletionRampSteps) : 1.0;
    c.emf = c.battery.emf * left * cut;
    circuit_.setEmf(c.element, c.emf);
  }
  predictMotorSpeeds();
  solveCircuitSubsteps();
  applyHeatAndDamage();
  applyTorques();
  physics_.step(static_cast<float>(kStepDt));
  time_ += kStepDt;
  energy_.mechanicalNowJ = physics_.mechanicalEnergy();
  energy_.pinFrictionJ = physics_.pinFrictionJ();
}

Readout Simulation::readout(ComponentRef ref) const {
  const Component& c = components_[ref.index];
  Readout r;
  r.voltage = circuit_.voltageAcross(c.element);
  r.current = c.meanCurrent;
  r.power = c.meanJouleW;
  r.temperatureK = c.kind == Kind::Battery ? ambientK_ : c.thermal.temperatureK;
  r.broken = c.broken;
  r.closed = c.closed;
  switch (c.kind) {
    case Kind::Battery:
      r.current = -c.meanCurrent;
      r.power = c.emf * r.current;
      {
        // oddana energia ∫ SEM dq = U·(C − q)²/(2C); z niej procent i dżule
        const double capacityC = c.battery.capacityAh * 3600.0;
        const double left = c.depleted ? 0.0 : std::max(0.0, capacityC - c.chargeC);
        r.hasEnergy = capacityC > 0.0;
        // WZÓR: energia baterii przy liniowo malejącej SEM: E = U * Q_zostało² / (2 * Q)
        r.energyLeftJ = capacityC > 0.0 ? c.battery.emf * left * left / (2.0 * capacityC) : 0.0;
        r.energyLeftFraction = capacityC > 0.0 ? (left / capacityC) * (left / capacityC) : 0.0;
      }
      break;
    case Kind::Motor:
      r.power = r.voltage * r.current;
      r.omega = physics_.axleRelativeOmega(c.axle);  // obroty wirnika w obudowie
      r.torque = c.torque;
      break;
    case Kind::Lamp:
      r.light = c.light;
      break;
    case Kind::Led:
    case Kind::Diode:
      r.voltage = diodes_[static_cast<size_t>(c.diode)].terminalVoltage(circuit_);
      r.light = c.light;
      r.power = c.meanJouleW + c.meanDiodeW;
      break;
    case Kind::Capacitor:
      r.voltage = c.capVoltage;
      break;
    case Kind::Inductor:
      r.voltage = magnetics_.voltage(circuit_, c.coil);
      break;
    case Kind::DcSupply:
      r.voltage = supplies_[static_cast<size_t>(c.supplyIndex)].terminalVolts(circuit_);
      r.current = -c.meanCurrent;
      r.power = r.voltage * r.current;
      r.limited = c.limited;
      break;
    case Kind::AcSource:
      r.voltage = c.emf;
      r.current = -c.meanCurrent;
      r.power = c.emf * r.current;
      break;
    case Kind::RelayCoil:  // przekaźnik: wypalony styk też jest uszkodzeniem części
      for (size_t k = static_cast<size_t>(ref.index) + 1; k < components_.size() && k <= static_cast<size_t>(ref.index) + 2; ++k) {
        r.broken = r.broken || components_[k].broken;
      }
      break;
    case Kind::WeldContact:
      r.gapM = c.weldGap;
      r.welded = c.welded;
      r.weldedAtS = c.weldedAtS;
      break;
    case Kind::Bridge:
      // prąd wypływający z plusa: diody acA->plus i acB->plus
      r.current = components_[static_cast<size_t>(c.bridgeFirst)].meanCurrent +
                  components_[static_cast<size_t>(c.bridgeFirst + 1)].meanCurrent;
      r.power = 0.0;
      for (int d = 0; d < 4; ++d) {
        const Component& diode = components_[static_cast<size_t>(c.bridgeFirst + d)];
        r.power += diode.meanJouleW + diode.meanDiodeW;
      }
      break;
    case Kind::Bjt:
      r.voltage = bjts_[static_cast<size_t>(c.transistor)].collectorEmitterVoltage(circuit_);
      r.power = c.meanDiodeW;
      r.peakVoltage = c.peakVoltage;
      break;
    case Kind::Mosfet:
      r.voltage = mosfets_[static_cast<size_t>(c.transistor)].drainSourceVoltage(circuit_);
      r.power = c.meanDiodeW;
      r.peakVoltage = c.peakVoltage;
      break;
    case Kind::OpAmp:
      r.voltage = opAmps_[static_cast<size_t>(c.analog)].outputVoltage(circuit_);
      r.power = c.meanDiodeW;
      break;
    case Kind::Regulator:
      r.voltage = regulators_[static_cast<size_t>(c.analog)].outputVoltage(circuit_);
      r.power = c.meanDiodeW;
      break;
    default:
      break;
  }
  return r;
}

}  // namespace sim
