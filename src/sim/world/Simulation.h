// Simulation: cała symulacja jednego przebiegu.

#pragma once

#include <limits>
#include <utility>
#include <vector>

#include "sim/circuit/Circuit.h"
#include "sim/mech/PhysicsWorld.h"
#include "sim/thermal/Thermal.h"
#include "sim/world/Analog.h"
#include "sim/world/Components.h"
#include "sim/world/Magnetics.h"
#include "sim/world/Semiconductors.h"
#include "sim/world/Supply.h"

namespace sim {

// Cała symulacja jednego przebiegu: obwód + mechanika + ciepło, sprzęgnięte
// w stałym kroku kStepDt w stałej kolejności.

class Simulation {
public:
  Simulation();

  PhysicsWorld& physics() { return physics_; }
  const PhysicsWorld& physics() const { return physics_; }
  Circuit& circuit() { return circuit_; }
  const Circuit& circuit() const { return circuit_; }

  ComponentRef addBattery(NodeId plus, NodeId minus, const BatteryParams&);
  ComponentRef addWire(NodeId a, NodeId b, const WireParams&);
  ComponentRef addSwitch(NodeId a, NodeId b, bool closed);
  ComponentRef addLimitSwitch(NodeId a, NodeId b, const LimitSwitchParams&);
  // Oś musi już istnieć; bezwładność wirnika wnosi jej twórca (AxleDesc.extraInertia).
  ComponentRef addMotor(NodeId plus, NodeId minus, AxleRef axle, const MotorParams&);
  // części elektryczne
  ComponentRef addResistor(NodeId a, NodeId b, const ResistorParams&);
  ComponentRef addLamp(NodeId a, NodeId b, const LampParams&);
  ComponentRef addLed(NodeId anode, NodeId cathode, const LedParams&);
  // dioda prostownicza albo Zenera (zenerVolts > 0), model wykładniczy z R_s
  ComponentRef addDiode(NodeId anode, NodeId cathode, const DiodeParams&);
  // tranzystory z węzłem cieplnym; spalony rozwiera wszystkie zaciski.
  ComponentRef addBjt(NodeId collector, NodeId base, NodeId emitter, const BjtParams&);
  ComponentRef addMosfet(NodeId drain, NodeId gate, NodeId source, const MosfetParams&);
  // wzmacniacz operacyjny albo komparator (OpAmpParams::comparatorHysteresisV > 0), zasilany z pinów V+ i V−.
  // Odczyt: napięcie wyjścia względem V−, prąd wypływający z wyjścia, moc = ciepło. Przegrzany się pali.
  ComponentRef addOpAmp(NodeId inP, NodeId inN, NodeId out, NodeId vPlus, NodeId vMinus, const OpAmpParams&);
  // stabilizator 7805 (spadek 2 V). Odczyt: napięcie OUT-GND, prąd wyjścia, moc = ciepło;
  // `closed` = wyjście włączone (false po zadziałaniu zabezpieczenia termicznego).
  ComponentRef addRegulator(NodeId in, NodeId gnd, NodeId out, double volts = 5.0);
  ComponentRef addCapacitor(NodeId plus, NodeId minus, const CapacitorParams&);
  // Zwraca cewkę; jej odczyt `closed` = kotwica przyciągnięta (COM-NO zwarte).
  ComponentRef addRelay(NodeId coilA, NodeId coilB, NodeId com, NodeId no, NodeId nc, const RelayParams&);
  // Czujnik krańcówki jedzie z bryłą: obszar z LimitSwitchParams to jego stan przy bieżącej pozie bryły, a prostokąt
  // obraca się razem z nią. Widzi warstwę bryły i teren; własna bryła i bryły z nią spięte go nie wyzwalają.
  // cewka L z oporem uzwojenia (Euler wstecz, Magnetics.h). Odczyt: prąd cewki, napięcie zacisków.
  ComponentRef addInductor(NodeId a, NodeId b, double henry, double ohms);
  // Sprzężenie dwóch cewek indukcyjnością wzajemną M (kropki przy pierwszych zaciskach). Zwraca numer do setCoupling.
  int addCoupling(ComponentRef l1, ComponentRef l2, double mutualHenry);
  void setCoupling(int coupling, double mutualHenry);
  // Bezpiecznik I²t (kFuseTauS, fuseMeltLevel); przepalony (`broken`) zostaje otwarty.
  ComponentRef addFuse(NodeId a, NodeId b, double ratedA);
  // Przycisk: zwarty tylko, gdy wciśnięty, ręcznie (pressButton) albo przez poziom (scheduleButtonPress, wejście
  // środowiska: wciśnięty w [tOn, tOff)). Stan liczy się na początku kroku.
  // ratedA > 0: styki znamionowo na ratedA (model I²t bezpiecznika), powyżej się wypalają i przycisk jest `broken`
  // (otwarty); 0 = bez limitu. Przycisk z katalogu: parametr „rating” (1 A albo kSignalButtonRatedA).
  ComponentRef addPushButton(NodeId a, NodeId b, double ratedA = 0.0);
  void pressButton(ComponentRef, bool pressed);
  void scheduleButtonPress(ComponentRef, double tOnS, double tOffS);
  // Mostek Graetza z czterech diod: acA->plus, acB->plus, minus->acA, minus->acB. Odczyt: napięcie plus-minus,
  // prąd wypływający z plusa; `broken`, gdy spaliła się którakolwiek dioda.
  ComponentRef addBridgeRectifier(NodeId acA, NodeId acB, NodeId plus, NodeId minus,
                                  const DiodeParams& diode = kRectifierDiode);
  // Źródło przemienne U = amplituda·sin(2π·f·t) za oporem szeregowym; a to biegun dodatni w pierwszej połówce.
  // Energia oddana jak w baterii: sourceJ += SEM·I_wyj·h. Odczyt: SEM chwilowa, prąd oddawany, moc oddawana.
  ComponentRef addAcSource(NodeId a, NodeId b, double amplitudeV, double hz, double ohms);
  // transformator 9 V AC, źródło przemienne jak wyżej (amplituda = √2·rmsV), z węzłem cieplnym uzwojenia
  // (I²R) i spaleniem przy burnTempK (`broken`, rozwarte). Odczyt jak źródła przemiennego, plus temperatureK.
  ComponentRef addAcSupply(NodeId a, NodeId b, const AcSupplyParams&);
  // zasilacz 12 V DC z oporem wewnętrznym, ograniczeniem prądu do limitA (napięcie spada, prąd nie rośnie) i
  // zabezpieczeniem: prąd na limicie przez tripS wyłącza go na stałe (`broken`, rozwarty). Energia oddana na zaciskach
  // trafia do sourceJ. Odczyt: napięcie zacisków, prąd oddawany, moc oddawana, `limited` = tryb ograniczenia prądu.
  ComponentRef addDcSupply(NodeId plus, NodeId minus, const DcSupplyParams&);
  // zanik sieci (wejście środowiska), od tOffS źródło nie daje SEM i ma rozwarte zaciski.
  void scheduleSourceOff(ComponentRef, double tOffS);
  // styk spawany między a i b. Ruchomy kawałek stali jedzie do stałego (wejście środowiska): szczelina
  // g(t) = max(0, gapM − speed·t); przy g ≤ 0 styk się zamyka (contactOhms), po spawie zostaje zamknięty (weldedOhms).
  // Odczyt: closed = kawałki się stykają, temperatureK styku, gapM, welded, weldedAtS.
  ComponentRef addWeldContact(NodeId a, NodeId b, const WeldParams&);
  void scheduleWeldApproach(ComponentRef, double gapM, double speedMps);
  void attachSwitchSensor(ComponentRef, BodyRef);
  // Wywołać przed dodaniem komponentów, ich węzły cieplne startują z temperatury otoczenia.
  void setAmbient(double kelvin) { ambientK_ = kelvin; }

  void step();
  double time() const { return time_; }
  const EnergyLedger& energy() const { return energy_; }
  Readout readout(ComponentRef) const;

private:
  enum class Kind { Battery, Wire, Switch, LimitSwitch, Motor, Resistor, Lamp, Led, Diode, Capacitor,
                    RelayCoil, RelayContact, Bjt, Mosfet, OpAmp, Regulator, Inductor, Fuse, PushButton,
                    Bridge, AcSource, WeldContact, DcSupply };
  struct Component {
    Kind kind;
    ElementId element;
    double ohms = 0;          // opór nominalny elementu (sprawny, zamknięty)
    double activeOhms = 0;    // opór aktualnie wstawiony do obwodu
    double meanCurrent = 0;   // I_ab uśredniony po podkrokach ostatniego kroku
    double meanJouleW = 0;    // I²R uśrednione po podkrokach
    bool closed = true;
    bool limited = false;     // zasilacz DC: na limicie prądu
    bool broken = false;
    ThermalNode thermal{1.0, 0.0, 293.15};
    // bateria
    BatteryParams battery{};
    double chargeC = 0, emf = 0;
    bool depleted = false;    // zapas energii spadł poniżej kDepletedFraction: SEM gaśnie do zera
    int depletedSteps = 0;    // ile kroków trwa gaśnięcie
    // krańcówka
    LimitSwitchParams limit{};
    // krańcówka: bryła, z którą jedzie czujnik; kWorldBody = stoi w miejscu
    BodyRef mount = kWorldBody;
    Vec2 localPoint{};        // środek czujnika w układzie bryły
    float mountAngle = 0.f;   // krańcówka: kąt bryły przy montażu, prostokąt był wtedy osiowy
    // przewód
    double burnTempK = 0;
    // silnik
    MotorParams motor{};
    AxleRef axle{};
    double ke = 0;            // V·s/rad = N·m/A
    double omegaStar = 0;     // prędkość względem nośnika przewidywana w ostatnim kroku
    double torque = 0;        // moment przyłożony w ostatnim kroku
    // rezystor, LED, dioda: temperatura zniszczenia
    double maxTempK = 0;
    // żarówka
    LampParams lamp{};
    double coldOhms = 0;      // opór włókna przy 20 °C
    double radiation = 0;     // W/K⁴: P = k·(T⁴ − T_ot⁴)
    // LED i dioda: `element` to opór szeregowy R_s, złącze jest w diodes_[diode]
    LedParams led{};
    int diode = -1;
    int capLeak = -1;  // elektrolit: indeks komponentu „diody” prądu upływu przy odwrotnej polaryzacji
    double heatFraction = 1.0;  // część mocy złącza idąca w ciepło (LED: reszta to światło)
    double meanDiodeW = 0;    // U_j·I złącza (dioda, LED) albo moc tranzystora i układu analogowego po podkrokach
    // tranzystor: indeks w bjts_ (Kind::Bjt) albo mosfets_ (Kind::Mosfet); `element` to jeden z elementów modelu
    int transistor = -1;
    // wzmacniacz, komparator, stabilizator: indeks w opAmps_ (Kind::OpAmp) albo regulators_ (Kind::Regulator)
    int analog = -1;
    // kondensator
    CapacitorParams cap{};
    double capVoltage = 0;    // U_C
    double light = 0;         // żarówka, LED
    // przekaźnik
    RelayParams relay{};
    bool energized = false;   // cewka: kotwica przyciągnięta
    double relayTimer = 0;    // ile czasu prąd każe przełączyć
    int coilIndex = -1;       // styk: która cewka nim rusza
    bool normallyOpen = false;  // styk NO (zwiera przy zasilonej cewce) albo NC
    // cewka: indeks w magnetics_
    int coil = -1;
    // bezpiecznik
    double ratedA = 0, fuseHeat = 0;  // H [A²·s]; przycisk: styki (kPushButtonRatedA)
    double peakVoltage = 0;           // tranzystor: max |U_CE| / |U_DS| po podkrokach kroku
    // przycisk
    bool pressed = false;             // ręcznie
    std::vector<std::pair<double, double>> presses;  // przez poziom: [t_on, t_off)
    // mostek: indeks pierwszej z czterech diod w components_
    int bridgeFirst = -1;
    // źródło przemienne
    double acAmplitude = 0, acHz = 0;
    double acOffAtS = std::numeric_limits<double>::infinity();  // zanik sieci
    bool thermalSupply = false;  // transformator: uzwojenie ma węzeł cieplny i się przepala (burnTempK)
    // zasilacz DC
    DcSupplyParams supply{};
    double overloadS = 0;  // jak długo zasilacz stoi na limicie prądu
    int supplyIndex = -1;  // zasilacz DC: indeks w supplies_
    // styk spawany
    WeldParams weld{};
    double weldGap0 = 0, weldSpeed = 0, weldGap = 0, weldHoldS = 0, weldedAtS = -1;
    bool welded = false;
  };

  ComponentRef add(Component c);
  void setOhms(Component& c, double ohms);
  void updateSwitches();
  void predictMotorSpeeds();
  void solveCircuitSubsteps();
  ComponentRef addSemiconductor(Kind, NodeId anode, NodeId cathode, const DiodeParams&);
  TransistorDevice& transistorOf(const Component&);
  const TransistorDevice& transistorOf(const Component&) const;
  double transistorCurrent(const Component&) const;  // wpływający do kolektora (drenu)
  CompositeDevice& analogOf(const Component&);
  const CompositeDevice& analogOf(const Component&) const;
  double analogCurrent(const Component&) const;  // wypływający z wyjścia
  void solveSubstep();  // obwód z elementami nieliniowymi: Newton z limitem iteracji
  void applyHeatAndDamage();
  void applyTorques();

  PhysicsWorld physics_;
  Circuit circuit_;
  std::vector<Component> components_;
  std::vector<DiodeDevice> diodes_;
  std::vector<BjtDevice> bjts_;
  std::vector<MosfetDevice> mosfets_;
  std::vector<OpAmpDevice> opAmps_;
  std::vector<RegulatorDevice> regulators_;
  std::vector<CurrentLimitedSource> supplies_;
  std::vector<NonlinearDevice*> substepDevices_;  // solveSubstep: lista odbudowywana w każdym podkroku, bez alokacji
  Magnetics magnetics_;
  static constexpr int kNewtonIterationLimit = 30;  // iteracje Newtona na podkrok
  EnergyLedger energy_;
  double ambientK_ = 293.15;
  double time_ = 0;
  bool started_ = false;
};

}  // namespace sim
