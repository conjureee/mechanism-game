// Parametry elementów symulacji (źródła, cewki, silniki…).

#pragma once

#include <cmath>

#include "core/Vec2.h"
#include "sim/Materials.h"

namespace sim {

constexpr double kStepDt = 1.0 / 240.0;  // krok mechaniki
constexpr int kCircuitSubsteps = 4;      // podkroki obwodu na krok mechaniki

constexpr double kDepletedFraction = 0.02;  // poniżej tego ułamka energii źródło jest wyczerpane
constexpr int kDepletionRampSteps = 8;      // SEM gaśnie liniowo przez tyle kroków mechaniki

struct BatteryParams {
  double emf;           // V, SEM naładowanej baterii
  double internalOhms;  // Ω
  double capacityAh;
};

// złącze zasilania płytki. Zasilacz 12 V DC to źródło z oporem wewnętrznym i ograniczeniem prądu do limitA
// (napięcie spada, prąd nie rośnie). Gdy stoi na limicie dłużej niż tripS, wyłącza się na stałe (zatrzask, do końca
// przebiegu, jak zasilacz, który trzeba odłączyć od sieci). tripS = 0,25 s: zimna żarówka 10 W
// stoi na limicie ok. 0,15 s, zanim włókno się rozgrzeje (przy 0,1 s zasilacz padałby na rozruchu); kondensator 4700 µF
// ładuje się 0,025 s. Zwłoka nic nie kosztuje, bo w tym czasie prąd i tak trzyma limit 2 A.
struct DcSupplyParams {
  double volts = 12.0;
  double internalOhms = 0.1;
  double limitA = 2.0;
  double tripS = 0.25;
};

// transformator 9 V AC (wartość skuteczna) z oporem uzwojenia i węzłem cieplnym. Uzwojenie grzeje się mocą
// I²R; przy burnTempK (120 °C) przepala się i zostaje rozwarte. C = 5 J/K, G = 0,05 W/K (τ = 100 s): ciągle znosi
// ok. 2,2 A skutecznego (ΔT 100 K przy 5 W), a zwarcie (ok. 9 A, 81 W) pali go w kilka sekund.
struct AcSupplyParams {
  double rmsV = 9.0;
  double hz = 50.0;
  double windingOhms = 1.0;
  double heatCapacity = 5.0;     // J/K
  double coolingWPerK = 0.05;    // W/K
  double burnTempK = 393.15;     // 120 °C
};

struct WireParams {
  double lengthM;
  double crossSectionM2;
  MaterialId material = MaterialId::Copper;
  double burnTempK = 423.15;  // izolacja przepala się przy 150 °C
};

// Parametry katalogowe silnika DC (albo motoreduktora).
struct MotorParams {
  double nominalVoltage;  // V
  double noLoadRpm;       // obr/min bez obciążenia przy U_n
  double stallCurrent;    // A przy U_n i ω = 0
  double frictionTorque;  // N·m, tarcie łożysk i przekładni na wale
  double maxTempK;        // powyżej uzwojenie się pali
  double heatCapacity;    // J/K
  double coolingWPerK;    // W/K
};

struct LimitSwitchParams {
  Vec2 center, halfExtents;  // obszar czujnika
  bool normallyOpen;         // NO: zamknięta, gdy coś jest w czujniku; NC: odwrotnie
};

// Rezystor 0,25 W: węzeł cieplny, pali się powyżej maxTempK (otwiera obwód).
struct ResistorParams {
  double ohms;
  double maxTempK = 473.15;      // 200 °C, ok. 0,6 W ciągłej mocy przy 20 °C otoczenia
  double heatCapacity = 0.2;     // J/K
  double coolingWPerK = 0.0035;  // W/K: 0,25 W -> +71 K
};

// Żarówka z włóknem wolframowym: R ∝ T^1,2, ciepło oddawane promieniowaniem (∝ T⁴),
// stała czasowa włókna ok. 0,1 s. Parametry z napięcia i mocy znamionowej.
struct LampParams {
  double nominalVoltage = 12.0;  // V
  double nominalPowerW = 5.0;    // W
  double filamentK = 2700.0;     // temperatura włókna przy U_n
  double burnK = 3400.0;         // powyżej włókno się przepala
};

// Dioda półprzewodnikowa (Shockley z oporem szeregowym):
//   I = I_s·(exp(U_j/(n·U_T)) − 1) − I_ZT·exp(−(U_j + U_Z)/U_T),  U = U_j + I·R_s,
// drugi wyraz tylko dla diody Zenera (zenerVolts > 0): przy prądzie wstecznym I_ZT = 5 mA napięcie to U_Z.
// Złącze ma węzeł cieplny i pali się powyżej maxTempK (otwiera obwód).
struct DiodeParams {
  double saturationA = 1e-14;    // I_s
  double emission = 1.0;         // n, współczynnik emisji
  double seriesOhms = 0.0;       // R_s
  double zenerVolts = 0.0;       // U_Z przebicia; 0 = brak (zwykła dioda)
  double maxTempK = 448.15;      // 175 °C złącza
  double heatCapacity = 0.3;     // J/K
  double coolingWPerK = 0.02;    // W/K (50 K/W do otoczenia)
};

// Tranzystor bipolarny: Ebers-Moll uproszczony (transportowy), U_T w 300 K, β_R = 1.
//   I_F = I_s·(exp(U_BE/U_T) − 1), I_R = I_s·(exp(U_BC/U_T) − 1),
//   I_C = I_F − I_R − I_R/β_R, I_B = I_F/β + I_R/β_R (PNP: te same wzory dla U_EB, U_CB i prądów odwrotnych).
// Węzeł cieplny: przy maxPowerW ciągłej mocy złącze dochodzi do maxTempK w otoczeniu 25 °C; powyżej się pali.
struct BjtParams {
  bool pnp = false;
  double beta = 100, saturationA = 1e-14, maxPowerW = 0.6, maxTempK = 423.15;
};

// MOSFET wzbogacany, model kwadratowy z U_th: przy U_ov = |U_GS| − U_th > 0
//   I_D = k·U_ov²·tanh(U_DS / (R_on·U_ovR·k·U_ov)),  U_ovR = 5 V − U_th,
// czyli prąd nasycenia k·U_ov², a przy małym U_DS opór kanału R_on·U_ovR/U_ov (R_on przy |U_GS| = 5 V).
// Poniżej progu kanał zamknięty. thresholdV to |U_th| także dla kanału P. Kanał przewodzi symetrycznie
// (bez diody podłożowej). Węzeł cieplny jak w BjtParams, złącze pali się powyżej 175 °C.
struct MosfetParams {
  bool pChannel = false;
  double thresholdV = 2.0, k = 0.5 /*A/V²*/, onOhms = 0.05, maxPowerW = 1.5;
};

// Wzmacniacz operacyjny, zasilany z własnych pinów V+ i V−. Cel wyjścia względem V−:
//   U_cel = U_zas/2 + gain·(U₊ − U₋), obcięte do [1,5 V; U_zas − 1,5 V], za oporem outOhms;
// prąd oddawany z wyjścia płynie z V+, prąd wciągany odpływa do V−. Bez zasilania (U_zas ≤ 3 V) wyjście jest
// wyłączone. Prąd spoczynkowy quiescentA płynie z V+ do V− (ciepło). comparatorHysteresisV > 0: komparator,
// wyjście na szynie górnej albo dolnej, przełączane na końcu podkroku przy U₊ − U₋ > +H/2 albo < −H/2.
struct OpAmpParams {
  double gain = 1e5, slewVPerS = 0.5e6, outOhms = 75, quiescentA = 1e-3, comparatorHysteresisV = 0;
};

// Dioda LED: ten sam model wykładniczy co DiodeParams (n = 2), I_s dobrane tak, żeby przy prądzie
// znamionowym napięcie wynosiło forwardVoltage. Jasność = I / nominalCurrent, gdy dioda przewodzi.
struct LedParams {
  double forwardVoltage = 2.0;   // V (czerwona) przy nominalCurrent, razem ze spadkiem na R_s
  double seriesOhms = 5.0;       // Ω, opór szeregowy struktury
  double nominalCurrent = 0.02;  // A, jasność 1,0
  double maxTempK = 423.15;      // 150 °C struktury
  double heatCapacity = 0.003;   // J/K
  double coolingWPerK = 0.008;   // W/K
};

// Kondensator elektrolityczny: model Eulera wstecz (źródło U_C w szeregu z h/C + ESR).
// Niszczy się powyżej 1,25·U_max. Przy odwrotnej polaryzacji przewodzi upływ (dioda kElectrolyticReverse od „−”
// do „+”), który grzeje kondensator; gotuje się powyżej 105 °C.
struct CapacitorParams {
  double farads;
  double maxVoltage = 16.0;
  double esrOhms = 0.1;
};
// Upływ odwróconego elektrolitu: ok. 10 mA przy 1 V (n = 2), opór 0,2 Ω; węzeł cieplny puszki 0,5 J/K, 100 K/W.
constexpr DiodeParams kElectrolyticReverse{4.5e-11, 2.0, 0.2, 0.0, 378.15, 0.5, 0.01};

// Przekaźnik: cewka (opór), kotwica przełącza styki COM-NO i COM-NC po czasie zadziałania.
// Histereza: zadziałanie przy pullIn, puszczenie poniżej dropOut.
struct RelayParams {
  double coilOhms = 120.0;  // 12 V -> 100 mA
  double pullInA = 0.07;
  double dropOutA = 0.03;
  double delayS = 0.01;     // ruch kotwicy
  // styki na contactRatedA, model I²t bezpiecznika; powyżej się wypalają i zostają otwarte, a przekaźnik
  // jest `broken`. 0 = bez limitu.
  double contactRatedA = 10.0;
};

// Dioda prostownicza 1N4007: I_s 7e-9 A, n 1,8, R_s 0,04 Ω; mostek prostowniczy ma cztery takie.
constexpr DiodeParams kRectifierDiode{7e-9, 1.8, 0.04};

// Bezpiecznik topikowy: model I²t z ostyganiem, H' = I² − H/τ (τ = kFuseTauS). H/τ dąży do I², więc próg dotyczy
// H/τ: topi się przy H/τ ≥ fuseMeltLevel(τ)·I_n². Przy stałym I: H/τ = I²(1 − e^(−t/τ)), więc prąd dwukrotny
// przepala po t = −τ·ln(1 − 0,95·(1 − e^(−1/τ))): ok. 0,92 s przy τ = 1 s (kFuseTauS), krócej dla mniejszego τ,
// ku 0,95 s dla dużego. Znamionowy trzyma bez końca, gdy 3,8·(1 − e^(−1/τ)) > 1, czyli dla τ do ok. 3,3 s.
// Przepalony zostaje otwarty do wymiany.
constexpr double kFuseTauS = 1.0;
inline double fuseMeltLevel(double tauS) { return 0.95 * 4.0 * (1.0 - std::exp(-1.0 / tauS)); }
constexpr double kFuseOhmsAmp = 0.1;     // opór wkładki: 0,1 Ω·A / I_n (5 A -> 0,02 Ω)
// styki przycisku grzeją się jak wkładka bezpiecznika (ten sam model I²t z ostyganiem); powyżej progu
// wypalają się i przycisk zostaje otwarty (spalony). Przycisk sygnałowy ma styki na 0,05 A, zwykły na 1 A.
constexpr double kSignalButtonRatedA = 0.05;

// styk dwóch kawałków stali przy spawaniu. Zetknięte kawałki to opór przejścia contactOhms z własnym
// węzłem cieplnym: plamka stali w miejscu styku, ok. 4 mg (c = 460 J/(kg·K) -> 0,002 J/K), która oddaje ciepło w głąb
// kawałków przez 0,01 W/K (τ = C/G = 0,2 s). Spaw powstaje, gdy styk trzyma ≥ weldTempK przez holdS; wtedy opór
// spada do weldedOhms i kawałki zostają złączone. Rozgrzanie plamki od 20 °C do 1500 °C to 2,96 J, a utrzymanie
// wymaga ≥ 14,8 W (I ≥ 27 A przez 0,02 Ω), tyle daje akumulator, ale nie ogniwa AA (najwyżej ok. 20 A w zwarciu).
// Typowy spaw z akumulatora 12 V: ok. 150 A, 450 W, spaw po ok. 60 ms i 20-30 J w styku. Powyżej maxTempK (wrzenie
// żelaza) nadmiar ciepła odlatuje z odpryskami, temperatura węzła się tam zatrzymuje; bilans energii liczy I²R z obwodu.
struct WeldParams {
  double contactOhms = 0.02;     // Ω, styk przed spawem
  double weldedOhms = 0.001;     // Ω, spaw
  double heatCapacity = 0.002;   // J/K
  double coolingWPerK = 0.01;    // W/K
  double weldTempK = 1773.15;    // 1500 °C
  double holdS = 0.05;           // s
  double maxTempK = 3134.15;     // 2861 °C, wrzenie żelaza
};

struct ComponentRef {
  int index = -1;
};

// Odczyt dla UI. Znaczenie prądu: bateria, dodatni przy rozładowaniu,
// silnik, dodatni przy pracy silnikowej, tranzystor, prąd wpływający do kolektora (drenu), napięcie U_CE (U_DS),
// reszta, od pierwszego do drugiego zacisku.
struct Readout {
  double voltage = 0, current = 0, power = 0;
  double omega = 0, torque = 0;
  double temperatureK = 0;
  bool broken = false;
  bool closed = false;  // przełączniki i krańcówki
  bool limited = false; // zasilacz DC: pracuje na limicie prądu (napięcie spadło)
  bool hasEnergy = false;        // źródło: pola niżej są ważne
  double energyLeftJ = 0;        // źródło: energia do oddania (do pełnego rozładowania)
  double energyLeftFraction = 0; // źródło: energyLeftJ / energia naładowanego; 1 pełne, 0 puste
  double light = 0;     // żarówka, LED: jasność względem znamionowej (1,0)
  double peakVoltage = 0;  // tranzystor: największe |U_CE| (|U_DS|) w podkrokach ostatniego kroku
  // styk spawany: szczelina między kawałkami (0 = stykają się), spaw i chwila jego powstania (−1 = jeszcze nie)
  double gapM = 0;
  bool welded = false;
  double weldedAtS = -1;
};

// Dziennik energii.
struct EnergyLedger {
  double sourceJ = 0;         // Σ emf·I_wyj·dt baterii
  double jouleJ = 0;          // Σ I²R·dt (przewody, przełączniki, opory wewnętrzne, uzwojenia)
  double shaftJ = 0;          // Σ kₑ·ω*·I·dt, moc elektromagnetyczna silników; ω* względem nośnika
  double motorFrictionJ = 0;  // Σ τ_f(ω)·ω·dt; ω względem nośnika
  double diodeJ = 0;          // Σ U_j·I·dt, energia oddana w złączach diod i LED (światło i ciepło złącza)
  double transistorJ = 0;     // Σ P·dt tranzystorów, P = Σ_zacisków U·I z prądów obwodu (ciepło)
  double analogJ = 0;         // Σ P·dt wzmacniaczy, komparatorów i stabilizatorów, P = Σ_zacisków U·I (ciepło)
  double storedJ = 0;         // Σ ½·C·U², energia zgromadzona teraz w kondensatorach
  double inductorJ = 0;       // ½·iᵀ·L·i = Σ ½L·I² + Σ M·I₁·I₂, energia pola zgromadzona teraz w cewkach
  double mechanicalStartJ = 0, mechanicalNowJ = 0;
  double pinFrictionJ = 0;    // ciepło tarcia w łożyskach sworzni (część mechanicalLossJ)

  // praca włożona w mechanikę (wały silników) minus tarcie i przyrost energii brył
  double mechanicalLossJ() const {
    return shaftJ - motorFrictionJ - (mechanicalNowJ - mechanicalStartJ);
  }
};

}  // namespace sim
